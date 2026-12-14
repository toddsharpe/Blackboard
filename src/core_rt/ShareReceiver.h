#pragma once

#include "core_rt/Blackboard.h"
#include "core/time.h"
#include "core/type_codes.h"
#include <cstdio>
#include <vector>

/*
 * Share Receiver.
 *
 * The devices it receives come from a text file, one per line: the device's name on the blackboard, then the name of
 * its type code. It creates each one on the blackboard.
 *
 *   Engine.Thrust f32
 *   Engine.Armed bool
 */
class ShareReceiver
{
public:
	ShareReceiver(const char* const devices_path) :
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
			printf("ShareReceiver: can't open %s\n", devices_path);
			return false;
		}

		const bool loaded = load(builder, file);
		fclose(file);
		if (!loaded)
			return false;

		blackboard = builder.blackboard();
		return true;
	}

	void dispatch(const nano_t time)
	{

	}

private:
	bool load(const BlackboardBuilder& builder, FILE* const file)
	{
		tokens.clear();

		char line[128] = {};
		size_t line_number = 0;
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
				printf("ShareReceiver: %s:%zu: %s has no type\n", devices_path, line_number, name);
				return false;
			}

			TypeCode type_code;
			if (!find_type_code(type_name, type_code))
			{
				printf("ShareReceiver: %s:%zu: %s isn't a type\n", devices_path, line_number, type_name);
				return false;
			}

			output_token_t token(type_code);
			if (!builder.add(name, token))
			{
				printf("ShareReceiver: %s:%zu: couldn't add %s to the blackboard as %s\n", devices_path, line_number, name, type_name);
				return false;
			}

			tokens.push_back(token);
		}

		return true;
	}

	const char* const devices_path;

	Blackboard blackboard;
	std::vector<output_token_t> tokens;
};
