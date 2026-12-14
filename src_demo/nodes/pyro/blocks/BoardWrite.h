#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"
#include "src_demo/nodes/pyro/Board.h"

namespace Block
{
	/*
	 * BoardWrite. Drives the pyro board's hardware.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class BoardWrite
	{
		//Its tokens: one for each param and port BoardWrite_block.yaml lists.
		#include "nodes/pyro/blocks/BoardWrite_tokens.h"

	public:
		constexpr BoardWrite() :
			blackboard()
		{

		}

		bool init(T_Blackboard& blackboard)
		{
			this->blackboard = &blackboard;
			PyroBoard::write({ false, false });
			return true;
		}

		void dispatch(const nano_t time)
		{
			T_Blackboard& b = *blackboard;
			PyroBoard::write({ b[Arm], b[Fire] });
		}

	private:
		T_Blackboard* blackboard;
	};
}
