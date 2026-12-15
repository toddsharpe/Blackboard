#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"
#include "src_stress/blocks/gnc/Attitude.h"
#include <algorithm>
#include <cmath>

namespace Block
{
	/*
	 * UpperGuide. The upper stage's guidance: while it burns, the pitch that holds the orbit's altitude with what
	 * thrust it must spend upward, the rest going to speed, until it has the orbit's speed or runs low.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class UpperGuide
	{
		//Its tokens: one for each param and port UpperGuide_block.yaml lists.
		#include "nodes/upper_gnc/blocks/UpperGuide_tokens.h"

	public:
		constexpr UpperGuide() :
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
			if (!b[Burn])
			{
				b[guide_pitch] = b[nav_pitch];
				b[guide_burn] = false;
				return;
			}

			//Gravity less what its speed already carries, and a climb toward the orbit's altitude, as a share of its thrust.
			const float dt = static_cast<float>(Period) / 1000000000;
			const float vx = b[nav_vx];
			const float climb = Kh * (OrbitAltitude - b[nav_z]) - Kv * b[nav_vz];
			const float gravity = G * (1.0f - (vx / OrbitSpeed) * (vx / OrbitSpeed));
			const float upward = std::clamp((gravity + climb) / std::max(b[nav_accel], least_accel), 0.0f, steepest);
			const float target = std::acos(upward) * Attitude::degrees;

			const float pitch = b[guide_pitch];
			b[guide_pitch] = pitch + std::clamp(target - pitch, -PitchRate * dt, PitchRate * dt);
			b[guide_burn] = true;
			if (vx >= OrbitSpeed || b[tank_prop] <= SecoPropellant)
				b[guide_seco] = true;
		}

	private:
		//The most of its thrust it points upward.
		static constexpr float steepest = 0.94f;

		//The least acceleration it plans with, so a faint reading doesn't stand it on end.
		static constexpr float least_accel = 1.0f;

		T_Blackboard* blackboard;
	};
}
