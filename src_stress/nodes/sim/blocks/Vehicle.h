#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"
#include "src_stress/boards/Sim.h"
#include <algorithm>
#include <cmath>

namespace Block
{
	/*
	 * Vehicle. The simulated rocket, in a plane: one stack until the stages part, then booster cores that must each
	 * land on their legs and an upper stage that must reach orbit. Thrust, drag, gravity that weakens toward orbital
	 * speed, and the torques of the gimbals, the fins and the thrusters. The upper stage has an engine for each core
	 * and weighs that many times one core's share, so the stack flies the same path however many cores it has.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class Vehicle
	{
		//Its tokens: one for each param and port Vehicle_block.yaml lists.
		#include "nodes/sim/blocks/Vehicle_tokens.h"

		static constexpr int cores = SimBoard::cores;
		static constexpr int merlins = SimBoard::merlins_per_core;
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
			for (int core = 0; core < cores; core++)
				blackboard[core_prop[core]] = BoostPropellant;
			blackboard[s2_prop] = cores * UpperPropellant;
			return true;
		}

		void dispatch(const nano_t time)
		{
			T_Blackboard& b = *blackboard;
			const world_t world = { static_cast<double>(Period) / 1000000000, G, OrbitSpeed };

			//Each core's nine engines as one, every core's as one, and the upper stage's as one.
			engines_t boost[cores];
			double thrust = 0.0;
			double vectored = 0.0;
			for (int core = 0; core < cores; core++)
			{
				boost[core] = together(core * merlins, merlins);
				thrust += boost[core].thrust;
				vectored += boost[core].thrust * boost[core].gimbal;
			}
			const double gimbal = thrust > 0.0 ? vectored / thrust : 0.0;
			const engines_t vacuum = together(SimBoard::merlins, cores);

			//What burned, and what was commanded: once done, each stays done.
			for (int core = 0; core < cores; core++)
			{
				b[core_prop[core]] = std::max(b[core_prop[core]] - boost[core].flow * world.dt, 0.0);
				if (b[act_destruct[core]])
					b[core_destroyed[core]] = true;
			}
			b[s2_prop] = std::max(b[s2_prop] - vacuum.flow * world.dt, 0.0);
			if (b[act_destruct[cores]])
				b[s2_destroyed] = true;
			if (b[act_release])
				b[flag_released] = true;
			if (b[act_fairing])
				b[flag_fairing] = true;

			//Where the upper stage was left last cycle.
			stage_t s2 = { b[s2_x], b[s2_z], b[s2_vx], b[s2_vz], b[s2_pitch], b[s2_rate], b[s2_accel], b[s2_q] };

			const double upper = cores * (UpperDry + (b[flag_fairing] ? 0.0 : FairingMass)) + b[s2_prop];
			if (!b[flag_separated])
			{
				//One stack, held down until the clamps are released and it has the thrust to lift.
				double mass = upper;
				bool part = true;
				for (int core = 0; core < cores; core++)
				{
					mass += BoostDry + b[core_prop[core]];
					part = part && b[act_separate[core]];
				}
				stage_t s1 = load(0);
				const bool held = !b[flag_liftoff] && (!b[flag_released] || thrust <= mass * G);
				fly(s1, wide(stack), { mass, thrust, gimbal, 0.0, 0.0 }, world, held);
				s2 = s1;
				for (int core = 0; core < cores; core++)
					store(core, s1);
				if (!held)
					b[flag_liftoff] = true;

				//The stages part with a push along the stack, once every core lets go.
				if (part && b[flag_liftoff])
				{
					b[flag_separated] = true;
					s2.vx += push * std::sin(s2.pitch / degrees);
					s2.vz += push * std::cos(s2.pitch / degrees);
				}
			}
			else
			{
				for (int core = 0; core < cores; core++)
				{
					if (b[core_landed[core]] || b[core_crashed[core]])
						continue;

					double fin = 0.0;
					for (int i = core * fins; i < (core + 1) * fins; i++)
						fin += b[fin_angle[i]] / fins;

					stage_t s1 = load(core);
					fly(s1, booster, { BoostDry + b[core_prop[core]], boost[core].thrust, boost[core].gimbal, fin, b[act_rcs[core]] }, world, false);
					b[core_maxq[core]] = std::max(b[core_maxq[core]], s1.q);

					//The ground: landed if it came down on its legs slowly, straight and upright, crashed otherwise.
					if (s1.z <= 0.0)
					{
						b[touchdown_speed[core]] = static_cast<float>(-s1.vz);
						b[touchdown_drift[core]] = static_cast<float>(s1.vx);
						b[touchdown_tilt[core]] = static_cast<float>(std::remainder(s1.pitch, 360.0));
						b[core_landed[core]] = b[legs_down[core]] && !b[core_destroyed[core]] && b[touchdown_speed[core]] <= leg_speed
							&& std::fabs(b[touchdown_drift[core]]) <= leg_drift && std::fabs(b[touchdown_tilt[core]]) <= leg_tilt;
						b[core_crashed[core]] = !b[core_landed[core]];
						s1.z = 0.0;
						s1.vx = 0.0;
						s1.vz = 0.0;
						s1.rate = 0.0;
					}
					store(core, s1);
				}

				if (s2.z > 0.0)
					fly(s2, wide(upper_stage), { upper, vacuum.thrust, vacuum.gimbal, 0.0, b[act_rcs[cores]] }, world, false);
			}

			//Landed once every core has, and crashed once any has.
			bool landed = true;
			bool crashed = false;
			for (int core = 0; core < cores; core++)
			{
				landed = landed && b[core_landed[core]];
				crashed = crashed || b[core_crashed[core]];
			}
			b[flag_landed] = landed;
			b[flag_crashed] = crashed;
			b[flag_orbit] = b[flag_separated] && s2.vx >= OrbitSpeed - orbit_margin && vacuum.thrust < cutoff * cores;
			if (b[flag_liftoff])
				b[met] += static_cast<float>(world.dt);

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

		//Some engines as one: their thrust, where it points, and what they burn.
		struct engines_t
		{
			double thrust;
			double gimbal;
			double flow;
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

		//In orbit within this much of orbital speed, once each engine's thrust is under the cutoff.
		static constexpr double orbit_margin = 5.0;
		static constexpr double cutoff = 1000.0;

		static constexpr body_t stack = { 6.0, 8.0, 3.0, 0.0, 0.0 };
		static constexpr body_t booster = { 5.0, 7.0, 36.0, 32.0, 48750.0 };
		static constexpr body_t upper_stage = { 2.5, 3.0, 1.0, 0.0, 0.0 };

		//A body as wide as every core's share of it side by side.
		static constexpr body_t wide(const body_t& body)
		{
			return { body.gyration, body.lever, body.area * cores, body.fins, body.thrusters };
		}

		engines_t together(const int first, const int count)
		{
			T_Blackboard& b = *blackboard;
			double thrust = 0.0;
			double vectored = 0.0;
			double flow = 0.0;
			for (int i = first; i < first + count; i++)
			{
				const float one = b[engine_thrust[i]];
				thrust += one;
				vectored += one * b[engine_gimbal[i]];
				flow += b[engine_flow[i]];
			}
			return { thrust, thrust > 0.0 ? vectored / thrust : 0.0, flow };
		}

		//Where a core was left last cycle.
		stage_t load(const int core)
		{
			T_Blackboard& b = *blackboard;
			return { b[core_x[core]], b[core_z[core]], b[core_vx[core]], b[core_vz[core]], b[core_pitch[core]], b[core_rate[core]], b[core_accel[core]], b[core_q[core]] };
		}

		void store(const int core, const stage_t& stage)
		{
			T_Blackboard& b = *blackboard;
			b[core_x[core]] = stage.x;
			b[core_z[core]] = stage.z;
			b[core_vx[core]] = stage.vx;
			b[core_vz[core]] = stage.vz;
			b[core_pitch[core]] = stage.pitch;
			b[core_rate[core]] = stage.rate;
			b[core_accel[core]] = stage.accel;
			b[core_q[core]] = stage.q;
		}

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
