#pragma once

#include "core_s/StaticPort.h"
#include "core/clock.h"

namespace Block
{
	/*
	 * Cycle. Starts a cycle: waits for the next period boundary, then writes the cycle's time.
	 */
	template <typename T_Blackboard, typename T_Params, typename T_Input, typename T_Output, typename T_State>
	class Cycle
	{
		//Its tokens: one for each param and port Cycle_block.yaml lists.
		#include "blocks/Cycle_tokens.h"

	public:
		constexpr Cycle() :
			blackboard()
		{

		}

		bool init(T_Blackboard& blackboard)
		{
			this->blackboard = &blackboard;
			blackboard[LastCycleTime] = get_time() / Period * Period;
			return true;
		}

		void dispatch(const nano_t time)
		{
			T_Blackboard& b = *blackboard;
			const nano_t last = b[LastCycleTime];
			const nano_t end = get_time();
			const nano_t next = last + Period;

			//Wait until next cycle
			while (get_time() < next)
			{
				if constexpr (!Spin)
					sleep_until(next);
			}

			//Get wakeup time
			const nano_t wakeup = get_time();
			const nano_t cycle_time = wakeup / Period * Period;
			b[CycleTime] = cycle_time;

			//Calculate skipped cycles
			const uint32_t skipped = static_cast<uint32_t>((cycle_time - next) / Period);
			b[SkippedCycles] += skipped;
			b[Latency] = wakeup - cycle_time;
			b[CycleDuration] = end - last;
			b[LastCycleTime] = cycle_time;
		}

	private:
		T_Blackboard* blackboard;
	};
}
