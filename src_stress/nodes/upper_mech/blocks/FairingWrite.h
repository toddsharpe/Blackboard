#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"
#include "src_stress/boards/UpperMech.h"

namespace Block
{
	/*
	 * FairingWrite. Drives the upper stage's mechanisms board: the fairing's jettison.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class FairingWrite
	{
		//Its tokens: one for each param and port FairingWrite_block.yaml lists.
		#include "nodes/upper_mech/blocks/FairingWrite_tokens.h"

	public:
		constexpr FairingWrite() :
			blackboard()
		{

		}

		bool init(T_Blackboard& blackboard)
		{
			//Everything off until the first cycle says otherwise.
			this->blackboard = &blackboard;
			UpperMechBoard::write({});
			return true;
		}

		void dispatch(const nano_t time)
		{
			T_Blackboard& b = *blackboard;
			UpperMechBoard::write({ b[Jettison] });
		}

	private:
		T_Blackboard* blackboard;
	};
}
