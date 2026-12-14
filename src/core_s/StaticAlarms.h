#pragma once

#include "core_s/StaticBlackboard.h"
#include "core/alarm_ops.h"
#include "core/assert.h"
#include "core/time.h"
#include <type_traits>

/*
 * Static Condition. Compares two keys of the blackboard, which hold the same type. Count names the key holding the
 * condition's run of true cycles, when its persistence is over 1.
 */
template <static_name_t Value1, AlarmOp Op, static_name_t Value2, uint32_t Persistence = 1, static_name_t Count = "">
struct static_condition_t
{
	//Updates the condition's count, returns whether the condition is active this cycle.
	template <typename T_Blackboard>
	static bool update(T_Blackboard& blackboard)
	{
		using T_Value = decltype(blackboard.template get<Value1>());
		static_assert(std::is_same_v<T_Value, decltype(blackboard.template get<Value2>())>,
			"StaticAlarms: a condition's two values aren't the same type");
		static_assert((!std::is_same_v<T_Value, bool> && !std::is_enum_v<T_Value>) || Op == AlarmOp::eq || Op == AlarmOp::ne,
			"StaticAlarms: a bool or an enum compares only by eq or ne");
		static_assert(Persistence >= 1, "StaticAlarms: a persistence is 1 or more");

		const bool test = alarm_compare(Op, blackboard.template get<Value1>(), blackboard.template get<Value2>());
		if constexpr (Persistence == 1)
		{
			return test;
		}
		else
		{
			static_assert(std::is_same_v<decltype(blackboard.template get<Count>()), uint32_t>,
				"StaticAlarms: a condition's count isn't a u32");

			const uint32_t run = blackboard.template get<Count>();
			const uint32_t count = !test ? 0 : (run < Persistence ? run + 1 : Persistence);
			blackboard.template set<Count>(count);
			return count >= Persistence;
		}
	}
};

/*
 * Static Alarm. Alarm, Inhibit and Alarmed name the alarm's three bool keys on the blackboard.
 */
template <static_name_t Alarm, static_name_t Inhibit, static_name_t Alarmed, AlarmWhen When, typename... Conditions>
struct static_alarm_t
{
	template <typename T_Blackboard>
	static void update(T_Blackboard& blackboard)
	{
		static_assert(sizeof...(Conditions) > 0, "StaticAlarms: an alarm has no conditions");
		static_assert(std::is_same_v<decltype(blackboard.template get<Alarm>()), bool>
			&& std::is_same_v<decltype(blackboard.template get<Inhibit>()), bool>
			&& std::is_same_v<decltype(blackboard.template get<Alarmed>()), bool>,
			"StaticAlarms: an alarm, its inhibit or its latch isn't a bool");

		//Every condition updates its count, whatever the others say.
		const bool actives[] = { Conditions::update(blackboard)... };
		bool held = When == AlarmWhen::all;
		for (const bool active : actives)
			held = When == AlarmWhen::all ? (held && active) : (held || active);

		const bool value = !blackboard.template get<Inhibit>() && held;
		blackboard.template set<Alarm>(value);
		blackboard.template set<Alarmed>(blackboard.template get<Alarmed>() || value);
	}
};

/*
 * Static Alarms. The same rules as Alarms, and as Control's alarms.
 *
 * The alarms are template arguments, one static_alarm_t each, and every device they use is already a key of the
 * blackboard. For a node of a vehicle, tools/gen/alarms2cpp.py writes the list from the node's alarms file, and puts
 * the alarms' devices on the node's blackboard.
 */
template <typename T_Blackboard, typename... Alarms>
class StaticAlarms
{
	static_assert(sizeof...(Alarms) > 0, "StaticAlarms: no alarms");

public:
	constexpr StaticAlarms() :
		blackboard()
	{

	}

	bool init(T_Blackboard& blackboard)
	{
		this->blackboard = &blackboard;
		return true;
	}

	void dispatch(const nano_t time)
	{
		if (blackboard == nullptr)
		{
			DebugAssert(false);
			return;
		}

		(Alarms::update(*blackboard), ...);
	}

private:
	T_Blackboard* blackboard;
};
