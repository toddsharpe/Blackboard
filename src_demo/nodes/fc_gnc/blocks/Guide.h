#pragma once

#include "core_s/StaticPort.h"
#include "core/time.h"

namespace Block
{
	/*
	 * Guide. Guidance's pitch and yaw targets.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class Guide
	{
		//Its tokens: one for each param and port Guide_block.yaml lists.
		#include "nodes/fc_gnc/blocks/Guide_tokens.h"

	public:
		constexpr Guide() :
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
			if (!b[Active])
				return;

			//Straight up at first, then pitch over.
			const float boost_time = b[BoostTime] + static_cast<float>(Period) / 1000000000;
			b[BoostTime] = boost_time;
			b[gnc_target_pitch] = boost_time < vertical ? 0.0f : pitch_over;
			b[gnc_target_yaw] = 0.0f;
		}

	private:
		static constexpr float vertical = 0.5f;
		static constexpr float pitch_over = 3.0f;

		T_Blackboard* blackboard;
	};
}
