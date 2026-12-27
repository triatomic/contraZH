#ifdef NDEBUG
#undef NDEBUG
#endif

#include "GameLogic/Module/ProductionProgress.h"

#include <cassert>

namespace
{

// Mirrors the per-frame step in ProductionUpdate::update.
float advance(float percent, int totalFrames)
{
	const int frames = getFramesForProgress(percent, totalFrames) + 1;
	return (float)frames / (float)totalFrames * 100.0f;
}

int countFrames(float percent, int totalFrames)
{
	int frames = 0;
	while (percent < 100.0f)
	{
		percent = advance(percent, totalFrames);
		++frames;
		assert(frames <= totalFrames);
	}
	return frames;
}

} // namespace

int main()
{
	// A constant build time takes exactly that many frames.
	for (int total = 1; total <= 5000; ++total)
	{
		assert(countFrames(0.0f, total) == total);
	}

	// Progress carries over when the build time halves or doubles.
	assert(getFramesForProgress(45.0f, 300) == 135);
	assert(countFrames(45.0f, 300) == 165);
	assert(getFramesForProgress(45.0f, 1200) == 540);

	// A finished unit that waits for its exit stays finished when power drops.
	assert(advance(100.0f, 600) >= 100.0f);
	assert(advance(100.5f, 600) >= 100.0f);

	// A build time of zero completes, also after the build time becomes positive.
	const float instant = advance(0.0f, 0);
	assert(instant >= 100.0f);
	assert(advance(instant, 0) >= 100.0f);
	assert(advance(instant, 300) >= 100.0f);
	return 0;
}
