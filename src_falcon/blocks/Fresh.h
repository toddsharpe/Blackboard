#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"

namespace Block
{
	/*
	 * Fresh. Whether a frame came within the last Within nanoseconds.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class Fresh
	{
		//Its tokens: one for each param and port Fresh_block.yaml lists.
		#include "blocks/Fresh_tokens.h"

	public:
		constexpr Fresh() :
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
			//Heard once at least, and the last frame no older than the instance allows.
			const bool fresh = b[Count] > 0
				&& b[CycleTime] - b[Time] <= Within;
			b[Fresh_output] = fresh;
		}

	private:
		T_Blackboard* blackboard;
	};
}
