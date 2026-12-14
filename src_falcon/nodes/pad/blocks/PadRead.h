#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"
#include "src_falcon/boards/Pad.h"

namespace Block
{
	/*
	 * PadRead. Reads the pad's board: whether the clamps are open.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class PadRead
	{
		//Its tokens: one for each param and port PadRead_block.yaml lists.
		#include "nodes/pad/blocks/PadRead_tokens.h"

	public:
		constexpr PadRead() :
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
			PadBoard::inputs_t read;
			if (!PadBoard::read(read))
				return;

			b[clamps_open] = read.clamps_open;
		}

	private:
		T_Blackboard* blackboard;
	};
}
