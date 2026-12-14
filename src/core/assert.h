#pragma once

#include <cstdio>
#include <cstdlib>

#if defined(DEBUG) || defined(_DEBUG)
#define DebugAssert(cond) \
	if (!(cond)) \
	{ \
		printf("Debug assert failed: %s\n", #cond); \
		exit(1); \
	}
#else
#define DebugAssert(cond)
#endif