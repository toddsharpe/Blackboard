#pragma once

#include <cstdio>

#define UT_ASSERT(cond) \
	if (!(cond)) \
	{ \
		printf("Test failed: %s\n", #cond); \
		return false; \
	}

#define UT_EQ(a, b) \
	if ((a) != (b)) \
	{ \
		printf("Test failed: %s != %s\n", #a, #b); \
		return false; \
	}

