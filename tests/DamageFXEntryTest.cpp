#ifdef NDEBUG
#undef NDEBUG
#endif

#include "Common/DamageFXEntry.h"

#include <cassert>
#include <cstdio>

class FXList
{
};

static FXList s_major, s_minor, s_ownMajor, s_ownMinor;

static DamageFXEntry makeStatus()
{
	DamageFXEntry entry;
	entry.setAmountForMajorFX(2000.0f);
	entry.setMajorFX(&s_major);
	entry.setMinorFX(&s_minor);
	entry.setThrottleTime(3);
	return entry;
}

static void check(const DamageFXEntry& own, float amount, const FXList* major, const FXList* minor, unsigned int time)
{
	DamageFXEntry entry = makeStatus();
	entry.applySetFields(own);
	assert(entry.m_amountForMajorFX == amount);
	assert(entry.m_majorDamageFXList == major);
	assert(entry.m_minorDamageFXList == minor);
	assert(entry.m_damageFXThrottleTime == time);
}

int main()
{
	DamageFXEntry own;
	assert(own.m_setFields == 0);
	check(own, 2000.0f, &s_major, &s_minor, 3);

	own.setAmountForMajorFX(0.0f);
	assert(own.m_setFields != 0);
	check(own, 0.0f, &s_major, &s_minor, 3);

	own.clear();
	own.setMajorFX(&s_ownMajor);
	check(own, 2000.0f, &s_ownMajor, &s_minor, 3);

	own.clear();
	own.setMinorFX(&s_ownMinor);
	check(own, 2000.0f, &s_major, &s_ownMinor, 3);

	own.clear();
	own.setThrottleTime(0);
	check(own, 2000.0f, &s_major, &s_minor, 0);

	// "None" is a set value, so it silences the STATUS fx.
	own.clear();
	own.setMajorFX(nullptr);
	check(own, 2000.0f, nullptr, &s_minor, 3);

	own.clear();
	assert(own.m_setFields == 0);
	check(own, 2000.0f, &s_major, &s_minor, 3);

	std::puts("DamageFXEntry tests passed");
	return 0;
}
