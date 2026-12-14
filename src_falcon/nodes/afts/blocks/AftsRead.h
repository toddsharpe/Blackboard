#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"
#include "src_falcon/boards/Afts.h"

namespace Block
{
	/*
	 * AftsRead. Reads a flight termination system's board: its own sense of where the stage is and how it moves.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class AftsRead
	{
		//Its tokens: one for each param and port AftsRead_block.yaml lists.
		#include "nodes/afts/blocks/AftsRead_tokens.h"

	public:
		constexpr AftsRead() :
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
			AftsBoard::inputs_t read;
			if (!AftsBoard::read(read))
				return;

			b[nav_altitude] = read.altitude;
			b[nav_climb] = read.climb;
			b[nav_pitch] = read.pitch;
			b[nav_rate] = read.rate;
			b[nav_accel] = read.accel;
		}

	private:
		T_Blackboard* blackboard;
	};
}
