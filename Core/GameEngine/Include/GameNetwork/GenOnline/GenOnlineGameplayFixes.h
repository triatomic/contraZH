#pragma once
#include "Lib/BaseType.h"

// The gameplay fixes a match can turn back to the original behavior. A match carries the fixes of its host in its game options and its replay.
// Each value is a bit of the game options, so a new fix goes at the end.
enum GenOnlineGameplayFix
{
	GenOnlineGameplayFix_BuildingResumptionDelay,
	GenOnlineGameplayFix_ChinookPassengerDumping,
	GenOnlineGameplayFix_BlackLotusCashHack,
	GenOnlineGameplayFix_NoXpFromFlameKills,
	GenOnlineGameplayFix_NoXpFromHelixAttachmentKills,
	GenOnlineGameplayFix_NoXpFromOclKills,
	GenOnlineGameplayFix_NoXpFromPoisonKills,
	GenOnlineGameplayFix_PrematureBattleBusDeath,
	GenOnlineGameplayFix_StructureStealthDuringRepair,
	GenOnlineGameplayFix_SnipingEmptyStingerSites,
	GenOnlineGameplayFix_NukeOuterRadiusSearch,
	GenOnlineGameplayFix_NukeOuterRadiusDamage,
	GenOnlineGameplayFix_RadarWarningSuppression,
	GenOnlineGameplayFix_MultiCratePickup,
	GenOnlineGameplayFix_OccupantDetectionViaDragSelection,
	GenOnlineGameplayFix_PerpetualHordeBonus,
	GenOnlineGameplayFix_TunnelHealStacking,
	GenOnlineGameplayFix_UnreliableFirestorms,
	GenOnlineGameplayFix_DiagonalSpeedDiscrepancy,
	GenOnlineGameplayFix_DiagonalSpeedAverage,
	GenOnlineGameplayFix_PlayableAreaRestriction,
	GenOnlineGameplayFix_PingWheel,

	GenOnlineGameplayFix_Count
};

// The fixes of the running match, set when a match starts and back to the built in defaults when it ends.
extern UnsignedInt g_genOnlineGameplayFixesActive;

// TRUE when the running match keeps the original behavior of the fix, without a match the built in default of the fix applies.
inline Bool GenOnlineGameplayFixOriginal(GenOnlineGameplayFix fix)
{
	return (g_genOnlineGameplayFixesActive & (1u << fix)) != 0;
}

// Takes the fixes of the game info the match runs with, the built in defaults when it has none.
void GenOnlineGameplayFixesRefresh();

// Takes the built in defaults.
void GenOnlineGameplayFixesReset();

// The built in defaults, a set bit keeps the original behavior of its fix.
UnsignedInt GenOnlineGameplayFixesDefault();

// The number of fixes of the first release that sent them, a game without a count in its options comes from it.
const Int GenOnlineGameplayFixesFirstRelease = 13;

// Keeps the bits of the fixes a writer knows and gives the fixes it does not know their built in default.
UnsignedInt GenOnlineGameplayFixesKnownBy(UnsignedInt fixes, Int count);

// The bits that belong to a fix, the others of a game option are dropped.
UnsignedInt GenOnlineGameplayFixesMask();

// The fixes a host gives its game, those of the service when it sent any and the built in defaults otherwise.
UnsignedInt GenOnlineGameplayFixesForHost();

// Takes the fixes of the service, an object of fix names with "original" or "fixed", and a fix it leaves out keeps its built in default.
void GenOnlineGameplayFixesSetFromService(const char *json);
