#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"
#include "src_falcon/boards/Fin.h"

namespace Block
{
	/*
	 * FinWrite. Drives a grid fin controller's board: the fins' deployment, and one angle for both fins while they
	 * track.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class FinWrite
	{
		//Its tokens: one for each param and port FinWrite_block.yaml lists.
		#include "nodes/fin/blocks/FinWrite_tokens.h"

	public:
		constexpr FinWrite() :
			blackboard()
		{

		}

		bool init(T_Blackboard& blackboard)
		{
			//Everything off until the first cycle says otherwise.
			this->blackboard = &blackboard;
			FinBoard::write({});
			return true;
		}

		void dispatch(const nano_t time)
		{
			T_Blackboard& b = *blackboard;
			const float angle = b[Track] ? b[Command] : 0.0f;
			FinBoard::write({ b[Deploy], { angle, angle } });
		}

	private:
		T_Blackboard* blackboard;
	};
}
