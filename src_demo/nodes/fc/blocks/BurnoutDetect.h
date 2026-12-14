#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"

namespace Block
{
	/*
	 * BurnoutDetect. Burnout: under half a g.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class BurnoutDetect
	{
		//Its tokens: one for each param and port BurnoutDetect_block.yaml lists.
		#include "nodes/fc/blocks/BurnoutDetect_tokens.h"

	public:
		constexpr BurnoutDetect() :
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
			b[detect_burnout] = b[imu_accel[2]] < 0.5f * G;
		}

	private:
		static constexpr float G = 9.81f;

		T_Blackboard* blackboard;
	};
}
