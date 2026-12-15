#pragma once

#include <algorithm>

#include "core_s/StaticPort.h"
#include "core/time.h"

namespace Block
{
	/*
	 * Spread. The least, the greatest and the mean of an array's values.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class Spread
	{
		//Its tokens: one for each param and port Spread_block.yaml lists.
		#include "blocks/boost_mon/Spread_tokens.h"

	public:
		constexpr Spread() :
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
			float least = b[Values[0]];
			float greatest = b[Values[0]];
			float sum = 0.0f;
			for (size_t i = 0; i < Values.count; i++)
			{
				const float value = b[Values[i]];
				least = std::min(least, value);
				greatest = std::max(greatest, value);
				sum += value;
			}
			b[Min] = least;
			b[Max] = greatest;
			b[Mean] = sum / Values.count;
		}

	private:
		T_Blackboard* blackboard;
	};
}
