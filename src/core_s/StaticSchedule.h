#pragma once

#include "core/time.h"

/*
 * Static Schedule. When a frame is due, to send or to take: every Period, Phase into it, on a node whose cycle is
 * Cycle long.
 */
template <nano_t Cycle, nano_t Period, nano_t Phase>
struct static_schedule_t
{
	static_assert(Cycle > 0 && Period > 0 && Period % Cycle == 0, "StaticSchedule: a frame's period isn't a whole number of the node's cycles");
	static_assert(Phase >= 0 && Phase < Period && Phase % Cycle == 0, "StaticSchedule: a frame's phase isn't a cycle within its period");

	static constexpr bool due(const nano_t time)
	{
		return time % Period == Phase;
	}
};
