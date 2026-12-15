#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"

namespace Block
{
	/*
	 * Gather. Gathers the values it reads into an array, with zero where it reads none.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class Gather
	{
		//Its tokens: one for each param and port Gather_block.yaml lists.
		#include "blocks/boost_mon/Gather_tokens.h"

	public:
		constexpr Gather() :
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
			for (size_t i = 0; i < Out.count; i++)
				b[Out[i]] = i < In.count ? b[In[i]] : 0.0f;
		}

	private:
		T_Blackboard* blackboard;
	};
}
