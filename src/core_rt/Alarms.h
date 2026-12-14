#pragma once

#include "core_rt/Blackboard.h"
#include "core/alarm_ops.h"
#include "core/time.h"
#include "core/type_codes.h"
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <vector>

/*
 * Alarms. The same rules as Control's alarms.
 *
 * An alarm is a named bool that is true while a set of conditions holds. The alarms come from a text file: a line
 * naming an alarm and whether it needs all of its conditions (when_all) or any one (when_1), then a line for each
 * condition.
 *
 *   tumbling when_1
 *     Nav.Rate gt 25.0 10
 *     Nav.Rate lt -25.0 10
 *   falling when_all
 *     Nav.Altitude lt Nav.Apogee 20
 *
 * A condition is <value1> <op> <value2> <persistence>. One value is a device on the blackboard. The other is a second
 * device of the same type, or a number, true or false. The op is gt, gte, lt, lte, eq or ne. The persistence is how
 * many cycles in a row the comparison must be true before the condition is active, 1 or more.
 *
 * For an alarm named falling, init adds these devices to the blackboard:
 *
 *   alarm.falling                    the alarm
 *   alarm.falling_inhibit            while true, the alarm is held false
 *   alarm.falling_alarmed            latches true when the alarm is true; set it false to reset
 *   alarm.falling_<n>_count          condition n's run of true cycles, when its persistence is over 1
 *   alarm.falling_<n>_value<1 or 2>  the value condition n compares against, when it isn't a device
 */
class Alarms
{
public:
	Alarms(const char* const alarms_path) :
		alarms_path(alarms_path),
		blackboard(),
		alarms(),
		conditions()
	{

	}

	bool init(const BlackboardBuilder& builder)
	{
		FILE* const file = fopen(alarms_path, "r");
		if (file == nullptr)
		{
			printf("Alarms: can't open %s\n", alarms_path);
			return false;
		}

		const bool loaded = load(builder, file);
		fclose(file);
		if (!loaded)
		{
			alarms.clear();
			conditions.clear();
			return false;
		}

		blackboard = builder.blackboard();
		return true;
	}

	void dispatch(const nano_t time)
	{
		for (const alarm_t& alarm : alarms)
		{
			//Every condition updates its count, whatever the others say.
			bool held = alarm.when == AlarmWhen::all;
			for (size_t i = 0; i < alarm.count; i++)
			{
				const bool active = update(conditions[alarm.first + i]);
				held = alarm.when == AlarmWhen::all ? (held && active) : (held || active);
			}

			const bool value = !blackboard.get(alarm.inhibit) && held;
			blackboard.set(alarm.alarm, value);
			blackboard.set(alarm.alarmed, blackboard.get(alarm.alarmed) || value);
		}
	}

private:
	static constexpr size_t max_name = 64;

	struct alarm_t
	{
		AlarmWhen when;
		Output<bool> alarm;
		State<bool> inhibit;
		State<bool> alarmed;
		size_t first;
		size_t count;
	};

	struct condition_t
	{
		AlarmOp op;
		uint32_t persistence;
		input_token_t value1;
		input_token_t value2;
		State<uint32_t> count;
	};

	bool load(const BlackboardBuilder& builder, FILE* const file)
	{
		alarms.clear();
		conditions.clear();

		char line[256] = {};
		size_t line_number = 0;
		char alarm_name[max_name + 1] = {};
		while (fgets(line, sizeof(line), file) != nullptr)
		{
			line_number++;

			char first[max_name + 1] = {};
			char second[max_name + 1] = {};
			char third[max_name + 1] = {};
			char fourth[16] = {};
			char extra[2] = {};
			const int fields = sscanf(line, "%64s %64s %64s %15s %1s", first, second, third, fourth, extra);
			if (fields <= 0)
				continue;

			//An alarm: <name> when_all|when_1
			const bool when_all = strcmp(second, "when_all") == 0;
			const bool when_1 = strcmp(second, "when_1") == 0;
			if (fields == 2 && (when_all || when_1))
			{
				if (!has_conditions(line_number, alarm_name))
					return false;

				if (!add_alarm(builder, line_number, first, when_1 ? AlarmWhen::one : AlarmWhen::all))
					return false;

				strcpy(alarm_name, first);
				continue;
			}

			//A condition: <value1> <op> <value2> <persistence>
			if (fields != 4)
			{
				printf("Alarms: %s:%zu: expected <alarm> when_all|when_1, or <value1> <op> <value2> <persistence>\n", alarms_path, line_number);
				return false;
			}

			if (alarms.empty())
			{
				printf("Alarms: %s:%zu: a condition before any alarm\n", alarms_path, line_number);
				return false;
			}

			if (!add_condition(builder, line_number, alarm_name, first, second, third, fourth))
				return false;
		}

		if (alarms.empty())
		{
			printf("Alarms: %s: no alarms\n", alarms_path);
			return false;
		}

		return has_conditions(line_number, alarm_name);
	}

	//Whether the last alarm read, if any, has a condition.
	bool has_conditions(const size_t line_number, const char* const alarm_name) const
	{
		if (alarms.empty() || alarms.back().count != 0)
			return true;

		printf("Alarms: %s:%zu: %s has no conditions\n", alarms_path, line_number, alarm_name);
		return false;
	}

	bool add_alarm(const BlackboardBuilder& builder, const size_t line_number, const char* const name, const AlarmWhen when)
	{
		alarm_t alarm = {};
		alarm.when = when;
		alarm.first = conditions.size();

		char field[max_name * 2] = {};
		snprintf(field, sizeof(field), "alarm.%s", name);
		bool added = builder.add(field, alarm.alarm);
		snprintf(field, sizeof(field), "alarm.%s_inhibit", name);
		added = added && builder.add(field, alarm.inhibit);
		snprintf(field, sizeof(field), "alarm.%s_alarmed", name);
		added = added && builder.add(field, alarm.alarmed);
		if (!added)
		{
			printf("Alarms: %s:%zu: couldn't add alarm %s to the blackboard\n", alarms_path, line_number, name);
			return false;
		}

		alarms.push_back(alarm);
		return true;
	}

	bool add_condition(const BlackboardBuilder& builder, const size_t line_number, const char* const alarm_name,
		const char* const text1, const char* const op_name, const char* const text2, const char* const persistence_text)
	{
		AlarmOp op;
		if (!find_alarm_op(op_name, op))
		{
			printf("Alarms: %s:%zu: %s isn't an op\n", alarms_path, line_number, op_name);
			return false;
		}

		uint32_t persistence = 0;
		if (!parse(persistence_text, persistence) || persistence == 0)
		{
			printf("Alarms: %s:%zu: persistence %s isn't 1 or more\n", alarms_path, line_number, persistence_text);
			return false;
		}

		//One side is a device, and gives the condition its type.
		const bool literal1 = is_literal(text1);
		const bool literal2 = is_literal(text2);
		if (literal1 && literal2)
		{
			printf("Alarms: %s:%zu: neither %s nor %s is a device\n", alarms_path, line_number, text1, text2);
			return false;
		}

		const char* const device = literal1 ? text2 : text1;
		TypeCode type_code;
		if (!find_type(builder, device, type_code))
		{
			printf("Alarms: %s:%zu: %s isn't on the blackboard\n", alarms_path, line_number, device);
			return false;
		}

		if (type_code == TypeCode::bool_ && op != AlarmOp::eq && op != AlarmOp::ne)
		{
			printf("Alarms: %s:%zu: %s is a bool, which compares only by eq or ne\n", alarms_path, line_number, device);
			return false;
		}

		const size_t number = alarms.back().count + 1;
		input_token_t value1(type_code);
		if (!bind(builder, line_number, alarm_name, number, 1, text1, value1))
			return false;

		input_token_t value2(type_code);
		if (!bind(builder, line_number, alarm_name, number, 2, text2, value2))
			return false;

		State<uint32_t> count;
		if (persistence > 1)
		{
			char field[max_name * 2] = {};
			snprintf(field, sizeof(field), "alarm.%s_%zu_count", alarm_name, number);
			if (!builder.add(field, count))
			{
				printf("Alarms: %s:%zu: couldn't add %s to the blackboard\n", alarms_path, line_number, field);
				return false;
			}
		}

		conditions.push_back(condition_t{ op, persistence, value1, value2, count });
		alarms.back().count++;
		return true;
	}

	//Binds one side of a condition: a device on the blackboard, or a new device holding the value written there.
	bool bind(const BlackboardBuilder& builder, const size_t line_number, const char* const alarm_name, const size_t number,
		const int side, const char* const text, input_token_t& token) const
	{
		if (!is_literal(text))
		{
			if (builder.get(text, token))
				return true;

			printf("Alarms: %s:%zu: %s isn't on the blackboard as %s\n", alarms_path, line_number, text, type_code_names[static_cast<size_t>(token.type)]);
			return false;
		}

		char field[max_name * 2] = {};
		snprintf(field, sizeof(field), "alarm.%s_%zu_value%d", alarm_name, number, side);
		if (!add_value(builder, line_number, field, text, token.type))
			return false;

		return builder.get(field, token);
	}

	bool add_value(const BlackboardBuilder& builder, const size_t line_number, const char* const field, const char* const text,
		const TypeCode type_code) const
	{
		switch (type_code)
		{
			case TypeCode::bool_:
				return add_value<bool>(builder, line_number, field, text);

			case TypeCode::u8:
				return add_value<uint8_t>(builder, line_number, field, text);
			case TypeCode::u16:
				return add_value<uint16_t>(builder, line_number, field, text);
			case TypeCode::u32:
				return add_value<uint32_t>(builder, line_number, field, text);
			case TypeCode::u64:
				return add_value<uint64_t>(builder, line_number, field, text);

			case TypeCode::i8:
				return add_value<int8_t>(builder, line_number, field, text);
			case TypeCode::i16:
				return add_value<int16_t>(builder, line_number, field, text);
			case TypeCode::i32:
				return add_value<int32_t>(builder, line_number, field, text);
			case TypeCode::i64:
				return add_value<int64_t>(builder, line_number, field, text);

			case TypeCode::f32:
				return add_value<float>(builder, line_number, field, text);
			case TypeCode::f64:
				return add_value<double>(builder, line_number, field, text);

			default:
				DebugAssert(false);
				return false;
		}
	}

	template <typename T>
	bool add_value(const BlackboardBuilder& builder, const size_t line_number, const char* const field, const char* const text) const
	{
		T value = {};
		if (!parse(text, value))
		{
			printf("Alarms: %s:%zu: %s isn't a %s\n", alarms_path, line_number, text, get_type_name<T>());
			return false;
		}

		Output<T> output;
		if (!builder.add(field, output, value))
		{
			printf("Alarms: %s:%zu: couldn't add %s to the blackboard\n", alarms_path, line_number, field);
			return false;
		}

		return true;
	}

	//The type the blackboard holds the device as.
	static bool find_type(const BlackboardBuilder& builder, const char* const name, TypeCode& type_code)
	{
		const size_t count = sizeof(type_code_names) / sizeof(type_code_names[0]);
		for (size_t i = 0; i < count; i++)
		{
			input_token_t token(static_cast<TypeCode>(i));
			if (builder.get(name, token))
			{
				type_code = token.type;
				return true;
			}
		}

		return false;
	}

	//Whether the text is a value, not a device's name.
	static bool is_literal(const char* const text)
	{
		if (strcmp(text, "true") == 0 || strcmp(text, "false") == 0)
			return true;

		return text[0] != '\0' && strchr("+-.0123456789", text[0]) != nullptr;
	}

	template <typename T>
	static bool parse(const char* const text, T& value)
	{
		if constexpr (std::is_same_v<T, bool>)
		{
			if (strcmp(text, "true") != 0 && strcmp(text, "false") != 0)
				return false;

			value = strcmp(text, "true") == 0;
			return true;
		}
		else if constexpr (std::is_floating_point_v<T>)
		{
			if (strspn(text, "+-.0123456789eE") != strlen(text))
				return false;

			char* end = nullptr;
			const double parsed = strtod(text, &end);
			if (end == text || *end != '\0' || !(std::fabs(parsed) <= std::numeric_limits<T>::max()))
				return false;

			value = static_cast<T>(parsed);
			return true;
		}
		else if constexpr (std::is_signed_v<T>)
		{
			if (strspn(text, "+-0123456789") != strlen(text))
				return false;

			char* end = nullptr;
			errno = 0;
			const long long parsed = strtoll(text, &end, 10);
			if (end == text || *end != '\0' || errno == ERANGE)
				return false;

			if (parsed < std::numeric_limits<T>::min() || parsed > std::numeric_limits<T>::max())
				return false;

			value = static_cast<T>(parsed);
			return true;
		}
		else
		{
			if (strspn(text, "+0123456789") != strlen(text))
				return false;

			char* end = nullptr;
			errno = 0;
			const unsigned long long parsed = strtoull(text, &end, 10);
			if (end == text || *end != '\0' || errno == ERANGE || parsed > std::numeric_limits<T>::max())
				return false;

			value = static_cast<T>(parsed);
			return true;
		}
	}

	//Updates the condition's count, returns whether the condition is active this cycle.
	bool update(const condition_t& condition) const
	{
		const bool test = compare(condition);
		if (condition.persistence == 1)
			return test;

		const uint32_t run = blackboard.get(condition.count);
		const uint32_t count = !test ? 0 : (run < condition.persistence ? run + 1 : condition.persistence);
		blackboard.set(condition.count, count);
		return count >= condition.persistence;
	}

	bool compare(const condition_t& condition) const
	{
		switch (condition.value1.type)
		{
			case TypeCode::bool_:
				return compare<bool>(condition);

			case TypeCode::u8:
				return compare<uint8_t>(condition);
			case TypeCode::u16:
				return compare<uint16_t>(condition);
			case TypeCode::u32:
				return compare<uint32_t>(condition);
			case TypeCode::u64:
				return compare<uint64_t>(condition);

			case TypeCode::i8:
				return compare<int8_t>(condition);
			case TypeCode::i16:
				return compare<int16_t>(condition);
			case TypeCode::i32:
				return compare<int32_t>(condition);
			case TypeCode::i64:
				return compare<int64_t>(condition);

			case TypeCode::f32:
				return compare<float>(condition);
			case TypeCode::f64:
				return compare<double>(condition);

			default:
				DebugAssert(false);
				return false;
		}
	}

	template <typename T>
	bool compare(const condition_t& condition) const
	{
		return alarm_compare(condition.op, blackboard.get<T>(condition.value1), blackboard.get<T>(condition.value2));
	}

	const char* const alarms_path;

	Blackboard blackboard;
	std::vector<alarm_t> alarms;
	std::vector<condition_t> conditions;
};
