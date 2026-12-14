#include "src/test/unit_test.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>

extern bool blackboard_tests();
extern bool static_blackboard_tests();

bool run_tests()
{
	UT_ASSERT(blackboard_tests());
	UT_ASSERT(static_blackboard_tests());

	return true;
}

int main(int argc, char** argv)
{
	printf("Blackboard - Test\n");
	if (!run_tests())
	{
		printf("Tests failed.\n");
		return 1;
	}
	
	printf("All tests passed.\n");
	return 0;
}
