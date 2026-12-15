#pragma once

#include <cmath>

/*
 * Attitude. Pitch angles, in degrees from straight up.
 */
namespace Attitude
{
	inline constexpr float degrees = 57.29577951f;

	//An angle as the same one between -180 and 180.
	inline float wrap(const float angle)
	{
		return angle - 360.0f * std::floor((angle + 180.0f) / 360.0f);
	}

	//A target as the same direction by the shortest turn from where the stage points.
	inline float nearest(const float target, const float pitch)
	{
		return pitch + wrap(target - pitch);
	}

	//The pitch that points against the stage's velocity.
	inline float retrograde(const float vx, const float vz, const float pitch)
	{
		return nearest(std::atan2(-vx, -vz) * degrees, pitch);
	}
}
