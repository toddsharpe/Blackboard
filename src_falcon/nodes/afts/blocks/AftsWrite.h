#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"
#include "src_falcon/boards/Afts.h"

namespace Block
{
	/*
	 * AftsWrite. Drives a flight termination system's board: the destruct charge.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class AftsWrite
	{
		//Its tokens: one for each param and port AftsWrite_block.yaml lists.
		#include "nodes/afts/blocks/AftsWrite_tokens.h"

	public:
		constexpr AftsWrite() :
			blackboard()
		{

		}

		bool init(T_Blackboard& blackboard)
		{
			//Everything off until the first cycle says otherwise.
			this->blackboard = &blackboard;
			AftsBoard::write({});
			return true;
		}

		void dispatch(const nano_t time)
		{
			T_Blackboard& b = *blackboard;
			AftsBoard::write({ b[Destruct] });
		}

	private:
		T_Blackboard* blackboard;
	};
}
