#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"

namespace Block
{
	/*
	 * Drops. Counts the times a link that was connected stopped being so.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class Drops
	{
		//Its tokens: one for each param and port Drops_block.yaml lists.
		#include "blocks/Drops_tokens.h"

	public:
		constexpr Drops() :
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
			const bool connected = b[Connected];
			if (b[Was] && !connected)
				b[Total] = b[Total] + 1;
			b[Was] = connected;
			b[Count] = b[Total];
		}

	private:
		T_Blackboard* blackboard;
	};
}
