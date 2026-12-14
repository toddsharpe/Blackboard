#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"
#include "src_falcon/blocks/gnc/Attitude.h"
#include <algorithm>
#include <cmath>

namespace Block
{
	/*
	 * BoostGuide. The booster's guidance: the pitch to hold and the throttle, for whichever part of the flight its
	 * flight computer says it is in, and when each part is over.
	 *
	 *   ascent   pitches over on a schedule, until the propellant or the speed says to cut the engines
	 *   flip     turns against its velocity on thrusters, until it has fallen to where the entry burn starts
	 *   entry    burns against its velocity until it is slow enough
	 *   aero     falls on its fins, until the last moment a landing burn can still stop it
	 *   landing  burns to touch down slowly, upright once it is slow
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class BoostGuide
	{
		//Its tokens: one for each param and port BoostGuide_block.yaml lists.
		#include "nodes/boost_gnc/blocks/BoostGuide_tokens.h"

	public:
		constexpr BoostGuide() :
			blackboard()
		{

		}

		bool init(T_Blackboard& blackboard)
		{
			this->blackboard = &blackboard;
			blackboard[guide_throttle] = 1.0f;
			return true;
		}

		void dispatch(const nano_t time)
		{
			T_Blackboard& b = *blackboard;
			const float dt = static_cast<float>(Period) / 1000000000;
			const float z = b[nav_z];
			const float vx = b[nav_vx];
			const float vz = b[nav_vz];
			const float heading = b[nav_pitch];
			const float prop = b[tank_prop];
			const float speed = std::hypot(vx, vz);
			const float retrograde = Attitude::retrograde(vx, vz, heading);

			float pitch = heading;
			float throttle = 1.0f;
			bool burn = false;
			bool steer = false;
			bool rcs = false;

			if (b[Ascent])
			{
				const float elapsed = b[Elapsed] + dt;
				b[Elapsed] = elapsed;
				pitch = PitchFinal * std::clamp((elapsed - PitchStart) / (PitchEnd - PitchStart), 0.0f, 1.0f);
				burn = true;
				if (prop <= MecoReserve || speed >= MecoSpeed)
					b[guide_meco] = true;
			}
			else if (b[Flip])
			{
				pitch = retrograde;
				rcs = true;
				if (vz < 0.0f && z < EntryAltitude)
					b[guide_entry] = true;
			}
			else if (b[Entry])
			{
				pitch = retrograde;
				burn = true;
				steer = true;
				if (speed < EntryEndSpeed)
					b[guide_entry_done] = true;
			}
			else if (b[Aero])
			{
				//The burn starts when what it can brake over the height left is just enough, with the air's help.
				pitch = retrograde;
				steer = true;
				rcs = true;
				const float height = std::max(z + vz * LandDelay, 0.0f);
				const float braking = LandPlan + LandDrag * b[nav_accel];
				if (z < LandCeiling && speed * speed - LandTouchdown * LandTouchdown >= 2.0f * braking * height)
					b[guide_landing] = true;
			}
			else if (b[Landing])
			{
				//The throttle holds the descent rate that brakes steadily to the touchdown speed at the ground.
				burn = true;
				steer = true;
				const float mass = DryMass + prop;
				const float descent = -std::sqrt(LandTouchdown * LandTouchdown + 2.0f * LandPlan * std::max(z, 0.0f));
				throttle = std::clamp(mass * (G + LandPlan + LandKv * (descent - vz)) / Thrust, MinThrottle, 1.0f);
				pitch = speed > LandUpright
					? retrograde
					: Attitude::nearest(std::clamp(-LandTilt * vx, -tilt_limit, tilt_limit), heading);
			}

			b[guide_pitch] = pitch;
			b[guide_throttle] = throttle;
			b[guide_burn] = burn;
			b[guide_steer] = steer;
			b[guide_rcs] = rcs;
		}

	private:
		//The most it leans to cancel its drift once it is slow, in degrees.
		static constexpr float tilt_limit = 10.0f;

		T_Blackboard* blackboard;
	};
}
