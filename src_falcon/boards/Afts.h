#pragma once

#include "src_falcon/boards/SimLink.h"

/*
 * A flight termination system's board. What it senses comes from the sim node, and what it drives goes there.
 */
namespace AftsBoard
{
	struct inputs_t
	{
		float altitude;
		float climb;
		float pitch;
		float rate;
		float accel;
	};

	struct outputs_t
	{
		bool destruct;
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
