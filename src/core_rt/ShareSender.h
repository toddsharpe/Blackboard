#pragma once

#include "core_rt/Blackboard.h"
#include "core/pack.h"
#include "core/time.h"
#include "core/type_codes.h"
#include <cstdio>
#include <vector>

/*
 * Share Sender.
 *
 * The devices it shares come from a text file, one per line: the device's name on the blackboard, then the name of
 * its type code.
 *
 *   Engine.Thrust f32
 *   Engine.Armed bool
 */
class ShareSender
{
public:
	ShareSender(const char* const devices_path) :
		devices_path(devices_path),
		blackboard(),
		tokens()
	{

	}

	bool init(const BlackboardBuilder& builder)
	{
		FILE* const file = fopen(devices_path, "r");
		if (file == nullptr)
		{
			printf("ShareSender: can't open %s\n", devices_path);
			return false;
		}

		const bool loaded = load(builder, file);
		fclose(file);
		if (!loaded)
		{
			tokens.clear();
			return false;
		}

		blackboard = builder.blackboard();
		return true;
	}

	void dispatch(const nano_t time)
	{
		//The devices' values in file order, little endian, no padding.
		uint8_t buffer[max_size] = {};
		size_t length = 0;
		for (const input_token_t& token : tokens)
			length += pack(token, buffer + length);
	}

private:
	static constexpr size_t max_size = 256;

	bool load(const BlackboardBuilder& builder, FILE* const file)
	{
		tokens.clear();

		char line[128] = {};
		size_t line_number = 0;
		size_t size = 0;
		while (fgets(line, sizeof(line), file) != nullptr)
		{
			line_number++;

			char name[65] = {};
			char type_name[8] = {};
			const int fields = sscanf(line, "%64s %7s", name, type_name);
			if (fields <= 0)
				continue;

			if (fields != 2)
			{
				printf("ShareSender: %s:%zu: %s has no type\n", devices_path, line_number, name);
				return false;
			}

			TypeCode type_code;
			if (!find_type_code(type_name, type_code))
			{
				printf("ShareSender: %s:%zu: %s isn't a type\n", devices_path, line_number, type_name);
				return false;
			}

			input_token_t token(type_code);
			if (!builder.get(name, token))
			{
				printf("ShareSender: %s:%zu: %s isn't on the blackboard as %s\n", devices_path, line_number, name, type_name);
				return false;
			}

			size += get_type_size(type_code);
			if (size > max_size)
			{
				printf("ShareSender: %s:%zu: %s doesn't fit, the buffer holds %zu bytes\n", devices_path, line_number, name, max_size);
				return false;
			}

			tokens.push_back(token);
		}

		return true;
	}

	//Packs the device's value at buffer, returns the bytes written.
	size_t pack(const input_token_t& token, uint8_t* const buffer) const
	{
		switch (token.type)
		{
			case TypeCode::bool_:
				return pack_le(buffer, blackboard.get<bool>(token));

			case TypeCode::u8:
				return pack_le(buffer, blackboard.get<uint8_t>(token));
			case TypeCode::u16:
				return pack_le(buffer, blackboard.get<uint16_t>(token));
			case TypeCode::u32:
				return pack_le(buffer, blackboard.get<uint32_t>(token));
			case TypeCode::u64:
				return pack_le(buffer, blackboard.get<uint64_t>(token));

			case TypeCode::i8:
				return pack_le(buffer, blackboard.get<int8_t>(token));
			case TypeCode::i16:
				return pack_le(buffer, blackboard.get<int16_t>(token));
			case TypeCode::i32:
				return pack_le(buffer, blackboard.get<int32_t>(token));
			case TypeCode::i64:
				return pack_le(buffer, blackboard.get<int64_t>(token));

			case TypeCode::f32:
				return pack_le(buffer, blackboard.get<float>(token));
			case TypeCode::f64:
				return pack_le(buffer, blackboard.get<double>(token));

			default:
				DebugAssert(false);
				return 0;
		}
	}

	const char* const devices_path;

	Blackboard blackboard;
	std::vector<input_token_t> tokens;
};
