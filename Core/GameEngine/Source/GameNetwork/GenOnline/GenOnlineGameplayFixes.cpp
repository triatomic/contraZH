#include "GameNetwork/GenOnline/GenOnlineGameplayFixes.h"
#include "Common/GameDefines.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/GenOnline/GenOnlineInclude.h"
#include "../json.hpp"
#include <string>

namespace
{
struct GameplayFixInfo
{
	const char *name;
	Bool originalByDefault;
};

// The service names of the fixes in the order of GenOnlineGameplayFix, with the built in default of each.
const GameplayFixInfo s_fixes[GenOnlineGameplayFix_Count] =
{
	{ "building_resumption_delay", PRESERVE_BUILDING_RESUMPTION_DELAY != 0 },
	{ "chinook_passenger_dumping", PRESERVE_CHINOOK_PASSENGER_DUMPING != 0 },
	{ "black_lotus_cash_hack", PRESERVE_HARDCODED_BLACK_LOTUS_CASH_HACK != 0 },
	{ "no_xp_from_flame_kills", PRESERVE_NO_XP_FROM_FLAME_KILLS != 0 },
	{ "no_xp_from_helix_attachment_kills", PRESERVE_NO_XP_FROM_HELIX_ATTACHMENT_KILLS != 0 },
	{ "no_xp_from_ocl_kills", PRESERVE_NO_XP_FROM_OCL_KILLS != 0 },
	{ "no_xp_from_poison_kills", PRESERVE_NO_XP_FROM_POISON_KILLS != 0 },
	{ "premature_battle_bus_death", PRESERVE_PREMATURE_BATTLE_BUS_DEATH != 0 },
	{ "structure_stealth_during_repair", PRESERVE_STRUCTURE_STEALTH_DURING_REPAIR != 0 },
	{ "sniping_empty_stinger_sites", PRESERVE_SNIPING_EMPTY_STINGER_SITES != 0 },
	{ "nuke_outer_radius_search", PRESERVE_RETAIL_NUKE_MISSILE_OUTER_RADIUS_SEARCH != 0 },
	{ "nuke_outer_radius_damage", PRESERVE_RETAIL_NUKE_MISSILE_OUTER_RADIUS_DAMAGE != 0 },
	{ "radar_warning_suppression", PRESERVE_RADAR_WARNING_SUPPRESSION != 0 },
	{ "multi_crate_pickup", PRESERVE_MULTI_CRATE_PICKUP != 0 },
	{ "occupant_detection_via_drag_selection", PRESERVE_OCCUPANT_DETECTION_VIA_DRAG_SELECTION != 0 },
	{ "perpetual_horde_bonus", PRESERVE_PERPETUAL_HORDE_BONUS != 0 },
	{ "tunnel_heal_stacking", PRESERVE_TUNNEL_HEAL_STACKING != 0 },
	{ "unreliable_firestorms", PRESERVE_UNRELIABLE_FIRESTORMS != 0 },
	{ "diagonal_speed_discrepancy", PRESERVE_RETAIL_PHYSICS_FORWARD_SPEED_DISCREPANCY != 0 },
	{ "diagonal_speed_average", PRESERVE_RETAIL_PHYSICS_FORWARD_SPEED_AVERAGE != 0 },
	{ "playable_area_restriction", false },
	{ "ping_wheel", false },
};

Bool s_hasServiceFixes = FALSE;
UnsignedInt s_serviceFixes = 0;
}

UnsignedInt g_genOnlineGameplayFixesActive = GenOnlineGameplayFixesDefault();

UnsignedInt GenOnlineGameplayFixesMask()
{
	return (1u << GenOnlineGameplayFix_Count) - 1u;
}

UnsignedInt GenOnlineGameplayFixesKnownBy(UnsignedInt fixes, Int count)
{
	if (count >= GenOnlineGameplayFix_Count)
	{
		return fixes;
	}
	const UnsignedInt known = count <= 0 ? 0u : (1u << count) - 1u;
	return (fixes & known) | (GenOnlineGameplayFixesDefault() & ~known);
}

UnsignedInt GenOnlineGameplayFixesDefault()
{
	UnsignedInt fixes = 0;
	for (Int i = 0; i < GenOnlineGameplayFix_Count; ++i)
	{
		if (s_fixes[i].originalByDefault)
		{
			fixes |= 1u << i;
		}
	}
	return fixes;
}

void GenOnlineGameplayFixesRefresh()
{
	g_genOnlineGameplayFixesActive = TheGameInfo != nullptr ? TheGameInfo->getGameplayFixes() : GenOnlineGameplayFixesDefault();
}

void GenOnlineGameplayFixesReset()
{
	g_genOnlineGameplayFixesActive = GenOnlineGameplayFixesDefault();
}

UnsignedInt GenOnlineGameplayFixesForHost()
{
	return s_hasServiceFixes ? s_serviceFixes : GenOnlineGameplayFixesDefault();
}

void GenOnlineGameplayFixesSetFromService(const char *json)
{
	const nlohmann::json root = nlohmann::json::parse(json != nullptr ? json : "", nullptr, false);
	if (root.is_discarded() || !root.is_object())
	{
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[GameplayFixes] The service fixes are not an object, the built in defaults stay");
		return;
	}
	UnsignedInt fixes = GenOnlineGameplayFixesDefault();
	Int changed = 0;
	for (auto it = root.begin(); it != root.end(); ++it)
	{
		Int index = -1;
		for (Int i = 0; i < GenOnlineGameplayFix_Count; ++i)
		{
			if (it.key() == s_fixes[i].name)
			{
				index = i;
				break;
			}
		}
		if (index < 0)
		{
			NetworkLog(ELogVerbosity::LOG_RELEASE, "[GameplayFixes] Unknown fix %s is skipped", it.key().c_str());
			continue;
		}
		const std::string value = it.value().is_string() ? it.value().get<std::string>() : std::string();
		if (value == "original")
		{
			fixes |= 1u << index;
		}
		else if (value == "fixed")
		{
			fixes &= ~(1u << index);
		}
		else
		{
			NetworkLog(ELogVerbosity::LOG_RELEASE, "[GameplayFixes] Fix %s takes original or fixed, its built in default stays", it.key().c_str());
			continue;
		}
		++changed;
	}
	s_serviceFixes = fixes;
	s_hasServiceFixes = TRUE;
	NetworkLog(ELogVerbosity::LOG_RELEASE, "[GameplayFixes] The service set %d fixes, the fixes of a hosted game are %X", changed, fixes);
}
