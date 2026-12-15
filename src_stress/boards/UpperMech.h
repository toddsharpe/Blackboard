#pragma once

#include "src_stress/boards/SimLink.h"

/*
 * The upper stage's mechanisms board. What it senses comes from the sim node, and what it drives goes there.
 */
namespace UpperMechBoard
{
	struct inputs_t
	{
		bool fairing_gone;
	};

	struct outputs_t
	{
		bool jettison;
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
