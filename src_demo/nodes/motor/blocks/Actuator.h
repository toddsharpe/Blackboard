#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"
#include <algorithm>
#include <cmath>

namespace Block
{
	/*
	 * Actuator. A gimbal actuator that homes, centres or tracks a command.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class Actuator
	{
		//Its tokens: one for each param and port Actuator_block.yaml lists.
		#include "nodes/motor/blocks/Actuator_tokens.h"

	public:
		constexpr Actuator() :
			blackboard()
		{

		}

		bool init(T_Blackboard& blackboard)
		{
			this->blackboard = &blackboard;
			blackboard[Position] = Start;
			return true;
		}

		void dispatch(const nano_t time)
		{
			T_Blackboard& b = *blackboard;
			const float dt = static_cast<float>(Period) / 1000000000;
			const bool home = b[Home];
			const bool track = b[Track];
			const bool moving = home || b[Center] || track;

			//Slew toward the target: the command while tracking, the centre otherwise.
			const float target = track ? std::clamp(b[Command], -travel, travel) : 0.0f;
			const float slew = home ? homing_slew : normal_slew;
			float position = b[Position];
			const float step = moving ? std::clamp(target - position, -slew * dt, slew * dt) : 0.0f;
			position += step;
			const float velocity = step / dt;

			//Homed once it reaches the centre while homing.
			bool homed = b[Homed];
			if (home && std::fabs(position) < home_within)
			{
				position = 0.0f;
				homed = true;
			}

			const float current = idle + per_rate * std::fabs(velocity);
			b[Position] = position;
			b[Velocity] = velocity;
			b[Current] = current;
			b[Homed] = homed;
			b[Healthy] = homed && current <= max_current;
		}

	private:
		static constexpr float normal_slew = 30.0f;
		static constexpr float homing_slew = 10.0f;
		static constexpr float travel = 5.0f;
		static constexpr float home_within = 0.01f;
		static constexpr float idle = 0.2f;
		static constexpr float per_rate = 0.05f;
		static constexpr float max_current = 2.0f;

		T_Blackboard* blackboard;
	};
}
