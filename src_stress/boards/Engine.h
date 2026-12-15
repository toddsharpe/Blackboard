#pragma once

#include "src_stress/boards/SimLink.h"

/*
 * An engine controller's board. What it senses comes from the sim node, and what it drives goes there.
 */
namespace EngineBoard
{
	struct inputs_t
	{
		float pressure;
		float gimbal;
	};

	struct outputs_t
	{
		bool valve;
		bool igniter;
		float throttle;
		float gimbal;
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
