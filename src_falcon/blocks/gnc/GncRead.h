#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"
#include "src_falcon/boards/Gnc.h"

namespace Block
{
	/*
	 * GncRead. Reads a guidance computer's board: where the stage is, how it moves and what propellant it has left.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class GncRead
	{
		//Its tokens: one for each param and port GncRead_block.yaml lists.
		#include "blocks/gnc/GncRead_tokens.h"

	public:
		constexpr GncRead() :
			blackboard()
		{

		}

		bool init(T_Blackboard& blackboard)
		{
			this->blackboard = &blackboard;
			return true;
		}

		void dispatch(const nano_t time)
		{
			T_Blackboard& b = *blackboard;
			//What it last read stands until the board has something new.
			GncBoard::inputs_t read;
			if (!GncBoard::read(read))
				return;

			b[nav_x] = read.x;
			b[nav_z] = read.z;
			b[nav_vx] = read.vx;
			b[nav_vz] = read.vz;
			b[nav_pitch] = read.pitch;
			b[nav_rate] = read.rate;
			b[nav_accel] = read.accel;
			b[tank_prop] = read.prop;
		}

	private:
		T_Blackboard* blackboard;
	};
}
