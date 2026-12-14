#pragma once

#include "core_rt/Blackboard.h"
#include "core/time.h"
#include "core/type_codes.h"

/*
 * Cmd Receiver.
 */
class CmdReceiver
{
public:
	CmdReceiver() :
		blackboard()
	{

	}

	bool init(const BlackboardBuilder& builder)
	{
		blackboard = builder.blackboard();
		return true;
	}

	void dispatch(const nano_t time)
	{
		//Mock command
		const TypeCode type_code = TypeCode::u32;
		const BlackboardID device_hash = blackboard_id("Mock.Device");
		const uint32_t value = 5;

		switch (type_code)
		{
			case TypeCode::bool_:
				blackboard.set<bool>(device_hash, value != 0);
				break;

			case TypeCode::u8:
				blackboard.set<uint8_t>(device_hash, static_cast<uint8_t>(value));
				break;
			case TypeCode::u16:
				blackboard.set<uint16_t>(device_hash, static_cast<uint16_t>(value));
				break;
			case TypeCode::u32:
				blackboard.set<uint32_t>(device_hash, static_cast<uint32_t>(value));
				break;
			case TypeCode::u64:
				blackboard.set<uint64_t>(device_hash, static_cast<uint64_t>(value));
				break;

			case TypeCode::i8:
				blackboard.set<int8_t>(device_hash, static_cast<int8_t>(value));
				break;
			case TypeCode::i16:
				blackboard.set<int16_t>(device_hash, static_cast<int16_t>(value));
				break;
			case TypeCode::i32:
				blackboard.set<int32_t>(device_hash, static_cast<int32_t>(value));
				break;
			case TypeCode::i64:
				blackboard.set<int64_t>(device_hash, static_cast<int64_t>(value));
				break;

			case TypeCode::f32:
				blackboard.set<float>(device_hash, static_cast<float>(value));
				break;
			case TypeCode::f64:
				blackboard.set<double>(device_hash, static_cast<double>(value));
				break;

			default:
				DebugAssert(false);
				break;
		}
	}

private:
	Blackboard blackboard;
};
