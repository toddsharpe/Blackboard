#pragma once

#include "core/time.h"
#include <ctime>

//The monotonic clock, in nanoseconds.
inline nano_t get_time()
{
	timespec spec = {};
	clock_gettime(CLOCK_MONOTONIC, &spec);
	return static_cast<nano_t>(spec.tv_sec) * 1000000000 + spec.tv_nsec;
}

inline void sleep_until(const nano_t time)
{
	timespec wake = {};
	wake.tv_sec = static_cast<time_t>(time / 1000000000);
	wake.tv_nsec = static_cast<long>(time % 1000000000);
	clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &wake, nullptr);
}
