#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

//How a condition compares its two values.
enum class AlarmOp : uint8_t
{
	gt,
	gte,
	lt,
	lte,
	eq,
	ne
};

const char alarm_op_names[][4] =
{
	"gt",
	"gte",
	"lt",
	"lte",
	"eq",
	"ne"
};

//Whether an alarm needs all of its conditions, or any one.
enum class AlarmWhen : uint8_t
{
	all,
	one
};

inline bool find_alarm_op(const char* name, AlarmOp& op)
{
	const size_t count = sizeof(alarm_op_names) / sizeof(alarm_op_names[0]);
	for (size_t i = 0; i < count; i++)
	{
		if (strcmp(alarm_op_names[i], name) == 0)
		{
			op = static_cast<AlarmOp>(i);
			return true;
		}
	}

	return false;
}

template <typename T>
constexpr bool alarm_compare(const AlarmOp op, const T value1, const T value2)
{
	switch (op)
	{
		case AlarmOp::gt:
			return value1 > value2;
		case AlarmOp::gte:
			return value1 >= value2;
		case AlarmOp::lt:
			return value1 < value2;
		case AlarmOp::lte:
			return value1 <= value2;
		case AlarmOp::eq:
			return value1 == value2;
		case AlarmOp::ne:
			return value1 != value2;
	}

	return false;
}
