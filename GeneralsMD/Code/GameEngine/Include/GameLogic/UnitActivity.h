#pragma once
#include "Lib/BaseType.h"

class SpecialPowerTemplate;

struct UnitActivityInfo
{
	const SpecialPowerTemplate *power;
	UnsignedInt commandOptions;
	UnsignedInt remainingFrames;
	UnsignedInt durationFrames;
	const char *label;
	UnitActivityInfo() : power(nullptr), commandOptions(0), remainingFrames(0), durationFrames(0), label("") {}
	Bool set(UnsignedInt remaining, UnsignedInt duration, const char *phase,
		const SpecialPowerTemplate *ability, UnsignedInt options = 0)
	{
		power = ability;
		commandOptions = options;
		remainingFrames = remaining;
		durationFrames = duration < remaining ? remaining : duration;
		label = phase;
		return power && remainingFrames > 0 && duration > 0;
	}
	Real remainingFraction() const
	{
		return durationFrames ? (Real)remainingFrames / durationFrames : 0.0f;
	}
};
