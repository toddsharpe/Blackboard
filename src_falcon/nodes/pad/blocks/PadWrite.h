#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"
#include "src_falcon/boards/Pad.h"

namespace Block
{
	/*
	 * PadWrite. Drives the pad's board: the clamps' release.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class PadWrite
	{
		//Its tokens: one for each param and port PadWrite_block.yaml lists.
		#include "nodes/pad/blocks/PadWrite_tokens.h"

	public:
		constexpr PadWrite() :
			blackboard()
		{

		}

		bool init(T_Blackboard& blackboard)
		{
			//Everything off until the first cycle says otherwise.
			this->blackboard = &blackboard;
			PadBoard::write({});
			return true;
		}

		void dispatch(const nano_t time)
		{
			T_Blackboard& b = *blackboard;
			PadBoard::write({ b[Release] });
		}

	private:
		T_Blackboard* blackboard;
	};
}
