#ifdef NDEBUG
#undef NDEBUG
#endif

#include "GameLogic/Module/CountdownStep.h"

#include <cassert>

namespace
{

int countSteps(unsigned int frames, float speed)
{
	float fraction = 0.0f;
	int steps = 0;
	while (frames > 0)
	{
		advanceCountdown(frames, fraction, speed);
		assert(fraction >= 0.0f && fraction < 1.0f);
		++steps;
		assert(steps <= 600);
	}
	return steps;
}

} // namespace

int main()
{
	assert(countSteps(600, 1.0f) == 600);
	assert(countSteps(600, 1.25f) == 480);
	assert(countSteps(600, 1.5f) == 400);
	assert(countSteps(600, 2.0f) == 300);
	assert(countSteps(1, 1.5f) == 1);
	assert(countSteps(600, 1.0e20f) == 1);
	return 0;
}
