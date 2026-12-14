#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"
#include <algorithm>

namespace Block
{
	/*
	 * Nav. Navigation from the barometer and gyros.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class Nav
	{
		//Its tokens: one for each param and port Nav_block.yaml lists.
		#include "nodes/fc_gnc/blocks/Nav_tokens.h"

	public:
		constexpr Nav() :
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
			const float altitude = b[baro_altitude];
			b[nav_velocity] = (altitude - b[nav_altitude]) / dt;
			b[nav_altitude] = altitude;
			b[nav_rate_pitch] = b[imu_gyro[0]];
			b[nav_rate_yaw] = b[imu_gyro[1]];
			b[nav_angle_pitch] += b[nav_rate_pitch] * dt;
			b[nav_angle_yaw] += b[nav_rate_yaw] * dt;
			b[stats_apogee] = std::max(b[stats_apogee], altitude);
		}

	private:
		T_Blackboard* blackboard;
	};
}
