#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"

namespace Block
{
	/*
	 * LiftoffDetect. Liftoff: over one and a half g.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class LiftoffDetect
	{
		//Its tokens: one for each param and port LiftoffDetect_block.yaml lists.
		#include "nodes/fc/blocks/LiftoffDetect_tokens.h"

	public:
		constexpr LiftoffDetect() :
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
			b[detect_liftoff] = b[imu_accel[2]] > 1.5f * G;
		}

	private:
		static constexpr float G = 9.81f;

		T_Blackboard* blackboard;
	};
}
