#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"

namespace Block
{
	/*
	 * Above. Whether a value is above a threshold.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class Above
	{
		//Its tokens: one for each param and port Above_block.yaml lists.
		#include "blocks/Above_tokens.h"

	public:
		constexpr Above() :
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
			b[Result] = b[Value] > Threshold;
		}

	private:
		T_Blackboard* blackboard;
	};
}
