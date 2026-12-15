#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"
#include "src_stress/boards/UpperMech.h"

namespace Block
{
	/*
	 * FairingRead. Reads the upper stage's mechanisms board: whether the fairing is gone.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class FairingRead
	{
		//Its tokens: one for each param and port FairingRead_block.yaml lists.
		#include "nodes/upper_mech/blocks/FairingRead_tokens.h"

	public:
		constexpr FairingRead() :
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
			UpperMechBoard::inputs_t read;
			if (!UpperMechBoard::read(read))
				return;

			b[sense_fairing_gone] = read.fairing_gone;
		}

	private:
		T_Blackboard* blackboard;
	};
}
