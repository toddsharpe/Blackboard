#pragma once

#include "src_stress/boards/SimLink.h"

/*
 * The booster's mechanisms board. What it senses comes from the sim node, and what it drives goes there.
 */
namespace BoostMechBoard
{
	struct inputs_t
	{
		bool separated;
		bool legs_down;
		bool contact;
	};

	struct outputs_t
	{
		bool separate;
		bool legs;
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
