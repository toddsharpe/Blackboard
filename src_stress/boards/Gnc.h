#pragma once

#include "src_stress/boards/SimLink.h"

/*
 * A guidance computer's board. What it senses comes from the sim node, and what it drives goes there.
 */
namespace GncBoard
{
	struct inputs_t
	{
		float x;
		float z;
		float vx;
		float vz;
		float pitch;
		float rate;
		float accel;
		float prop;
	};

	struct outputs_t
	{
		float rcs;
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
