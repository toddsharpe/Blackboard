#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"
#include <cstdio>

namespace Block
{
	/*
	 * Latch. The igniter's continuity and fired latch.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class Latch
	{
		//Its tokens: one for each param and port Latch_block.yaml lists.
		#include "nodes/pyro/blocks/Latch_tokens.h"

	public:
		constexpr Latch() :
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
			const bool whole = b[Continuity] > continuity;
			b[igniter_continuity] = whole;

			//Fired once, when told to fire through a whole bridge wire.
			if (b[seq_igniter_fire] && whole && !b[igniter_fired])
			{
				b[igniter_fired] = true;
				printf("igniter fired\n");
			}
		}

	private:
		static constexpr float continuity = 1.0f;

		T_Blackboard* blackboard;
	};
}
