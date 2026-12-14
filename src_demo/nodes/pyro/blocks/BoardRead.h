#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"
#include "src_demo/nodes/pyro/Board.h"

namespace Block
{
	/*
	 * BoardRead. Reads the pyro board's hardware.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class BoardRead
	{
		//Its tokens: one for each param and port BoardRead_block.yaml lists.
		#include "nodes/pyro/blocks/BoardRead_tokens.h"

	public:
		constexpr BoardRead() :
			blackboard()
		{

		}

		bool init(T_Blackboard& blackboard)
		{
			this->blackboard = &blackboard;
			blackboard[board_in_bus] = PyroBoard::bus;
			return true;
		}

		void dispatch(const nano_t time)
		{
			T_Blackboard& b = *blackboard;
			PyroBoard::inputs_t in = { b[board_in_bus], b[board_in_continuity] };
			PyroBoard::read(in);
			b[board_in_bus] = in.bus;
			b[board_in_continuity] = in.continuity;
		}

	private:
		T_Blackboard* blackboard;
	};
}
