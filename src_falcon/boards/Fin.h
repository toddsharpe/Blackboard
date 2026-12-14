#pragma once

#include "src_falcon/boards/SimLink.h"

/*
 * A grid fin controller's board. What it senses comes from the sim node, and what it drives goes there.
 */
namespace FinBoard
{
	struct inputs_t
	{
		float position[2];
		bool deployed;
	};

	struct outputs_t
	{
		bool deploy;
		float angle[2];
	};

	inline bool read(inputs_t& in)
	{
		return SimLink::receive(in);
	}

	inline bool write(const outputs_t& out)
	{
		return SimLink::send(out);
	}
}
