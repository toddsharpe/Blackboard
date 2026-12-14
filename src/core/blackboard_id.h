#pragma once

#include "core/Crc.h"
#include <cstdint>

using BlackboardID = uint32_t;

constexpr BlackboardID blackboard_id(const char* name)
{
	return Crc::calc32(name);
}
