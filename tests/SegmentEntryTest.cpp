#ifdef NDEBUG
#undef NDEBUG
#endif

#include "Common/SegmentEntry.h"

#include <cassert>
#include <cmath>

namespace
{

const float MISS = -1.0f;

enum Shape
{
	BOX,
	CYLINDER,
	SPHERE
};

// A 40 x 20 x 10 box, or a radius of 10.
float getEntry(Shape shape, float x0, float y0, float z0, float x1, float y1, float z1)
{
	const float from[3] = { x0, y0, z0 };
	const float delta[3] = { x1 - x0, y1 - y0, z1 - z0 };
	float entry = 0.0f;
	bool hit = false;
	switch (shape)
	{
		case BOX:
			hit = findBoxEntry(from, delta, 20.0f, 10.0f, 10.0f, entry);
			break;
		case CYLINDER:
			hit = findCylinderEntry(from, delta, 10.0f, 10.0f, entry);
			break;
		case SPHERE:
			hit = findSphereEntry(from, delta, 10.0f, entry);
			break;
	}
	return hit ? entry : MISS;
}

// The same box turned to face the angle, with a shot across the world.
float getTurnedBoxEntry(float angle, float x0, float y0, float z0, float x1, float y1, float z1)
{
	float from[3] = { 0.0f, 0.0f, z0 };
	float delta[3] = { 0.0f, 0.0f, z1 - z0 };
	rotateToShape(x0, y0, std::cos(angle), std::sin(angle), from);
	rotateToShape(x1 - x0, y1 - y0, std::cos(angle), std::sin(angle), delta);
	float entry = 0.0f;
	return findBoxEntry(from, delta, 20.0f, 10.0f, 10.0f, entry) ? entry : MISS;
}

bool isNear(float a, float b)
{
	return std::fabs(a - b) < 0.0001f;
}

} // namespace

int main()
{
	const Shape shapes[] = { BOX, CYLINDER, SPHERE };
	const float nearFace[] = { 0.3f, 0.4f, 0.4f };
	for (int i = 0; i < 3; ++i)
	{
		const Shape shape = shapes[i];

		// Straight through along x, in both directions.
		assert(isNear(getEntry(shape, -50, 0, 0, 50, 0, 0), nearFace[i]));
		assert(isNear(getEntry(shape, 50, 0, 0, -50, 0, 0), nearFace[i]));

		// Ends inside, as a shot at the shape's centre does.
		assert(isNear(getEntry(shape, -50, 0, 0, 0, 0, 0), nearFace[i] * 2.0f));

		// Starts inside, stops short, points away, passes beside and passes above.
		assert(getEntry(shape, 0, 0, 5, 50, 0, 5) == MISS);
		assert(getEntry(shape, -50, 0, 5, -30, 0, 5) == MISS);
		assert(getEntry(shape, -30, 0, 5, -50, 0, 5) == MISS);
		assert(getEntry(shape, -50, 15, 5, 50, 15, 5) == MISS);
		assert(getEntry(shape, -50, 0, 15, 50, 0, 15) == MISS);

		// Straight down onto the top, and a segment without length.
		assert(isNear(getEntry(shape, 0, 0, 20, 0, 0, 0), 0.5f));
		assert(getEntry(shape, 50, 0, 5, 50, 0, 5) == MISS);
	}

	// A shot that clears the near edge and comes down on the roof.
	assert(isNear(getEntry(BOX, -40, 0, 20, 0, 0, 5), 2.0f / 3.0f));

	// Inside the box's corner, outside the round shapes.
	assert(isNear(getEntry(BOX, 9, 50, 5, 9, -50, 5), 0.4f));
	assert(getEntry(CYLINDER, 9, 50, 5, 50, 9, 5) == MISS);
	assert(getEntry(SPHERE, -50, 9, 9, 50, 9, 9) == MISS);

	// A box turned 30 degrees to the left holds this point near its front, and one turned to the right does not.
	const float left = 0.5235988f;
	const float x = 18.0f * std::cos(left);
	const float y = 18.0f * std::sin(left);
	assert(isNear(getTurnedBoxEntry(left, x, y, 20, x, y, 0), 0.5f));
	assert(getTurnedBoxEntry(-left, x, y, 20, x, y, 0) == MISS);

	// Along the turned box's own axis the near face is 20 units from the middle.
	const float farX = 50.0f * std::cos(left);
	const float farY = 50.0f * std::sin(left);
	assert(isNear(getTurnedBoxEntry(left, farX, farY, 5, -farX, -farY, 5), 0.3f));
	return 0;
}
