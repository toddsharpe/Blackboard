#pragma once

#include <algorithm>

#include "core_s/StaticPort.h"
#include "core/time.h"

namespace Block
{
	/*
	 * Battery. A battery: the charge its load has left it, as a part of its capacity, and its voltage.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class Battery
	{
		//Its tokens: one for each param and port Battery_block.yaml lists.
		#include "blocks/boost_pwr/Battery_tokens.h"

	public:
		constexpr Battery() :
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
			//What a load draws in one period, in amp seconds.
			const float used = std::min(b[Used] + b[Load] * (static_cast<float>(Period) / 1000000000), static_cast<float>(Capacity));
			const float charge = 1.0f - used / Capacity;
			b[Used] = used;
			b[Charge] = charge;
			b[Voltage] = 24.0f + 4.8f * charge - 0.02f * b[Load];
		}

	private:
		T_Blackboard* blackboard;
	};
}
