#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"

namespace Block
{
	/*
	 * LandedDetect. Landing: the altitude reaches the ground.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class LandedDetect
	{
		//Its tokens: one for each param and port LandedDetect_block.yaml lists.
		#include "nodes/fc/blocks/LandedDetect_tokens.h"

	public:
		constexpr LandedDetect() :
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
			b[detect_landed] = b[nav_altitude] <= 0.0f;
		}

	private:
		static constexpr float G = 9.81f;

		T_Blackboard* blackboard;
	};
}
