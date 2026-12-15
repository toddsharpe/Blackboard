#pragma once

#include "src_stress/boards/SimLink.h"

/*
 * The pad's board. What it senses comes from the sim node, and what it drives goes there.
 */
namespace PadBoard
{
	struct inputs_t
	{
		bool clamps_open;
	};

	struct outputs_t
	{
		bool release;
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
