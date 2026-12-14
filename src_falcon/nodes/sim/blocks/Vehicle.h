#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"
#include <algorithm>
#include <cmath>

namespace Block
{
	/*
	 * Vehicle. The simulated rocket, in a plane: one stack until the stages part, then a booster that must land on
	 * its legs and an upper stage that must reach orbit. Thrust, drag, gravity that weakens toward orbital speed,
	 * and the torques of the gimbals, the fins and the thrusters.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class Vehicle
	{
		//Its tokens: one for each param and port Vehicle_block.yaml lists.
		#include "nodes/sim/blocks/Vehicle_tokens.h"

		static constexpr int merlins = 9;
		static constexpr int vacuum = 9;
		static constexpr int fins = 4;

	public:
		constexpr Vehicle() :
			blackboard()
		{

		}

		bool init(T_Blackboard& blackboard)
		{
			//Full tanks.
			this->blackboard = &blackboard;
			blackboard[s1_prop] = BoostPropellant;
			blackboard[s2_prop] = UpperPropellant;
			return true;
		}

		void dispatch(const nano_t time)
		{
			T_Blackboard& b = *blackboard;
			const world_t world = { static_cast<double>(Period) / 1000000000, G, OrbitSpeed };

			//The booster's nine engines as one: their thrust, where it points, and what they burn.
			double boost = 0.0;
			double vectored = 0.0;
			double burned = 0.0;
			for (int i = 0; i < merlins; i++)
			{
				const float thrust = b[engine_thrust[i]];
				boost += thrust;
				vectored += thrust * b[engine_gimbal[i]];
				burned += b[engine_flow[i]];
			}
			const double gimbal = boost > 0.0 ? vectored / boost : 0.0;
			const float vacuum_thrust = b[engine_thrust[vacuum]];

			double fin = 0.0;
			for (int i = 0; i < fins; i++)
				fin += b[fin_angle[i]] / fins;

			//What burned, and what was commanded: once done, each stays done.
			b[s1_prop] = std::max(b[s1_prop] - burned * world.dt, 0.0);
			b[s2_prop] = std::max(b[s2_prop] - b[engine_flow[vacuum]] * world.dt, 0.0);
			if (b[act_destruct[0]])
				b[s1_destroyed] = true;
			if (b[act_destruct[1]])
				b[s2_destroyed] = true;
			if (b[act_release])
				b[flag_released] = true;
			if (b[act_fairing])
				b[flag_fairing] = true;

			//Where each stage was left last cycle.
			stage_t s1 = { b[s1_x], b[s1_z], b[s1_vx], b[s1_vz], b[s1_pitch], b[s1_rate], b[s1_accel], b[s1_q] };
			stage_t s2 = { b[s2_x], b[s2_z], b[s2_vx], b[s2_vz], b[s2_pitch], b[s2_rate], b[s2_accel], b[s2_q] };

			const double upper = UpperDry + (b[flag_fairing] ? 0.0 : FairingMass) + b[s2_prop];
			if (!b[flag_separated])
			{
				//One stack, held down until the clamps are released and it has the thrust to lift.
				const double mass = BoostDry + b[s1_prop] + upper;
				const bool held = !b[flag_liftoff] && (!b[flag_released] || boost <= mass * G);
				fly(s1, stack, { mass, boost, gimbal, 0.0, 0.0 }, world, held);
				s2 = s1;
				if (!held)
					b[flag_liftoff] = true;

				//The stages part with a push along the stack.
				if (b[act_separate] && b[flag_liftoff])
				{
					b[flag_separated] = true;
					s2.vx += push * std::sin(s2.pitch / degrees);
					s2.vz += push * std::cos(s2.pitch / degrees);
				}
			}
			else
			{
				if (!b[flag_landed] && !b[flag_crashed])
				{
					fly(s1, booster, { BoostDry + b[s1_prop], boost, gimbal, fin, b[act_rcs[0]] }, world, false);
					b[s1_maxq] = std::max(b[s1_maxq], s1.q);

					//The ground: landed if it came down on its legs slowly, straight and upright, crashed otherwise.
					if (s1.z <= 0.0)
					{
						b[touchdown_speed] = static_cast<float>(-s1.vz);
						b[touchdown_drift] = static_cast<float>(s1.vx);
						b[touchdown_tilt] = static_cast<float>(std::remainder(s1.pitch, 360.0));
						b[flag_landed] = b[legs_down] && !b[s1_destroyed] && b[touchdown_speed] <= leg_speed
							&& std::fabs(b[touchdown_drift]) <= leg_drift && std::fabs(b[touchdown_tilt]) <= leg_tilt;
						b[flag_crashed] = !b[flag_landed];
						s1.z = 0.0;
						s1.vx = 0.0;
						s1.vz = 0.0;
						s1.rate = 0.0;
					}
				}

				if (s2.z > 0.0)
					fly(s2, upper_stage, { upper, vacuum_thrust, b[engine_gimbal[vacuum]], 0.0, b[act_rcs[1]] }, world, false);
			}

			b[flag_orbit] = b[flag_separated] && s2.vx >= OrbitSpeed - orbit_margin && vacuum_thrust < cutoff;
			if (b[flag_liftoff])
				b[met] += static_cast<float>(world.dt);

			b[s1_x] = s1.x;
			b[s1_z] = s1.z;
			b[s1_vx] = s1.vx;
			b[s1_vz] = s1.vz;
			b[s1_pitch] = s1.pitch;
			b[s1_rate] = s1.rate;
			b[s1_accel] = s1.accel;
			b[s1_q] = s1.q;
			b[s2_x] = s2.x;
			b[s2_z] = s2.z;
			b[s2_vx] = s2.vx;
			b[s2_vz] = s2.vz;
			b[s2_pitch] = s2.pitch;
			b[s2_rate] = s2.rate;
			b[s2_accel] = s2.accel;
			b[s2_q] = s2.q;
		}

	private:
		//One body in flight: where it is, how it moves, and what it feels.
		struct stage_t
		{
			double x;
			double z;
			double vx;
			double vz;
			double pitch;
			double rate;
			float accel;
			float q;
		};

		//How a body turns and drags: its radius of gyration, its engines' lever arm, its area, and what its fins
		//and its thrusters can do.
		struct body_t
		{
			double gyration;
			double lever;
			double area;
			double fins;
			double thrusters;
		};

		//What acts on a body this cycle.
		struct forces_t
		{
			double mass;
			double thrust;
			double gimbal;
			double fin;
			double thrusters;
		};

		struct world_t
		{
			double dt;
			double g;
			double orbit;
		};

		static constexpr double degrees = 57.29577951308232;

		//The air: its density at the ground, and the height over which it thins.
		static constexpr double density = 1.225;
		static constexpr double scale_height = 500.0;

		//The speed the stages part with.
		static constexpr double push = 1.0;

		//What the legs survive: the speed down, the speed across, and the tilt.
		static constexpr double leg_speed = 6.0;
		static constexpr double leg_drift = 2.0;
		static constexpr double leg_tilt = 10.0;

		//In orbit within this much of orbital speed, once the engine's thrust is under the cutoff.
		static constexpr double orbit_margin = 5.0;
		static constexpr double cutoff = 1000.0;

		static constexpr body_t stack = { 6.0, 8.0, 3.0, 0.0, 0.0 };
		static constexpr body_t booster = { 5.0, 7.0, 36.0, 32.0, 48750.0 };
		static constexpr body_t upper_stage = { 2.5, 3.0, 1.0, 0.0, 0.0 };

		//One cycle of a body's flight. A body that is held feels its thrust and stays put.
		static void fly(stage_t& stage, const body_t& body, const forces_t& forces, const world_t& world, const bool held)
		{
			const double pitch = stage.pitch / degrees;
			const double speed = std::hypot(stage.vx, stage.vz);
			const double q = 0.5 * density * std::exp(-std::max(stage.z, 0.0) / scale_height) * speed * speed;
			const double drag = speed > 0.0 ? q * body.area / speed : 0.0;
			const double ax = (forces.thrust * std::sin(pitch) - drag * stage.vx) / forces.mass;
			const double az = (forces.thrust * std::cos(pitch) - drag * stage.vz) / forces.mass;
			stage.accel = static_cast<float>(std::hypot(ax, az));
			stage.q = static_cast<float>(q);
			if (held)
			{
				stage.vx = 0.0;
				stage.vz = 0.0;
				stage.rate = 0.0;
				return;
			}

			const double gravity = world.g * (1.0 - (stage.vx / world.orbit) * (stage.vx / world.orbit));
			const double torque = forces.thrust * body.lever * std::sin(forces.gimbal / degrees) + q * body.fins * forces.fin / degrees + body.thrusters * forces.thrusters;
			stage.vx += ax * world.dt;
			stage.vz += (az - gravity) * world.dt;
			stage.x += stage.vx * world.dt;
			stage.z += stage.vz * world.dt;
			stage.rate += torque / (forces.mass * body.gyration * body.gyration) * degrees * world.dt;
			stage.pitch += stage.rate * world.dt;
		}

		T_Blackboard* blackboard;
	};
}
