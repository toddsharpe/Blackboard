#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"

namespace Block
{
	/*
	 * Tally. Counts the cycles it is active in.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class Tally
	{
		//Its tokens: one for each param and port Tally_block.yaml lists.
		#include "blocks/boost_rec/Tally_tokens.h"

	public:
		constexpr Tally() :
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
			if (b[Active])
				b[Total] = b[Total] + 1;
			b[Frames] = b[Total];
		}

	private:
		T_Blackboard* blackboard;
	};
}
