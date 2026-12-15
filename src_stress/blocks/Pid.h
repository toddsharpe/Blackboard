#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"
#include <algorithm>

namespace Block
{
	/*
	 * Pid. A PID loop, limited either way, zero while inactive.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class Pid
	{
		//Its tokens: one for each param and port Pid_block.yaml lists.
		#include "blocks/Pid_tokens.h"

	public:
		constexpr Pid() :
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
				b[Integral] = 0.0f;
				b[Command] = 0.0f;
				return;
			}

			//Toward the setpoint, against the rate, and with the integral when the instance has a gain for it.
			const float error = b[Setpoint] - b[Measurement];
			float command = Kp * error - Kd * b[Rate];
			if constexpr (Ki != 0.0f)
			{
				const float integral = b[Integral] + error * (static_cast<float>(Period) / 1000000000);
				b[Integral] = integral;
				command += Ki * integral;
			}

			b[Command] = std::clamp(command, -Limit, Limit);
		}

	private:
		T_Blackboard* blackboard;
	};
}
