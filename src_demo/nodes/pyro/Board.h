#pragma once

/*
 * The pyro board's hardware, simulated: a bus, an arm relay and a fire switch, and an igniter's bridge wire.
 */
namespace PyroBoard
{
	struct inputs_t
	{
		float bus;
		float continuity;
	};

	struct outputs_t
	{
		bool arm;
		bool fire;
	};

	//The bus's volts at rest, and how far it sags while the igniter draws current.
	constexpr float bus = 7.4f;
	constexpr float sag = 0.9f;

	//The volts the continuity sense reads across a whole bridge wire.
	constexpr float sense = 2.5f;

	//How many cycles of current the bridge wire carries before it burns through.
	constexpr int burn = 5;

	inline outputs_t driven = {};
	inline int fired = 0;

	inline bool read(inputs_t& in)
	{
		const bool whole = fired < burn;
		in.bus = driven.arm && driven.fire && whole ? bus - sag : bus;
		in.continuity = whole ? sense : 0.0f;
		return true;
	}

	inline bool write(const outputs_t& out)
	{
		driven = out;
		if (out.arm && out.fire)
			fired++;
		return true;
	}
}
