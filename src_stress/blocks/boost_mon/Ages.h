#pragma once

#include <algorithm>
#include <cstdint>

#include "core_s/StaticPort.h"
#include "core/time.h"

namespace Block
{
	/*
	 * Ages. How old each sender's last frame is by the cycle time it was sent with, and the oldest of them.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class Ages
	{
		//Its tokens: one for each param and port Ages_block.yaml lists.
		#include "blocks/boost_mon/Ages_tokens.h"

	public:
		constexpr Ages() :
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
			int64_t oldest = 0;
			for (size_t i = 0; i < Age.count; i++)
			{
				//A sender not heard yet has no age.
				const int64_t age = i < Stamps.count && b[Counts[i]] > 0 ? b[CycleTime] - b[Stamps[i]] : 0;
				b[Age[i]] = age;
				oldest = std::max(oldest, age);
			}
			b[Oldest] = oldest;
		}

	private:
		T_Blackboard* blackboard;
	};
}
