#pragma once

#include "core_s/StaticBlackboard.h"
#include "core/Udp.h"
#include "core/assert.h"
#include "core/pack.h"
#include "core/time.h"
#include "core/type_codes.h"
#include <cmath>
#include <cstring>

//An enum device and how many values it has, the first of them zero.
struct static_limit_t
{
	BlackboardID id;
	uint32_t count;
};

/*
 * Static Cmd Receiver.
 *
 * Given an endpoint at init, each dispatch takes the command frames waiting there. A command sets one device, and is
 * the frame Control's operators send. All integers little endian:
 *
 *   0   u8        the frame's type, 2
 *   1   7 bytes   the name of the node it is for, zero padded
 *   8   i64       when it was sent
 *   16  u32       the device, the hash of its name
 *   20  u8        the device's type code, then three bytes of padding
 *   24  8 bytes   the value, a narrower one zero extended
 *
 * A frame for another node is ignored, so several nodes can share an endpoint. A value of the wrong type, or a float
 * that isn't a number, is refused. Valid and Invalid name the u32 devices that count the node's own commands, taken and
 * refused, and Rejected the one that counts frames that weren't commands at all; leave them out to keep no count.
 *
 * A device that holds an enum is a u32 on the blackboard, which would take any number. Given the node's enum devices
 * at init, each with how many values it has, a command for one is refused any other value: a machine put in a state
 * it doesn't have would have no way out of it.
 *
 * With no endpoint, each dispatch takes one mock command, refused the same way.
 */
template <typename T_Blackboard, static_name_t Valid = "", static_name_t Invalid = "", static_name_t Rejected = "">
class StaticCmdReceiver
{
public:
	constexpr StaticCmdReceiver() :
		blackboard(),
		node(),
		limits(),
		limit_count(),
		receiver()
	{

	}

	bool init(T_Blackboard& blackboard, const static_limit_t* const limits = nullptr, const size_t limit_count = 0)
	{
		this->blackboard = &blackboard;
		this->limits = limits;
		this->limit_count = limit_count;
		return true;
	}

	bool init(T_Blackboard& blackboard, const Udp::endpoint_t& endpoint, const char* const node, const static_limit_t* const limits = nullptr, const size_t limit_count = 0)
	{
		this->blackboard = &blackboard;
		this->limits = limits;
		this->limit_count = limit_count;
		for (size_t i = 0; i < node_size; i++)
			this->node[i] = '\0';
		for (size_t i = 0; i < node_size && node[i] != '\0'; i++)
			this->node[i] = node[i];
		return receiver.init(endpoint);
	}

	void dispatch(const nano_t time)
	{
		if (blackboard == nullptr)
		{
			DebugAssert(false);
			return;
		}

		if (!receiver.is_open())
		{
			//Mock command
			const TypeCode type_code = TypeCode::u32;
			const BlackboardID device_hash = blackboard_id("Mock.Device");
			const uint32_t value = 5;

			const mock_value_t mock = { value };
			if (within(type_code, device_hash, mock))
				set(type_code, device_hash, mock);
			return;
		}

		//A byte more than a frame, so a longer one shows.
		uint8_t buffer[frame_size + 1] = {};
		for (size_t i = 0; i < max_frames; i++)
		{
			const size_t length = receiver.read(buffer, sizeof(buffer));
			if (length == 0)
				break;

			take(buffer, length);
		}
	}

private:
	static constexpr uint8_t frame_type = 2;
	static constexpr size_t frame_size = 32;
	static constexpr size_t node_size = 7;
	static constexpr size_t max_frames = 16;
	static constexpr bool counted = Valid.value[0] != '\0';

	//A mock command's value, cast to the device's type.
	struct mock_value_t
	{
		template <typename T>
		T as() const
		{
			return static_cast<T>(value);
		}

		uint32_t value;
	};

	//A command frame's value, unpacked as the device's type.
	struct frame_value_t
	{
		template <typename T>
		T as() const
		{
			T value = {};
			unpack_le(bytes, value);
			return value;
		}

		//Whether the value, read as this type, is one a device can take.
		bool is_number(const TypeCode type_code) const
		{
			if (type_code == TypeCode::f32)
				return std::isfinite(as<float>());
			if (type_code == TypeCode::f64)
				return std::isfinite(as<double>());
			return true;
		}

		const uint8_t* bytes;
	};

	void take(const uint8_t* const buffer, const size_t length)
	{
		//Not a command.
		if (length != frame_size || buffer[0] != frame_type)
		{
			if constexpr (Rejected.value[0] != '\0')
				blackboard->template set<Rejected>(blackboard->template get<Rejected>() + 1);
			return;
		}

		//Another node's.
		if (memcmp(buffer + 1, node, node_size) != 0)
			return;

		BlackboardID device = 0;
		unpack_le(buffer + 16, device);
		const uint8_t type = buffer[20];
		const TypeCode type_code = static_cast<TypeCode>(type);
		const frame_value_t value = { buffer + 24 };
		count(type <= static_cast<uint8_t>(TypeCode::f64) && value.is_number(type_code) && within(type_code, device, value) && set(type_code, device, value));
	}

	//Whether the value is one the device has, when the device is one of the enums given at init.
	template <typename T_Value>
	bool within(const TypeCode type_code, const BlackboardID device, const T_Value& value) const
	{
		if (type_code != TypeCode::u32)
			return true;

		for (size_t i = 0; i < limit_count; i++)
		{
			if (limits[i].id == device)
				return value.template as<uint32_t>() < limits[i].count;
		}

		return true;
	}

	void count(const bool valid)
	{
		if constexpr (counted)
		{
			if (valid)
				blackboard->template set<Valid>(blackboard->template get<Valid>() + 1);
			else
				blackboard->template set<Invalid>(blackboard->template get<Invalid>() + 1);
		}
	}

	//Sets the device matching the hash and type code. Value gives the value as that type.
	template <typename T_Value>
	bool set(const TypeCode type_code, const BlackboardID device_hash, const T_Value& value)
	{
		switch (type_code)
		{
			case TypeCode::bool_:
				return blackboard->template set<bool>(device_hash, value.template as<bool>());

			case TypeCode::u8:
				return blackboard->template set<uint8_t>(device_hash, value.template as<uint8_t>());
			case TypeCode::u16:
				return blackboard->template set<uint16_t>(device_hash, value.template as<uint16_t>());
			case TypeCode::u32:
				return blackboard->template set<uint32_t>(device_hash, value.template as<uint32_t>());
			case TypeCode::u64:
				return blackboard->template set<uint64_t>(device_hash, value.template as<uint64_t>());

			case TypeCode::i8:
				return blackboard->template set<int8_t>(device_hash, value.template as<int8_t>());
			case TypeCode::i16:
				return blackboard->template set<int16_t>(device_hash, value.template as<int16_t>());
			case TypeCode::i32:
				return blackboard->template set<int32_t>(device_hash, value.template as<int32_t>());
			case TypeCode::i64:
				return blackboard->template set<int64_t>(device_hash, value.template as<int64_t>());

			case TypeCode::f32:
				return blackboard->template set<float>(device_hash, value.template as<float>());
			case TypeCode::f64:
				return blackboard->template set<double>(device_hash, value.template as<double>());

			default:
				DebugAssert(false);
				return false;
		}
	}

	T_Blackboard* blackboard;
	char node[node_size + 1];
	const static_limit_t* limits;
	size_t limit_count;
	Udp::Receiver receiver;
};
