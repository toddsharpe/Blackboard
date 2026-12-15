#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"
#include "src_falcon/boards/Sim.h"
#include <algorithm>

namespace Block
{
	/*
	 * Actuators. The simulated gimbals, grid fins and legs: each gimbal and fin slews toward what it is commanded,
	 * and the fins and the legs take a while to deploy.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class Actuators
	{
		//Its tokens: one for each param and port Actuators_block.yaml lists.
		#include "nodes/sim/blocks/Actuators_tokens.h"

		static constexpr int engines = SimBoard::engines;
		static constexpr int boards = SimBoard::fins;
		static constexpr int fins_per_board = 2;

	public:
		constexpr Actuators() :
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
			const float dt = static_cast<float>(Period) / 1000000000;

			for (int i = 0; i < engines; i++)
			{
				const float gimbal = b[engine_gimbal[i]];
				b[engine_gimbal[i]] = gimbal + std::clamp(b[act_engine_gimbal[i]] - gimbal, -gimbal_slew * dt, gimbal_slew * dt);
			}

			//A board's fins hold at zero until they have been deploying long enough.
			for (int board = 0; board < boards; board++)
			{
				float timer = b[FinTimer[board]];
				if (b[act_fin_deploy[board]])
					timer += dt;
				const bool deployed = timer >= fin_deploy;
				b[FinTimer[board]] = timer;
				b[fin_deployed[board]] = deployed;

				for (int i = board * fins_per_board; i < (board + 1) * fins_per_board; i++)
				{
					const float target = deployed ? b[act_fin_angle[i]] : 0.0f;
					const float angle = b[fin_angle[i]];
					b[fin_angle[i]] = angle + std::clamp(target - angle, -fin_slew * dt, fin_slew * dt);
				}
			}

			for (int core = 0; core < SimBoard::cores; core++)
			{
				float legs = b[LegTimer[core]];
				if (b[act_legs[core]])
					legs += dt;
				b[LegTimer[core]] = legs;
				b[legs_down[core]] = legs >= leg_deploy;
			}
		}

	private:
		//How fast a gimbal and a fin turn, in degrees a second.
		static constexpr float gimbal_slew = 30.0f;
		static constexpr float fin_slew = 60.0f;

		//How long the fins and the legs take to deploy, in seconds.
		static constexpr float fin_deploy = 1.0f;
		static constexpr float leg_deploy = 1.5f;

		T_Blackboard* blackboard;
	};
}
