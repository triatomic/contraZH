#ifdef NDEBUG
#undef NDEBUG
#endif

#include "W3DDevice/GameClient/TreadArm.h"

#include <cassert>
#include <cmath>

namespace
{

// How far the pod rises in world space once its arm turns by the angle.
float getRise(float reachForward, float reachUp, float forwardRise, float upRise, float angle)
{
	const float forward = reachForward * std::cos(angle) + reachUp * std::sin(angle);
	const float up = -reachForward * std::sin(angle) + reachUp * std::cos(angle);
	return (forward - reachForward) * forwardRise + (up - reachUp) * upRise;
}

const float REACH_UP = -6.47f;
const float LOWEST = -2.5f;
const float HIGHEST = 2.5f;

// Returns whether the pod rose by the whole lift. If not, the arm must be at one of its limits.
bool reachesLift(float reachForward, float pitch, float roll, float lift)
{
	const float forwardRise = std::sin(pitch);
	const float upRise = std::cos(pitch) * std::cos(roll);
	const float angle = getTiltedTreadArmAngle(reachForward, REACH_UP, forwardRise, upRise, lift, LOWEST, HIGHEST);
	const float hullLift = getRise(reachForward, REACH_UP, 0.0f, 1.0f, angle);
	assert(hullLift > LOWEST - 0.001f && hullLift < HIGHEST + 0.001f);
	const bool reached = std::fabs(getRise(reachForward, REACH_UP, forwardRise, upRise, angle) - lift) < 0.001f;
	assert(reached || std::fabs(hullLift - LOWEST) < 0.001f || std::fabs(hullLift - HIGHEST) < 0.001f);
	return reached;
}

} // namespace

int main()
{
	const float reaches[] = { 12.55f, -12.44f };
	const float tilts[] = { -0.5f, -0.2f, 0.0f, 0.2f, 0.5f };
	const float lifts[] = { LOWEST, -1.0f, 0.0f, 1.0f, HIGHEST };
	for (float reach : reaches)
	{
		for (float lift : lifts)
		{
			assert(reachesLift(reach, 0.0f, 0.0f, lift));
			for (float pitch : tilts)
			{
				for (float roll : tilts)
				{
					const bool reached = reachesLift(reach, pitch, roll, lift);
					assert(reached || std::fabs(lift) > 1.5f);
				}
			}
		}
	}

	// A front arm turns the other way from a rear arm.
	assert(getTreadArmAngle(12.0f, -6.0f, 2.0f) < 0.0f);
	assert(getTreadArmAngle(-12.0f, -6.0f, 2.0f) > 0.0f);

	// A lift beyond the arm's reach stops it upright.
	assert(std::fabs(getRise(3.0f, -4.0f, 0.0f, 1.0f, getTreadArmAngle(3.0f, -4.0f, 100.0f)) - 9.0f) < 0.001f);

	// A pod on the hinge cannot be lifted.
	assert(getTreadArmAngle(0.0f, 0.0f, 2.0f) == 0.0f);
	return 0;
}
