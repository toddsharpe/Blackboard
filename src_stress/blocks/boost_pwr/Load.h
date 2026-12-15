#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"

namespace Block
{
	/*
	 * Load. The current the core draws: a base on its own battery, and more for each group of engines it runs.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class Load
	{
		//Its tokens: one for each param and port Load_block.yaml lists.
		#include "blocks/boost_pwr/Load_tokens.h"

	public:
		constexpr Load() :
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
			float amps = 0.0f;
			if (b[Internal])
			{
				amps = Base;
				for (size_t i = 0; i < Running.count; i++)
					amps += b[Running[i]] ? Each : 0.0f;
			}
			b[Amps] = amps;
		}

	private:
		T_Blackboard* blackboard;
	};
}
