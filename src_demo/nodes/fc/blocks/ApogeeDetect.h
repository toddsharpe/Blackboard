#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"

namespace Block
{
	/*
	 * ApogeeDetect. Apogee: the climb turns negative.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class ApogeeDetect
	{
		//Its tokens: one for each param and port ApogeeDetect_block.yaml lists.
		#include "nodes/fc/blocks/ApogeeDetect_tokens.h"

	public:
		constexpr ApogeeDetect() :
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
			b[detect_apogee] = b[nav_velocity] < 0.0f;
		}

	private:
		static constexpr float G = 9.81f;

		T_Blackboard* blackboard;
	};
}
