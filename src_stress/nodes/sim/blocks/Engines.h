#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"
#include "src_stress/boards/Sim.h"
#include <algorithm>

namespace Block
{
	/*
	 * Engines. The simulated engines, nine on each core and the upper stage's after them: each lights after its igniter
	 * has run a moment with its valve open and propellant to feed it, follows its throttle with a lag, and burns
	 * propellant for its thrust.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class Engines
	{
		//Its tokens: one for each param and port Engines_block.yaml lists.
		#include "nodes/sim/blocks/Engines_tokens.h"

		static constexpr int engines = SimBoard::engines;

	public:
		constexpr Engines() :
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
			const bool s2_fed = b[s2_prop] > 0.0 && !b[s2_destroyed];

			for (int i = 0; i < engines; i++)
			{
				//A core's engines burn from its tank, and the upper stage's from the upper stage's.
				const bool vacuum = i >= SimBoard::merlins;
				const int core = vacuum ? 0 : i / SimBoard::merlins_per_core;
				const bool fed = vacuum ? s2_fed : b[core_prop[core]] > 0.0 && !b[core_destroyed[core]];
				const float full = vacuum ? VacuumThrust : MerlinThrust;
				const float exhaust = vacuum ? VacuumExhaust : MerlinExhaust;

				//Lit once the igniter has run long enough, and out the moment the valve shuts or the tank is dry.
				bool lit = b[engine_lit[i]];
				float timer = b[Timer[i]];
				if (b[act_engine_valve[i]] && fed)
				{
					if (!lit)
					{
						timer = b[act_engine_igniter[i]] ? timer + dt : 0.0f;
						lit = timer >= ignition;
					}
				}
				else
				{
					lit = false;
					timer = 0.0f;
				}

				const float target = lit ? full * std::clamp(b[act_engine_throttle[i]], MinThrottle, 1.0f) : 0.0f;
				float thrust = b[engine_thrust[i]];
				thrust += (target - thrust) * dt / lag;

				b[engine_lit[i]] = lit;
				b[Timer[i]] = timer;
				b[engine_thrust[i]] = thrust;
				b[engine_flow[i]] = thrust / exhaust;
			}
		}

	private:
		//How long an igniter runs before its engine lights, in seconds.
		static constexpr float ignition = 0.3f;

		//How long thrust takes to follow the throttle, in seconds.
		static constexpr float lag = 0.12f;

		T_Blackboard* blackboard;
	};
}
