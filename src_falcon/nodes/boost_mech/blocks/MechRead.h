#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"
#include "src_falcon/boards/BoostMech.h"

namespace Block
{
	/*
	 * MechRead. Reads the booster's mechanisms board: whether the stages parted, the legs are down, and the legs touch.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class MechRead
	{
		//Its tokens: one for each param and port MechRead_block.yaml lists.
		#include "nodes/boost_mech/blocks/MechRead_tokens.h"

	public:
		constexpr MechRead() :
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
			BoostMechBoard::inputs_t read;
			if (!BoostMechBoard::read(read))
				return;

			b[sense_separated] = read.separated;
			b[sense_legs_down] = read.legs_down;
			b[sense_contact] = read.contact;
		}

	private:
		T_Blackboard* blackboard;
	};
}
