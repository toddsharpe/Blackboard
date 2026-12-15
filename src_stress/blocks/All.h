#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"

namespace Block
{
	/*
	 * All. Whether every flag it reads is true.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class All
	{
		//Its tokens: one for each param and port All_block.yaml lists.
		#include "blocks/All_tokens.h"

	public:
		constexpr All() :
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
			bool all = true;
			for (size_t i = 0; i < Flags.count; i++)
				all = all && b[Flags[i]];
			b[Result] = all;
		}

	private:
		T_Blackboard* blackboard;
	};
}
