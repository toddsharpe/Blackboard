#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"
#include "enums.h"
#include <algorithm>
#include <cmath>

namespace Block
{
	/*
	 * Vehicle. The simulated rocket and its sensors.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class Vehicle
	{
		//Its tokens: one for each param and port Vehicle_block.yaml lists.
		#include "nodes/fc/blocks/Vehicle_tokens.h"

	public:
		constexpr Vehicle() :
			blackboard()
		{

		}

		bool init(T_Blackboard& blackboard)
		{
			this->blackboard = &blackboard;

			//On the pad: sea-level pressure, and one g straight up through the airframe.
			blackboard[baro_pressure] = pressure(0.0f);
			blackboard[imu_accel[2]] = G;
			return true;
		}

		void dispatch(const nano_t time)
		{
			T_Blackboard& b = *blackboard;
			const float dt = static_cast<float>(Period) / 1000000000;
			bool lit = b[Lit];
			float burn = b[Burn];
			float altitude = b[Altitude];
			float velocity = b[Velocity];
			float angle[2] = { b[Angle[0]], b[Angle[1]] };
			float rate[2] = { b[Rate[0]], b[Rate[1]] };

			//Light the motor when the igniter fires.
			if (!lit && b[pyro1_igniter_fired])
			{
				lit = true;
				burn = burn_time;
				rate[1] = tipoff;
			}

			//Thrust while the motor burns, then gravity, then the chute once the flight says so.
			const float before = velocity;
			const bool thrusting = burn > 0.0f;
			const bool flying = altitude > 0.0f || thrusting;
			const fc::flight_State state = static_cast<fc::flight_State>(b[flight_current_state]);
			const bool chute = state == fc::flight_State::Descent || state == fc::flight_State::Landed;
			if (thrusting)
			{
				velocity += thrust * dt;
				burn = std::max(burn - dt, 0.0f);
			}
			else if (flying && chute)
			{
				velocity += (descent - velocity) * (dt / opening);
			}
			else if (flying)
			{
				velocity -= G * dt;
			}

			altitude += velocity * dt;
			if (altitude <= 0.0f && lit)
			{
				altitude = 0.0f;
				velocity = 0.0f;
			}

			//Attitude: the gimbals and a misaligned motor turn it under thrust, the air damps it after.
			const float gimbal[2] = { b[motor1_axis_position], b[motor2_axis_position] };
			for (int axis = 0; axis < 2; axis++)
			{
				if (thrusting)
					rate[axis] += (gimbal_gain * gimbal[axis] + (axis == 0 ? misalignment : 0.0f)) * dt;
				else if (flying)
					rate[axis] *= 1.0f - damping * dt;
				angle[axis] += rate[axis] * dt;
			}

			b[Lit] = lit;
			b[Burn] = burn;
			b[Altitude] = altitude;
			b[Velocity] = velocity;
			b[Angle[0]] = angle[0];
			b[Angle[1]] = angle[1];
			b[Rate[0]] = rate[0];
			b[Rate[1]] = rate[1];

			//The sensors.
			const float accel = flying ? (velocity - before) / dt : 0.0f;
			b[baro_altitude] = altitude;
			b[baro_pressure] = pressure(altitude);
			b[imu_accel[2]] = accel + G;
			b[imu_gyro[0]] = rate[0];
			b[imu_gyro[1]] = rate[1];
		}

	private:
		static constexpr float G = 9.81f;
		static constexpr float thrust = 30.0f;
		static constexpr float burn_time = 2.5f;
		static constexpr float descent = -12.0f;
		static constexpr float opening = 0.5f;
		static constexpr float gimbal_gain = 6.0f;
		static constexpr float misalignment = 0.8f;
		static constexpr float tipoff = 4.0f;
		static constexpr float damping = 0.3f;

		static float pressure(const float altitude)
		{
			return 101325.0f * std::pow(1.0f - 2.25577e-5f * altitude, 5.25588f);
		}

		T_Blackboard* blackboard;
	};
}
