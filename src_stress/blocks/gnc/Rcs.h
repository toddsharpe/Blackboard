#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"
#include <algorithm>
#include <cmath>

namespace Block
{
	/*
	 * Rcs. Cold gas thrusters that turn the stage toward a pitch: full one way, full the other, or off. It asks for
	 * the rate that stops at the setpoint, and fires whenever the stage's rate is outside a band around that.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class Rcs
	{
		//Its tokens: one for each param and port Rcs_block.yaml lists.
		#include "blocks/gnc/Rcs_tokens.h"

	public:
		constexpr Rcs() :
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
			if (!b[Active])
			{
				b[Command] = 0.0f;
				return;
			}

			const float error = b[Setpoint] - b[Measurement];
			const float rate = std::copysign(std::min(MaxRate, approach * std::sqrt(2.0f * Accel * std::fabs(error))), error);
			const float excess = rate - b[Rate];
			b[Command] = std::fabs(excess) < Band ? 0.0f : std::copysign(1.0f, excess);
		}

	private:
		//How much of the rate that would just stop in time it asks for.
		static constexpr float approach = 0.7f;

		T_Blackboard* blackboard;
	};
}
