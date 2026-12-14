#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"
#include "src_falcon/boards/Gnc.h"

namespace Block
{
	/*
	 * GncWrite. Drives a guidance computer's board: the cold gas thrusters.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class GncWrite
	{
		//Its tokens: one for each param and port GncWrite_block.yaml lists.
		#include "blocks/gnc/GncWrite_tokens.h"

	public:
		constexpr GncWrite() :
			blackboard()
		{

		}

		bool init(T_Blackboard& blackboard)
		{
			//Everything off until the first cycle says otherwise.
			this->blackboard = &blackboard;
			GncBoard::write({});
			return true;
		}

		void dispatch(const nano_t time)
		{
			T_Blackboard& b = *blackboard;
			GncBoard::write({ b[Rcs] });
		}

	private:
		T_Blackboard* blackboard;
	};
}
