/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: ControlBarPopupDescription.cpp /////////////////////////////////////////////////
//-----------------------------------------------------------------------------
//
//                       Electronic Arts Pacific.
//
//                       Confidential Information
//                Copyright (C) 2002 - All Rights Reserved
//
//-----------------------------------------------------------------------------
//
//	created:	Sep 2002
//
//	Filename: 	ControlBarPopupDescription.cpp
//
//	author:		Chris Huybregts
//
//	purpose:
//
//-----------------------------------------------------------------------------
///////////////////////////////////////////////////////////////////////////////

//-----------------------------------------------------------------------------
// SYSTEM INCLUDES ////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
// USER INCLUDES //////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
// DEFINES ////////////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
// PRIVATE FUNCTIONS //////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------


// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GlobalData.h"
#include "Common/BuildAssistant.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ProductionPrerequisite.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "GameClient/AnimateWindowManager.h"
#include "GameClient/DisconnectMenu.h"
#include "GameClient/GameWindow.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GameClient.h"
#include "GameClient/GameText.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/HotKey.h"
#include "GameClient/InGameUI.h"
#include "GameClient/ControlBar.h"
#ifdef RTS_ZEROHOUR
#include "GameClient/Shell.h"
#include "GameClient/LocalTooltip.h"
#include "GameClient/Image.h"
#include "Common/ThingFactory.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/ActiveBody.h"
#include "GameLogic/Module/TransportContain.h"
#include "GameLogic/Module/OverlordContain.h"
#include "GameLogic/Module/DroneCarrierContain.h"
#include "GameLogic/Module/MultiAddOnContain.h"
#include "GameLogic/Module/GarrisonContain.h"
#include "GameLogic/Module/TunnelContain.h"
#include "GameLogic/Module/CaveContain.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/SpecialAbilityUpdate.h"
#include "GameLogic/Module/StickyBombUpdate.h"
#include "GameLogic/Module/InstantDeathBehavior.h"

#include "GameClient/ControlBarScheme.h"
#endif
#include "GameClient/DisplayStringManager.h"
#include "GameClient/Display.h"
#include "GameClient/GameFont.h"
#include "GameClient/Drawable.h"
#include "GameClient/Mouse.h"
#include "GameLogic/Object.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/OverchargeBehavior.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/ScriptEngine.h"
#include "Common/SpecialPower.h"

#include "GameNetwork/NetworkInterface.h"

static WindowLayout *theLayout = nullptr;
static GameWindow *theWindow = nullptr;
static AnimateWindowManager *theAnimateWindowManager = nullptr;
static GameWindow *prevWindow = nullptr;
static Bool useAnimation = FALSE;
#ifdef RTS_ZEROHOUR
static const Image *s_cardImage = nullptr;
static Int s_cardIconWidth = 48;
static Int s_cardIconHeight = 48;
static Int s_cardPadding = 12;
static Int s_cardTopPadding = 12;

static LocalTooltipHover s_cardHover;
static Bool s_cardPopulated = FALSE;
static Int s_cardHeaderBottom = 0;
static Int s_cardPurchaseTop = 0;
static Int s_cardStatsTop = 0;
static Int s_cardStatsBottom = 0;

struct LocalTooltipPalette
{
	Color body, stripe, header, stats, metal, edge, accent, label;
};

static LocalTooltipPalette localTooltipPalette(AsciiString side)
{
	side.toLower();
	LocalTooltipPalette palette = {(Color)0xFF191919, (Color)0xFF202020, (Color)0xFF242424, (Color)0xFF1C1C1C,
		(Color)0xFF898985, (Color)0xFF444441, (Color)0xFFAAAA9C, (Color)0xFFD5D5C8};
	if (strstr(side.str(), "america") || strstr(side.str(), "usa"))
	{
		palette.body = 0xFF18282C;
		palette.stripe = 0xFF1A252D;
		palette.header = 0xFF202F39;
		palette.stats = 0xFF19252D;
		palette.metal = 0xFF7B939B;
		palette.edge = 0xFF3A5159;
		palette.accent = 0xFF6098B5;
		palette.label = 0xFFB7D4E4;
	}
	else if (strstr(side.str(), "china"))
	{
		palette.body = 0xFF25221A;
		palette.stripe = 0xFF2A2119;
		palette.header = 0xFF312421;
		palette.stats = 0xFF281F19;
		palette.metal = 0xFF887E68;
		palette.edge = 0xFF504A3A;
		palette.accent = 0xFFBD4540;
		palette.label = 0xFFE4BEA1;
	}
	else if (strstr(side.str(), "gla"))
	{
		palette.body = 0xFF23271A;
		palette.stripe = 0xFF2B2619;
		palette.header = 0xFF332E1E;
		palette.stats = 0xFF282417;
		palette.metal = 0xFF8D9371;
		palette.edge = 0xFF48503A;
		palette.accent = 0xFF8B9557;
		palette.label = 0xFFDDCBA1;
	}
	return palette;
}

static LocalTooltipPalette currentTooltipPalette()
{
	ControlBarSchemeManager *manager = TheControlBar->getControlBarSchemeManager();
	const ControlBarScheme *scheme = manager ? manager->getCurrentScheme() : nullptr;
	return localTooltipPalette(scheme ? scheme->m_side : AsciiString::TheEmptyString);
}

enum LocalMetricKind
{
	LOCAL_HEALTH, LOCAL_DAMAGE, LOCAL_RELOAD, LOCAL_RANGE, LOCAL_SPEED,
	LOCAL_COST, LOCAL_BUILD_TIME, LOCAL_POWER, LOCAL_SCIENCE, LOCAL_BOMB, LOCAL_CAPACITY
};

struct LocalTooltipMetric
{
	LocalMetricKind kind;
	UnicodeString text;
};

static std::vector<LocalTooltipMetric> s_cardMetrics;
static Real s_cardScale = 1.0f;
static Int s_cardWidth = 344;
static Real s_cardMetricScale = 1.0f;

static void addLocalMetric(LocalMetricKind kind, Real value, Bool seconds = FALSE)
{
	if (value <= 0.0f || value > 100000000.0f)
	{
		return;
	}
	LocalTooltipMetric metric;
	metric.kind = kind;
	if (seconds && fabs(value - floor(value + 0.5f)) > 0.049f)
	{
		metric.text.format(L"%.1f s", value);
	}
	else
	{
		metric.text.format(seconds ? L"%.0f s" : L"%.0f", value);
	}
	s_cardMetrics.push_back(metric);
}

static Bool isLocalCombatWeapon(const WeaponTemplate *weapon)
{
	if (!weapon || !IsHealthDamagingDamage(weapon->getDamageType()) || (weapon->getDamageType() == DAMAGE_HEALING || weapon->getDamageType() == DAMAGE_HAZARD_CLEANUP ||
		 weapon->getDamageType() == DAMAGE_DISARM || weapon->getDamageType() == DAMAGE_DEPLOY))
	{
		return FALSE;
	}
	if (!(weapon->getAffectsMask() & WEAPON_AFFECTS_ENEMIES))
	{
		return FALSE;
	}
	const WeaponBonus base;
	return weapon->getPrimaryDamage(base) >= 1.0f;
}

static Bool localMetricPrimary(LocalMetricKind kind)
{
	return kind == LOCAL_HEALTH || kind == LOCAL_DAMAGE || kind == LOCAL_BOMB ||
		kind == LOCAL_SPEED || kind == LOCAL_RELOAD || kind == LOCAL_RANGE;
}

static Int localMetricRank(LocalMetricKind kind)
{
	static const Int ranks[] = {0, 1, 3, 4, 2, 5, 6, 7, 8, 1, 9};
	return ranks[kind];
}

static Bool localMetricBefore(const LocalTooltipMetric &a, const LocalTooltipMetric &b)
{
	return localMetricRank(a.kind) < localMetricRank(b.kind);
}

static Bool localMetricInHeader(LocalMetricKind kind)
{
	return kind == LOCAL_COST || kind == LOCAL_BUILD_TIME;
}

static void localMetricCell(size_t index, Int &row, Int &column)
{
	row = 0;
	column = -1;
	Bool previousPrimary = TRUE;
	for (size_t i = 0; i <= index; ++i)
	{
		if (localMetricInHeader(s_cardMetrics[i].kind))
		{
			continue;
		}
		const Bool primary = localMetricPrimary(s_cardMetrics[i].kind);
		if (++column == 5 || (column > 0 && previousPrimary != primary))
		{
			++row;
			column = 0;
		}
		previousPrimary = primary;
	}
}

static Int localMetricRows()
{
	for (size_t i = s_cardMetrics.size(); i > 0; --i)
	{
		if (!localMetricInHeader(s_cardMetrics[i - 1].kind))
		{
			Int row, column;
			localMetricCell(i - 1, row, column);
			return row + 1;
		}
	}
	return 0;
}

static Int localMetricRowWidth(Real scale)
{
	DisplayString *value = TheDisplayStringManager->newDisplayString();
	value->setFont(TheFontLibrary->getFont("Arial", __max(7, (Int)(11 * scale)), TRUE));
	Int cell = 0;
	for (size_t i = 0; i < s_cardMetrics.size(); ++i)
	{
		if (localMetricInHeader(s_cardMetrics[i].kind))
		{
			continue;
		}
		value->setText(s_cardMetrics[i].text);
		Int tw, th;
		value->getSize(&tw, &th);
		cell = __max(cell, (Int)(16 * scale) + __max(2, (Int)(3 * scale)) + tw + (Int)(7 * scale));
	}
	TheDisplayStringManager->freeDisplayString(value);
	return cell * 5;
}

static void addLocalWeaponMetrics(const WeaponTemplate *weapon, Bool full, Bool explosive = FALSE)
{
	if (!isLocalCombatWeapon(weapon))
	{
		return;
	}
	const WeaponBonus base;
	const Real damage = weapon->getPrimaryDamage(base);
	if (damage < 1.0f)
	{
		return;
	}
	addLocalMetric(explosive ? LOCAL_BOMB : LOCAL_DAMAGE, damage);
	if (full)
	{
		// Hovering must never sample the simulation random number generator.
		const Int reload = weapon->getClipSize() > 0 ? weapon->getClipReloadTime(base) : 0;
		const Int minimum = weapon->getMinDelayBetweenShots();
		const Int maximum = weapon->getMaxDelayBetweenShots();
		if (reload > 0 || minimum == maximum)
		{
			addLocalMetric(LOCAL_RELOAD, (reload > 0 ? reload : minimum) / (Real)LOGICFRAMES_PER_SECOND, TRUE);
		}
		addLocalMetric(LOCAL_RANGE, weapon->getAttackRange(base));
	}
}

static ScienceType localTooltipScience(const CommandButton *command, const Player *player)
{
	ScienceType science = SCIENCE_INVALID;
	if (command && command->getCommandType() == GUI_COMMAND_PURCHASE_SCIENCE)
	{
		const ScienceVec &sciences = command->getScienceVec();
		for (size_t i = 0; i < sciences.size(); ++i)
		{
			science = sciences[i];
			if (!player->hasScience(science))
			{
				break;
			}
		}
	}
	return science;
}

static void collectLocalTooltipMetrics(const CommandButton *command, const ThingTemplate *thing,
	const UpgradeTemplate *upgrade, Player *player, Object *source, Bool purchase)
{
	s_cardMetrics.clear();
	if (command && command->getCommandType() == GUI_COMMAND_SELECT_ALL_UNITS_OF_TYPE)
	{
		return;
	}
	if (command && command->getCommandType() == GUI_COMMAND_PURCHASE_SCIENCE)
	{
		for (size_t i = 0; i < command->getScienceVec().size(); ++i)
		{
			const ScienceType science = command->getScienceVec()[i];
			if (!player->hasScience(science))
			{
				addLocalMetric(LOCAL_SCIENCE, TheScienceStore->getSciencePurchaseCost(science));
				break;
			}
		}
		return;
	}
	if (thing)
	{
		Real health = 0.0f, speed = 0.0f;
		Int capacity = 0;
		const ModuleInfo &modules = thing->getBehaviorModuleInfo();
		for (Int i = 0; i < modules.getCount(); ++i)
		{
			const ModuleData *data = modules.getNthData(i);
			const OpenContainModuleData *contain = dynamic_cast<const OpenContainModuleData *>(data);
			const TransportContainModuleData *transport = dynamic_cast<const TransportContainModuleData *>(data);
			const Bool passengerContainer = contain && !dynamic_cast<const OverlordContainModuleData *>(data) &&
				!dynamic_cast<const DroneCarrierContainModuleData *>(data) &&
				!dynamic_cast<const MultiAddOnContainModuleData *>(data) &&
				(transport || dynamic_cast<const GarrisonContainModuleData *>(data) ||
				 dynamic_cast<const TunnelContainModuleData *>(data) || dynamic_cast<const CaveContainModuleData *>(data));
			if (passengerContainer && (contain->m_allowInsideKindOf.test(KINDOF_INFANTRY) ||
				contain->m_allowInsideKindOf.test(KINDOF_VEHICLE)))
			{
				capacity = __max(capacity, transport ? transport->m_slotCapacity : contain->m_containMax);
			}
			const ActiveBodyModuleData *body = dynamic_cast<const ActiveBodyModuleData *>(data);
			if (body)
			{
				health = body->m_maxHealth;
			}
			const AIUpdateModuleData *ai = dynamic_cast<const AIUpdateModuleData *>(data);
			const LocomotorTemplateVector *locomotors = ai ? ai->findLocomotorTemplateVector(LOCOMOTORSET_NORMAL) : nullptr;
			for (size_t j = 0; locomotors && j < locomotors->size(); ++j)
			{
				speed = __max(speed, (*locomotors)[j]->friend_getMaxSpeed() * LOGICFRAMES_PER_SECOND);
			}
		}
		const Bool indirect = thing->isKindOf(KINDOF_MOB_NEXUS) || thing->isKindOf(KINDOF_SPAWNS_ARE_THE_WEAPONS);
		if (!thing->isKindOf(KINDOF_MOB_NEXUS) && !thing->isKindOf(KINDOF_UNATTACKABLE))
		{
			addLocalMetric(LOCAL_HEALTH, health);
		}
		const WeaponSetFlags flags;
		const WeaponTemplateSet *weapons = thing->findWeaponTemplateSet(flags);
		for (Int i = 0; !indirect && thing->isKindOf(KINDOF_CAN_ATTACK) && weapons && i < WEAPONSLOT_COUNT; ++i)
		{
			const WeaponTemplate *weapon = weapons->getNth((WeaponSlotType)i);
			const WeaponBonus base;
			if (isLocalCombatWeapon(weapon) && weapon->getAttackRange(base) > 0.0f &&
				weapons->getNthCommandSourceMask((WeaponSlotType)i) != 0)
			{
				addLocalWeaponMetrics(weapon, TRUE);
				break;
			}
		}
		addLocalMetric(LOCAL_SPEED, speed);
		addLocalMetric(LOCAL_CAPACITY, capacity);
		if (purchase)
		{
			addLocalMetric(LOCAL_COST, thing->calcCostToBuild(player));
			addLocalMetric(LOCAL_BUILD_TIME, thing->calcTimeToBuild(player) / (Real)LOGICFRAMES_PER_SECOND, TRUE);
		}
		const Int power = thing->getEnergyProduction();
		if (power)
		{
			LocalTooltipMetric metric;
			metric.kind = LOCAL_POWER;
			metric.text.format(L"%+d", power);
			s_cardMetrics.push_back(metric);
		}
	}
	else if (upgrade && purchase)
	{
		addLocalMetric(LOCAL_BUILD_TIME, upgrade->calcTimeToBuild(player) / (Real)LOGICFRAMES_PER_SECOND, TRUE);
		addLocalMetric(LOCAL_COST, upgrade->calcCostToBuild(player));
	}
	else if (command && !upgrade)
	{
		const SpecialPowerTemplate *power = command->getSpecialPowerTemplate();
		if (command->getCommandType() == GUI_COMMAND_FIRE_WEAPON && source)
		{
			const Weapon *weapon = source->getWeaponInWeaponSlot(command->getWeaponSlot());
			addLocalWeaponMetrics(weapon ? weapon->getTemplate() : nullptr, FALSE);
		}
		if (power)
		{
			if (source)
			{
				const ModuleInfo &modules = source->getTemplate()->getBehaviorModuleInfo();
				for (Int i = 0; i < modules.getCount(); ++i)
				{
					const SpecialAbilityUpdateModuleData *ability = dynamic_cast<const SpecialAbilityUpdateModuleData *>(modules.getNthData(i));
					if (!ability || ability->m_specialPowerTemplate != power || ability->m_specialObjectName.isEmpty())
					{
						continue;
					}
					const ThingTemplate *effect = TheThingFactory->findTemplate(ability->m_specialObjectName, FALSE);
					if (!effect)
					{
						continue;
					}
					const ModuleInfo &effects = effect->getBehaviorModuleInfo();
					for (Int j = 0; j < effects.getCount(); ++j)
					{
						const StickyBombUpdateModuleData *bomb = dynamic_cast<const StickyBombUpdateModuleData *>(effects.getNthData(j));
						if (bomb)
						{
							addLocalWeaponMetrics(bomb->m_geometryBasedDamageWeaponTemplate, FALSE, TRUE);
						}
						const InstantDeathBehaviorModuleData *death = dynamic_cast<const InstantDeathBehaviorModuleData *>(effects.getNthData(j));
						if (death && s_cardMetrics.empty())
						{
							for (size_t k = 0; k < death->m_weapons.size(); ++k)
							{
								addLocalWeaponMetrics(death->m_weapons[k], FALSE, TRUE);
							}
						}
					}
				}
			}
			// This power creates a mine through an aircraft OCL rather than a weapon slot.
			if (power->getName() == AsciiString("SuperweaponDeployATMines"))
			{
				const UpgradeTemplate *explosives = TheUpgradeCenter->findUpgrade("Upgrade_GLABombTruckHighExplosiveBomb");
				const Bool improved = explosives && player->hasUpgradeComplete(explosives);
				addLocalWeaponMetrics(TheWeaponStore->findWeaponTemplate(improved ? "ATMineDetonationWeaponUpgraded" : "ATMineDetonationWeapon"), FALSE, TRUE);
			}
			if (command->getCommandType() != GUI_COMMAND_FIRE_WEAPON)
			{
				if (power->getReloadTime() > 1)
				{
					addLocalMetric(LOCAL_RELOAD, power->getReloadTime() / (Real)LOGICFRAMES_PER_SECOND, TRUE);
				}
				addLocalMetric(LOCAL_COST, power->getCost());
			}
		}
	}
}

static UnicodeString localTooltipTitle(UnicodeString name)
{
	std::wstring text(name.str());
	const size_t suffix = text.rfind(L'(');
	if (suffix != std::wstring::npos && !text.empty() && text[text.size() - 1] == L')' &&
		(text.size() - suffix == 3 || (text.size() - suffix == 4 && text[suffix + 1] == L'&')))
	{
		text.erase(suffix);
	}
	while (!text.empty() && text[text.size() - 1] == L' ')
	{
		text.erase(text.size() - 1);
	}
	UnicodeString result;
	for (size_t i = 0; i < text.size(); ++i)
	{
		if (text[i] != L'&')
		{
			result.concat((WideChar)towupper(text[i]));
		}
	}
	return result;
}

static void prepareLocalTooltipText(const CommandButton *command, Object *source,
	UnicodeString &name, UnicodeString &description)
{
	const ScienceType science = localTooltipScience(command, ThePlayerList->getLocalPlayer());
	if (science != SCIENCE_INVALID)
	{
		TheScienceStore->getNameAndDescription(science, name, description);
	}
	name = localTooltipTitle(name);
	if (!command)
	{
		return;
	}
	const SpecialPowerTemplate *power = command->getSpecialPowerTemplate();
	if (!power)
		return;
	if (power->getReloadTime() > 0)
	{
		std::wstring text(description.str());
		const size_t timer = text.find(L"\n\nCountdown Timer:");
		if (timer != std::wstring::npos && text.find(L'\n', timer + 2) == std::wstring::npos)
		{
			text.erase(timer);
			description = UnicodeString(text.c_str());
		}
	}
}

static UnicodeString cleanLocalTooltipDescription(const UnicodeString &description)
{
	Bool powerShown = FALSE;
	for (size_t i = 0; i < s_cardMetrics.size(); ++i)
	{
		powerShown = powerShown || s_cardMetrics[i].kind == LOCAL_POWER;
	}
	std::wstring input(description.str()), result;
	for (size_t start = 0; start < input.size();)
	{
		const size_t end = input.find(L'\n', start);
		std::wstring line = input.substr(start, end == std::wstring::npos ? std::wstring::npos : end - start);
		const size_t first = line.find_first_not_of(L" \t\r");
		if (first != std::wstring::npos)
		{
			line = line.substr(first, line.find_last_not_of(L" \t\r") - first + 1);
			const Bool category = result.empty() && line == L"Resource Structure";
			const Bool duplicatePower = powerShown &&
				(line.find(L"Power Required:") == 0 || line.find(L"Power Supplied:") == 0 || line.find(L"Power Produced:") == 0);
			if (!category && !duplicatePower)
			{
				if (!result.empty())
				{
					result += L'\n';
				}
				result += line;
			}
		}
		if (end == std::wstring::npos)
		{
			break;
		}
		start = end + 1;
	}
	return UnicodeString(result.c_str());
}

static UnicodeString wrapLocalTooltipText(const UnicodeString &text, DisplayString *measure, Int width)
{
	std::wstring input(text.str()), output, line;
	measure->setWordWrap(0);
	for (size_t start = 0; start < input.size();)
	{
		if (input[start] == L'\n')
		{
			output += line + L'\n';
			line.clear();
			++start;
			continue;
		}
		if (input[start] == L' ' || input[start] == L'\t' || input[start] == L'\r')
		{
			++start;
			continue;
		}
		const size_t end = input.find_first_of(L" \t\r\n", start);
		std::wstring word = input.substr(start, end == std::wstring::npos ? std::wstring::npos : end - start);
		const std::wstring candidate = line.empty() ? word : line + L' ' + word;
		Int measuredWidth, measuredHeight;
		measure->setText(UnicodeString(candidate.c_str()));
		measure->getSize(&measuredWidth, &measuredHeight);
		if (measuredWidth < width)
		{
			line = candidate;
			start = end == std::wstring::npos ? input.size() : end;
			continue;
		}
		if (!line.empty())
		{
			output += line + L'\n';
			line.clear();
		}
		measure->setText(UnicodeString(word.c_str()));
		measure->getSize(&measuredWidth, &measuredHeight);
		if (measuredWidth < width)
		{
			line = word;
			start = end == std::wstring::npos ? input.size() : end;
			continue;
		}
		for (size_t i = 0; i < word.size(); ++i)
		{
			const std::wstring next = line + word[i];
			measure->setText(UnicodeString(next.c_str()));
			measure->getSize(&measuredWidth, &measuredHeight);
			if (measuredWidth >= width && !line.empty())
			{
				output += line + L'\n';
				line.clear();
			}
			line += word[i];
		}
		start = end == std::wstring::npos ? input.size() : end;
	}
	output += line;
	measure->setWordWrap(width);
	return UnicodeString(output.c_str());
}

static const char *localMetricImageName(LocalMetricKind kind)
{
	const char *names[] = {"LocalStatHealth", "LocalStatDamage", "LocalStatReload", "LocalStatRange",
		"LocalStatSpeed", "LocalStatCost", "LocalStatBuildTime", "LocalStatPower", "LocalStatScience", "LocalStatBomb", "LocalStatCapacity"};
	return names[kind];
}

static void drawLocalMetricIcon(LocalMetricKind kind, Int x, Int y, Real size)
{
	const Image *image = TheMappedImageCollection->findImageByName(localMetricImageName(kind));
	if (image)
	{
		TheDisplay->drawImage(image, x, y, x + (Int)size, y + (Int)size,
			kind == LOCAL_BUILD_TIME ? 0xFFD0F3FF : 0xFFFFFFFF);
	}
}

static Bool localTooltipContextVisible(GameWindow *anchor)
{
	if ((!TheInGameUI->getInputEnabled() || TheInGameUI->isQuitMenuVisible() || (TheShell && TheShell->isShellActive())))
	{
		return FALSE;
	}
	GameWindow *promotions = TheWindowManager->winGetWindowFromId(nullptr,
		TheNameKeyGenerator->nameToKey("GeneralsExpPoints.wnd:GenExpParent"));
	if (promotions && !TheWindowManager->isHidden(promotions))
	{
		for (GameWindow *window = anchor; window; window = window->winGetParent())
		{
			if (window == promotions)
			{
				return anchor && !TheWindowManager->isHidden(anchor);
			}
		}
		return FALSE;
	}
	return anchor && !TheWindowManager->isHidden(anchor);
}

static void drawLocalSkinSlice(Image *slice, const Image *source, Real sx, Real sy, Real sw, Real sh,
	Int x, Int y, Int w, Int h)
{
	const Region2D *base = source->getUV();
	const Real u = (base->hi.x - base->lo.x) / source->getImageWidth();
	const Real v = (base->hi.y - base->lo.y) / source->getImageHeight();
	Region2D uv;
	uv.lo.x = base->lo.x + sx * u;
	uv.lo.y = base->lo.y + sy * v;
	uv.hi.x = uv.lo.x + sw * u;
	uv.hi.y = uv.lo.y + sh * v;
	slice->setUV(&uv);
	TheDisplay->drawImage(slice, x, y, x + w, y + h);
}

Bool drawLocalTooltipSkin(Int x, Int y, Int w, Int h)
{
	ControlBarSchemeManager *manager = TheControlBar->getControlBarSchemeManager();
	const ControlBarScheme *scheme = manager ? manager->getCurrentScheme() : nullptr;
	const ControlBarSchemeImage *part = nullptr;
	if (scheme)
	{
		for (Int layer = 0; layer < MAX_CONTROL_BAR_SCHEME_IMAGE_LAYERS && !part; ++layer)
		{
			for (ControlBarScheme::ControlBarSchemeImageList::const_iterator it = scheme->m_layer[layer].begin(); it != scheme->m_layer[layer].end(); ++it)
			{
				if ((*it)->m_image && strstr((*it)->m_image->getName().str(), "ProCommandBar"))
				{
					part = *it;
					break;
				}
			}
		}
	}
	if (!part || part->m_image->getImageWidth() != 1920 || part->m_image->getImageHeight() != 512)
	{
		return FALSE;
	}
	const Image *source = part->m_image;
	Image *slice = newInstance(Image);
	slice->setFilename(source->getFilename());
	slice->setTextureWidth(source->getTextureSize()->x);
	slice->setTextureHeight(source->getTextureSize()->y);
	const Real scale = TheDisplay->getHeight() / (Real)scheme->m_ScreenCreationRes.y;
	const Int edge = __max(3, (Int)(8 * scale));
	const Int tileH = __max(1, (Int)(16 * scale));
	for (Int ty = y + edge; ty < y + h - edge; ty += tileH)
	{
		const Int dh = __min(tileH, y + h - edge - ty);
		drawLocalSkinSlice(slice, source, 680, 358, 16, 16.0f * dh / tileH,
			x + edge, ty, w - 2 * edge, dh);
	}
	// The neutral frame comes from the same HUD atlas, without the faction's red tab.
	drawLocalSkinSlice(slice, source, 0, 181, 8, 8, x, y, edge, edge);
	drawLocalSkinSlice(slice, source, 326, 181, 8, 8, x + w - edge, y, edge, edge);
	drawLocalSkinSlice(slice, source, 0, 503, 8, 8, x, y + h - edge, edge, edge);
	drawLocalSkinSlice(slice, source, 326, 503, 8, 8, x + w - edge, y + h - edge, edge, edge);
	drawLocalSkinSlice(slice, source, 12, 181, 100, 8, x + edge, y, w - 2 * edge, edge);
	drawLocalSkinSlice(slice, source, 12, 503, 100, 8, x + edge, y + h - edge, w - 2 * edge, edge);
	drawLocalSkinSlice(slice, source, 0, 200, 8, 100, x, y + edge, edge, h - 2 * edge);
	drawLocalSkinSlice(slice, source, 326, 200, 8, 100, x + w - edge, y + edge, edge, h - 2 * edge);
	deleteInstance(slice);
	return TRUE;
}

static void localTooltipDraw(GameWindow *window, WinInstanceData *)
{
	if (!localTooltipContextVisible(prevWindow))
	{
		return;
	}
	Int x, y, w, h;
	window->winGetScreenPosition(&x, &y);
	window->winGetSize(&w, &h);
	const LocalTooltipPalette palette = currentTooltipPalette();
	TheDisplay->drawFillRect(x, y, w, h, palette.body);
	TheDisplay->drawOpenRect(x, y, w, h, 1.0f, palette.metal);
	if (s_cardImage)
	{
		TheDisplay->drawFillRect(x + s_cardPadding - 1, y + s_cardTopPadding - 1,
			s_cardIconWidth + 2, s_cardIconHeight + 2, palette.metal);
		TheDisplay->drawImage(s_cardImage, x + s_cardPadding, y + s_cardTopPadding,
			x + s_cardPadding + s_cardIconWidth, y + s_cardTopPadding + s_cardIconHeight);
	}
	if (localMetricRows() > 0)
	{
		TheDisplay->drawFillRect(x + s_cardPadding, y + s_cardStatsTop,
			w - s_cardPadding * 2, 1, palette.edge);
	}
	DisplayString *value = TheDisplayStringManager->newDisplayString();
	Int purchaseX = x + s_cardPadding + (s_cardImage ? s_cardIconWidth + (Int)(14 * s_cardScale) : 0);
	const Int cellWidth = (w - s_cardPadding * 2) / 5;
	for (size_t i = 0; i < s_cardMetrics.size(); ++i)
	{
		const LocalTooltipMetric &metric = s_cardMetrics[i];
		const Bool header = localMetricInHeader(metric.kind);
		const Real scale = header ? s_cardScale * 1.18f : s_cardMetricScale;
		const Int icon = (Int)(16 * scale);
		const Int gap = __max(2, (Int)(3 * scale));
		value->setFont(TheFontLibrary->getFont("Arial", __max(7, (Int)(11 * scale)), TRUE));
		Int row, column;
		localMetricCell(i, row, column);
		const Int mx = header ? purchaseX : x + s_cardPadding + column * cellWidth;
		const Int my = y + (header ? s_cardPurchaseTop : s_cardStatsTop + (Int)((12 + 27 * row) * s_cardScale));
		UnicodeString text = metric.text;
		Int textX = mx + icon + gap;
		if (metric.kind == LOCAL_COST)
		{
			text = UnicodeString(L"$ ");
			text.concat(metric.text);
			textX = mx;
		}
		else
		{
			const Int inset = metric.kind == LOCAL_RANGE ? __max(1, (Int)scale) : 0;
			drawLocalMetricIcon(metric.kind, mx + inset, my + inset, (Real)(icon - inset * 2));
		}
		value->setText(text);
		Int tw, th;
		value->getSize(&tw, &th);
		const Color color = metric.kind == LOCAL_COST ? 0xFF9DDF9E :
			(metric.kind == LOCAL_BUILD_TIME ? 0xFFB8DAEA : 0xFFE2E3D6);
		value->draw(textX, my + (icon - th) / 2, color, 0x00000000);
		if (header)
		{
			purchaseX = textX + tw + (Int)(20 * scale);
		}
	}
	TheDisplayStringManager->freeDisplayString(value);
}

void ControlBar::getCameoObjects(GameWindow *window, std::vector<Object *> &objects) const
{
	objects.clear();
	if (!window || !TheGameLogic || !TheInGameUI)
	{
		return;
	}
	if (window == m_rightHUDCameoWindow)
	{
		Object *object = m_currentSelectedDrawable ? m_currentSelectedDrawable->getObject() : nullptr;
		if (object && !object->isEffectivelyDead())
		{
			objects.push_back(object);
		}
		return;
	}
	for (size_t i = 0; i < m_smartSelectionGroups.size(); ++i)
	{
		if (window != m_smartSelectionButtons[i])
		{
			continue;
		}
		const SmartSelectionGroup &group = m_smartSelectionGroups[i];
		const DrawableList *selected = TheInGameUI->getAllSelectedDrawables();
		for (DrawableListCIt it = selected->begin(); it != selected->end(); ++it)
		{
			Object *object = (*it)->getObject();
			if (object && !object->isEffectivelyDead() &&
				(group.objectID != INVALID_ID ? object->getID() == group.objectID :
				object->getTemplate()->getReskinRoot() == group.thingTemplate))
			{
				objects.push_back(object);
			}
		}
		return;
	}
	if (m_currContext != CB_CONTEXT_COMMAND && m_currContext != CB_CONTEXT_STRUCTURE_INVENTORY)
	{
		return;
	}
	for (Int i = 0; i < MAX_COMMANDS_PER_SET; ++i)
	{
		if (m_containData[i].control != window || m_containData[i].objectID == INVALID_ID)
		{
			continue;
		}
		Object *object = TheGameLogic->findObjectByID(m_containData[i].objectID);
		if (object && !object->isEffectivelyDead() && object->getContainedBy())
		{
			objects.push_back(object);
		}
		return;
	}
}

Bool ControlBar::resolveLocalTooltip(GameWindow *window, const CommandButton *&command,
	const ThingTemplate *&thing, const UpgradeTemplate *&upgrade) const
{
	command = nullptr;
	thing = nullptr;
	upgrade = nullptr;
	Int cameo = -1;
	for (Int i = 0; i < MAX_RIGHT_HUD_UPGRADE_CAMEOS; ++i)
	{
		if (window == m_rightHUDUpgradeCameos[i])
		{
			cameo = i;
			break;
		}
	}
	std::vector<Object *> objects;
	getCameoObjects(window, objects);
	if (objects.empty() && window != m_rightHUDCameoWindow && cameo < 0)
	{
		return FALSE;
	}
	Drawable *focused = m_currentSelectedDrawable;
	Object *object = !objects.empty() ? objects[0] : (focused ? focused->getObject() : nullptr);
	if (!object)
	{
		return TRUE;
	}
	thing = object->getTemplate();
	if (object->getDrawable() && object->getDrawable()->getStealthLook() == STEALTHLOOK_DISGUISED_ENEMY)
	{
		thing = object->getDrawable()->getTemplate();
	}
	if (cameo >= 0)
	{
		upgrade = TheUpgradeCenter->findUpgrade(thing->getUpgradeCameoName(cameo));
		thing = nullptr;
	}
	for (CommandButton *candidate = m_commandButtons; candidate; candidate = candidate->friend_getNext())
	{
		if ((upgrade && candidate->getUpgradeTemplate() == upgrade) ||
			(thing && candidate->getThingTemplate() == thing))
		{
			if (!command || candidate->getDescriptionLabel().isNotEmpty())
			{
				command = candidate;
			}
			if (candidate->getDescriptionLabel().isNotEmpty())
			{
				break;
			}
		}
	}
	return TRUE;
}

void ControlBar::showLocalTooltip(GameWindow *cmdButton, UnsignedInt now)
{
	if (TheInGameUI->areTooltipsDisabled() || !cmdButton || !m_buildToolTipLayout || TheWindowManager->isHidden(cmdButton) ||
		!localTooltipContextVisible(cmdButton) ||
		TheScriptEngine->isGameEnding() || (TheDisconnectMenu && TheDisconnectMenu->isScreenVisible()))
	{
		deleteBuildTooltipLayout();
		return;
	}
	const CommandButton *command;
	const ThingTemplate *thing;
	const UpgradeTemplate *upgrade;
	const Bool cameo = resolveLocalTooltip(cmdButton, command, thing, upgrade);
	if (!cameo && BitIsSet(cmdButton->winGetStyle(), GWS_PUSH_BUTTON))
	{
		command = (const CommandButton *)GadgetButtonGetData(cmdButton);
		if (!command)
		{
			deleteBuildTooltipLayout();
			return;
		}
	}
	const void *content = upgrade ? (const void *)upgrade : (thing ? (const void *)thing : (const void *)command);
	Drawable *focus = m_currentSelectedDrawable;
	UnsignedInt context = (cameo || command) && focus && focus->getObject() ? focus->getObject()->getID() : 0;
	Player *player = ThePlayerList->getLocalPlayer();
	const ScienceType science = localTooltipScience(command, player);
	if (science != SCIENCE_INVALID)
	{
		context = ((UnsignedInt)science + 1) * 2 + (player->hasScience(science) ? 1 : 0);
	}
	const Bool ready = s_cardHover.update(cmdButton, content, context, now);
	prevWindow = cmdButton;
	m_showBuildToolTipLayout = TRUE;
	useAnimation = FALSE;
	if (!ready)
	{
		s_cardPopulated = FALSE;
		s_cardImage = nullptr;
		m_buildToolTipLayout->hide(TRUE);
		return;
	}
	if (!s_cardPopulated)
	{
		populateBuildTooltipLayout(cameo ? nullptr : command, cmdButton);
		s_cardPopulated = !m_buildToolTipLayout->isHidden();
	}
	return;
}

void ControlBar::updateLocalPortraitTooltip()
{
	if (!TheGameLogic->isInGame() || !TheMouse ||
		(!TheInGameUI->getInputEnabled() || TheInGameUI->isQuitMenuVisible() || (TheShell && TheShell->isShellActive())) || TheScriptEngine->isGameEnding())
	{
		deleteBuildTooltipLayout();
		return;
	}
	updateLocalTooltipAt(TheMouse->getMouseStatus()->pos, timeGetTime());
}

void ControlBar::updateLocalTooltipAt(const ICoord2D &mouse, UnsignedInt now)
{
	GameWindow *tooltip = nullptr;
	GameWindow *hit = TheWindowManager->findWindowUnderMouse(tooltip, &mouse, WIN_STATUS_ABOVE, WIN_STATUS_HIDDEN);
	if (!hit)
	{
		hit = TheWindowManager->findWindowUnderMouse(tooltip, &mouse, WIN_STATUS_NONE,
			WIN_STATUS_ABOVE | WIN_STATUS_BELOW | WIN_STATUS_HIDDEN);
	}
	if (!hit)
	{
		hit = TheWindowManager->findWindowUnderMouse(tooltip, &mouse, WIN_STATUS_BELOW, WIN_STATUS_HIDDEN);
	}
	const CommandButton *command;
	const ThingTemplate *thing;
	const UpgradeTemplate *upgrade;
	const Bool standard = tooltip && m_communicatorButton && tooltip->winGetTooltipFunc() &&
		tooltip->winGetTooltipFunc() == m_communicatorButton->winGetTooltipFunc();
	if (tooltip && (standard || resolveLocalTooltip(tooltip, command, thing, upgrade)))
	{
		showLocalTooltip(tooltip, now);
	}
	else
	{
		deleteBuildTooltipLayout();
	}
}

static void layoutLocalTooltip(WindowLayout *, GameWindow *, const Image *, UnicodeString,
	const UnicodeString&, const UnicodeString&);


void ControlBar::drawLocalTooltipAboveHUD()
{
	if (!m_buildToolTipLayout || m_buildToolTipLayout->isHidden() ||
		!localTooltipContextVisible(prevWindow))
	{
		return;
	}
	GameWindow *root = m_buildToolTipLayout->getFirstWindow();
	if (!root || root->winGetDrawFunc() != localTooltipDraw)
	{
		return;
	}
	localTooltipDraw(root, root->winGetInstanceData());
	for (GameWindow *child = root->winGetChild(); child; child = child->winGetNext())
	{
		if (!child->winIsHidden() && child->winGetDrawFunc())
		{
			child->winGetDrawFunc()(child, child->winGetInstanceData());
		}
	}
}

static void layoutLocalTooltip(WindowLayout *layout, GameWindow *anchor, const Image *image,
	UnicodeString name, const UnicodeString& status, const UnicodeString& description)
{
	GameWindow *root = layout->getFirstWindow();
	const Real scale = __max(1.0f, __min(1.75f, TheDisplay->getHeight() / 900.0f));
	const Int pad = (Int)(12 * scale);
	std::stable_sort(s_cardMetrics.begin(), s_cardMetrics.end(), localMetricBefore);
	s_cardMetricScale = scale;
	const Int maxWidth = (Int)TheDisplay->getWidth() - 2 * pad;
	const Int width = __min((Int)(326 * scale), maxWidth);
	Int metricWidth = localMetricRowWidth(s_cardMetricScale);
	while (metricWidth + 2 * pad > width && s_cardMetricScale > 0.35f)
	{
		s_cardMetricScale *= 0.95f;
		metricWidth = localMetricRowWidth(s_cardMetricScale);
	}
	const Real imageScale = image ? __min(72.0f * scale / __max(1, image->getImageWidth()),
		58.0f * scale / __max(1, image->getImageHeight())) : 1.0f;
	s_cardImage = image;
	s_cardPadding = s_cardTopPadding = pad;
	s_cardIconWidth = image ? __max(1, (Int)(image->getImageWidth() * imageScale)) : 0;
	s_cardIconHeight = image ? __max(1, (Int)(image->getImageHeight() * imageScale)) : 0;
	s_cardScale = scale;
	s_cardWidth = width;
	s_cardPurchaseTop = s_cardStatsTop = s_cardStatsBottom = 0;
	root->winSetDrawFunc(localTooltipDraw);
	const UnicodeString cleanName = localTooltipTitle(name);
	UnicodeString body = cleanLocalTooltipDescription(description);
	if (!status.isEmpty())
	{
		if (!body.isEmpty())
		{
			body.concat(L"\n");
		}
		body.concat(status);
	}
	const char *ids[] = {"StaticTextName", "StaticTextDescription", "StaticTextCost"};
	UnicodeString text[] = {cleanName, body, UnicodeString::TheEmptyString};
	Int y = pad;
	for (Int i = 0; i < 3; ++i)
	{
		AsciiString id;
		id.format("ControlBarPopupDescription.wnd:%s", ids[i]);
		GameWindow *child = TheWindowManager->winGetWindowFromId(root, TheNameKeyGenerator->nameToKey(id));
		if (!child)
		{
			continue;
		}
		GameFont *font = TheFontLibrary->getFont(i == 0 ? "Trebuchet MS" : "Arial", (Int)((i == 0 ? 14 : 10) * scale), i == 0);
		const Int x = i == 0 && image ? pad + s_cardIconWidth + (Int)(14 * scale) : pad;
		const Int textWidth = width - x - pad;
		DisplayString *measure = TheDisplayStringManager->newDisplayString();
		measure->setFont(font);
		const Int lineSpacing = (Int)((i == 0 ? 1 : 3) * scale);
		measure->setLineSpacing(lineSpacing);
		// Native soft wrapping retains its break space at the start of the next line.
		text[i] = wrapLocalTooltipText(text[i], measure, textWidth - 10);
		measure->setText(text[i]);
		Int tw, th;
		measure->getSize(&tw, &th);
		if (i == 1)
		{
			const Int footer = localMetricRows() == 0 ? 0 : (Int)((39 + 27 * (localMetricRows() - 1)) * scale);
			const Int available = __max(24, (Int)TheDisplay->getHeight() - pad * 3 - y - footer);
			std::wstring fitted(text[i].str());
			while (th + 6 > available && fitted.size() > 4)
			{
				const size_t space = fitted.rfind(L' ', fitted.size() - 2);
				fitted.erase(space != std::wstring::npos ? space : fitted.size() - 4);
				text[i] = UnicodeString((fitted + L"...").c_str());
				measure->setText(text[i]);
				measure->getSize(&tw, &th);
			}
		}
		TheDisplayStringManager->freeDisplayString(measure);
		const Int height = __max((Int)(18 * scale), th + 6);
		child->winSetFont(font);
		child->winClearStatus(WIN_STATUS_WRAP_CENTERED | WIN_STATUS_HOTKEY_TEXT);
		TextData *textData = (TextData *)child->winGetUserData();
		if (textData)
		{
			textData->text->setLineSpacing(lineSpacing);
			textData->centered = FALSE;
			textData->centeredVertically = FALSE;
			textData->leftMargin = 0;
			textData->topMargin = 0;
		}
		child->winSetEnabledTextColors(i == 0 ? 0xFFF3F2E8 : 0xFFD9DCCF, 0x00000000);
		child->winSetPosition(x, y);
		child->winSetSize(textWidth, height);
		child->winHide(text[i].isEmpty());
		GadgetStaticTextSetText(child, text[i]);
		if (!text[i].isEmpty())
		{
			y += height;
		}
		if (i == 0)
		{
			s_cardPurchaseTop = y + (Int)(4 * scale);
			Bool purchase = FALSE;
			for (size_t metric = 0; metric < s_cardMetrics.size(); ++metric)
			{
				purchase = purchase || localMetricInHeader(s_cardMetrics[metric].kind);
			}
			if (purchase)
			{
				y = s_cardPurchaseTop + (Int)(26 * scale);
			}
			y = __max(y, pad + s_cardIconHeight) + (Int)(12 * scale);
			s_cardHeaderBottom = y;
		}
	}
	if (localMetricRows() > 0)
	{
		y += (Int)(10 * scale);
		s_cardStatsTop = y;
		y += (Int)((29 + 27 * (localMetricRows() - 1)) * scale);
		s_cardStatsBottom = y;
	}
	const Int height = __min(y + pad, (Int)TheDisplay->getHeight() - pad * 2);
	Int ax, ay, aw, ah;
	anchor->winGetScreenPosition(&ax, &ay);
	anchor->winGetSize(&aw, &ah);
	Int x = ax, top = ay - height - (Int)(8 * scale);
	if (top < pad)
	{
		top = __min(ay + ah + pad, (Int)TheDisplay->getHeight() - height - pad);
		x = ax + aw + pad;
		if (x + width > (Int)TheDisplay->getWidth() - pad)
		{
			x = ax - width - pad;
		}
	}
	x = __max(pad, __min(x, (Int)TheDisplay->getWidth() - width - pad));
	root->winSetSize(width, height);
	root->winSetPosition(x, __max(pad, top));
	layout->hide(FALSE);
}


#endif
void ControlBarPopupDescriptionUpdateFunc( WindowLayout *layout, void *param )
{
	if(TheScriptEngine->isGameEnding())
		TheControlBar->hideBuildTooltipLayout();

	// Power changes do not mark the control bar dirty, so refresh the tooltip's build time.
	static UnsignedInt s_framesSinceRefresh = 0;
	if( ++s_framesSinceRefresh >= LOGICFRAMES_PER_SECOND )
	{
		s_framesSinceRefresh = 0;
		TheControlBar->repopulateBuildTooltipLayout();
	}

	if(theAnimateWindowManager && !TheControlBar->getShowBuildTooltipLayout() && !theAnimateWindowManager->isReversed())
		theAnimateWindowManager->reverseAnimateWindow();
	else if(!TheControlBar->getShowBuildTooltipLayout() && (!TheGlobalData->m_animateWindows || !useAnimation))
		TheControlBar->deleteBuildTooltipLayout();


	if ( useAnimation && theAnimateWindowManager && TheGlobalData->m_animateWindows)
	{
		Bool wasFinished = theAnimateWindowManager->isFinished();
		theAnimateWindowManager->update();
		if (theAnimateWindowManager->isFinished() && !wasFinished && theAnimateWindowManager->isReversed())
		{
			delete theAnimateWindowManager;
			theAnimateWindowManager = nullptr;
			TheControlBar->deleteBuildTooltipLayout();
		}
	}

}

// ---------------------------------------------------------------------------------------
void ControlBar::showBuildTooltipLayout( GameWindow *cmdButton )
{
#ifdef RTS_ZEROHOUR
		{
		showLocalTooltip(cmdButton, timeGetTime());
		return;
	}
#endif
	if (TheInGameUI->areTooltipsDisabled() 	|| TheScriptEngine->isGameEnding())
	{
		return;
	}

	Bool passedWaitTime = FALSE;
	static Bool isInitialized = FALSE;
	static UnsignedInt beginWaitTime;
	if(prevWindow == cmdButton)
	{
		m_showBuildToolTipLayout = TRUE;
		if(!isInitialized &&  beginWaitTime + cmdButton->getTooltipDelay() < timeGetTime())
		{
			//DEBUG_LOG(("%d beginwaittime, %d tooltipdelay, %dtimegettime", beginWaitTime, cmdButton->getTooltipDelay(), timeGetTime()));
			passedWaitTime = TRUE;
		}

		if(!passedWaitTime)
			return;
	}
	else if( !m_buildToolTipLayout->isHidden() )
	{
		if(useAnimation && TheGlobalData->m_animateWindows && !theAnimateWindowManager->isReversed())
			theAnimateWindowManager->reverseAnimateWindow();
		else if( useAnimation && TheGlobalData->m_animateWindows && theAnimateWindowManager->isReversed())
		{
			return;
		}
		else
		{
//			m_buildToolTipLayout->destroyWindows();
//			deleteInstance(m_buildToolTipLayout);
//			m_buildToolTipLayout = nullptr;
			m_buildToolTipLayout->hide(TRUE);
			prevWindow = nullptr;
		}
		return;
	}


	// will only get here the firsttime through the function through this window
	if(!passedWaitTime)
	{
		prevWindow = cmdButton;
		beginWaitTime = timeGetTime();
		isInitialized = FALSE;
		return;
	}
	isInitialized = TRUE;

	if(!cmdButton)
		return;
#ifdef RTS_ZEROHOUR
	const CommandButton *cameoCommand;
	const ThingTemplate *cameoThing;
	const UpgradeTemplate *cameoUpgrade;
	if (resolveLocalTooltip(cmdButton, cameoCommand, cameoThing, cameoUpgrade))
	{
		populateBuildTooltipLayout(nullptr, cmdButton);
		m_showBuildToolTipLayout = TRUE;
		return;
	}
#endif
	if(BitIsSet(cmdButton->winGetStyle(), GWS_PUSH_BUTTON))
	{
		const CommandButton *commandButton = (const CommandButton *)GadgetButtonGetData(cmdButton);

		if(!commandButton)
			return;

		// note that, in this branch, ENABLE_SOLO_PLAY is ***NEVER*** defined...
		// this is so that we have a multiplayer build that cannot possibly be hacked
		// to work as a solo game!
		if (TheGameLogic->isInReplayGame())
			return;

		if (TheInGameUI->isQuitMenuVisible())
			return;

		if (TheDisconnectMenu && TheDisconnectMenu->isScreenVisible())
			return;

		//	if (m_buildToolTipLayout)
		//	{
		//		m_buildToolTipLayout->destroyWindows();
		//		deleteInstance(m_buildToolTipLayout);
		//
		//	}

		m_showBuildToolTipLayout = TRUE;
		//	m_buildToolTipLayout = TheWindowManager->winCreateLayout( "ControlBarPopupDescription.wnd" );
		//	m_buildToolTipLayout->setUpdate(ControlBarPopupDescriptionUpdateFunc);

		populateBuildTooltipLayout(commandButton);
	}
	else
	{
		// we're a generic window
		if(!BitIsSet(cmdButton->winGetStyle(), GWS_USER_WINDOW) && !BitIsSet(cmdButton->winGetStyle(), GWS_STATIC_TEXT))
			return;
		populateBuildTooltipLayout(nullptr, cmdButton);
	}
	m_buildToolTipLayout->hide(FALSE);

	if (useAnimation && TheGlobalData->m_animateWindows)
	{
		theAnimateWindowManager = NEW AnimateWindowManager;
		theAnimateWindowManager->reset();
		theAnimateWindowManager->registerGameWindow( m_buildToolTipLayout->getFirstWindow(), WIN_ANIMATION_SLIDE_RIGHT_FAST, TRUE, 200 );
	}


}


// calcTimeToBuild() includes the player's energy penalty for units.
static UnicodeString formatBuildTimeForTooltip( Int buildFrames )
{
	UnicodeString result = UnicodeString::TheEmptyString;

	if( buildFrames <= 0 )
	{
		return result;
	}

	// Round to nearest, so a template built from a fractional BuildTime reads as the number
	// the modder typed rather than always the one above it. Integer math throughout, because
	// 1/30 is not exact in float and an exact 8 second build would otherwise come out as
	// 8.0000004. The live countdowns deliberately still ceil -- a running timer must not
	// show 0 while there is work left.
	const Int seconds = ( buildFrames + LOGICFRAMES_PER_SECOND / 2 ) / LOGICFRAMES_PER_SECOND;

	result.format( L"%d:%2.2d", seconds / 60, seconds % 60 );

	return result;
}

void ControlBar::repopulateBuildTooltipLayout()
{
	if(!prevWindow || !m_buildToolTipLayout)
		return;
#ifdef RTS_ZEROHOUR
		{
		if (!s_cardPopulated || m_buildToolTipLayout->isHidden() || !s_cardHover.ready(timeGetTime()))
		{
			return;
		}
		if (!BitIsSet(prevWindow->winGetStyle(), GWS_PUSH_BUTTON))
		{
			populateBuildTooltipLayout(nullptr, prevWindow);
			return;
		}
	}

	const CommandButton *cameoCommand;
	const ThingTemplate *cameoThing;
	const UpgradeTemplate *cameoUpgrade;
	if (resolveLocalTooltip(prevWindow, cameoCommand, cameoThing, cameoUpgrade))
	{
		populateBuildTooltipLayout(nullptr, prevWindow);
		return;
	}
#endif
	if(!BitIsSet(prevWindow->winGetStyle(), GWS_PUSH_BUTTON))
		return;
	const CommandButton *commandButton = (const CommandButton *)GadgetButtonGetData(prevWindow);
	populateBuildTooltipLayout(commandButton);
}

void ControlBar::populateBuildTooltipLayout( const CommandButton *commandButton, GameWindow *tooltipWin)
{
	if(!m_buildToolTipLayout)
		return;

	Player *player = ThePlayerList->getLocalPlayer();
#ifdef RTS_ZEROHOUR
	s_cardMetrics.clear();
#endif
	UnicodeString name, cost, descrip;
	// TheSuperHackers @feature Build time and power draw shown alongside the cost.
	UnicodeString buildTimeText;
	UnicodeString powerText;
	UnicodeString requiresFormat = UnicodeString::TheEmptyString, requiresList;
	Bool firstRequirement = true;
	const ProductionPrerequisite *prereq;
	Bool fireScienceButton = false;
	UnsignedInt costToBuild = 0;
	Bool isUseSpecialpowerButtonWithCost = false;
	// the characters of the name that spell its key
	Int keyFirst = 0, keyCount = 0;



	if(commandButton)
	{
		const ThingTemplate *thingTemplate = commandButton->getThingTemplate();
		const UpgradeTemplate *upgradeTemplate = commandButton->getUpgradeTemplate();

		ScienceType	st = SCIENCE_INVALID;
		if( commandButton->getCommandType() != GUI_COMMAND_PLAYER_UPGRADE &&
				commandButton->getCommandType() != GUI_COMMAND_OBJECT_UPGRADE )
		{
			if( commandButton->getScienceVec().size() > 1 )
			{
				for(size_t j = 0; j < commandButton->getScienceVec().size(); ++j)
				{
					st = commandButton->getScienceVec()[ j ];

					if( commandButton->getCommandType() != GUI_COMMAND_PURCHASE_SCIENCE )
					{
						if( !player->hasScience( st ) && j > 0 )
						{
							//If we're not looking at a command button that purchases a science, then
							//it means we are looking at a command button that can USE the science. This
							//means we want to get the description for the previous science -- the one
							//we can use, not purchase!
							st = commandButton->getScienceVec()[ j - 1 ];
						}

						//Now that we got the science for the button that executes the science, we need
						//to generate a simpler help text!
						fireScienceButton = TRUE;

						break;
					}
					else if( !player->hasScience( st ) )
					{
						//Purchase science case. The first science we run into that we don't have, that's the
						//one we'll want to show!
						break;
					}
				}
			}
			else if(commandButton->getScienceVec().size() == 1 )
			{
				st = commandButton->getScienceVec()[ 0 ];
				if( commandButton->getCommandType() != GUI_COMMAND_PURCHASE_SCIENCE )
				{
					//Now that we got the science for the button that executes the science, we need
					//to generate a simpler help text!
					fireScienceButton = TRUE;
				}
			}
		}

		if( commandButton->getDescriptionLabel().isNotEmpty() )
		{
			descrip = TheGameText->fetch(commandButton->getDescriptionLabel());

			Drawable *draw = TheInGameUI->getFirstSelectedDrawable();
			Object *selectedObject = draw ? draw->getObject() : nullptr;

			//For Specialpowers with cost, add text to the tooltip
			if (commandButton->getCommandType() == GUI_COMMAND_SPECIAL_POWER ||
				commandButton->getCommandType() == GUI_COMMAND_SPECIAL_POWER_CONSTRUCT ||
				commandButton->getCommandType() == GUI_COMMAND_SPECIAL_POWER_CONSTRUCT_FROM_SHORTCUT ||
				commandButton->getCommandType() == GUI_COMMAND_SPECIAL_POWER_FROM_SHORTCUT) {
				const SpecialPowerTemplate* spt = commandButton->getSpecialPowerTemplate();
				if (spt != nullptr && spt->getCost() > 0) {
					isUseSpecialpowerButtonWithCost = true;

					costToBuild = spt->getCost();
					cost.format(TheGameText->fetch("TOOLTIP:Cost"), costToBuild);

					if (player->getMoney()->countMoney() < costToBuild) {
						descrip.concat(L"\n\n");
						descrip.concat(TheGameText->fetch("TOOLTIP:TooltipNotEnoughMoneyToBuild"));
					}
				}
			}

			if( selectedObject )
			{
				//Special case: Append status of overcharge on China power plant.
				if( commandButton->getCommandType() == GUI_COMMAND_TOGGLE_OVERCHARGE )
				{
					{
						OverchargeBehaviorInterface *obi;
						for( BehaviorModule **bmi = selectedObject->getBehaviorModules(); *bmi; ++bmi )
						{
							obi = (*bmi)->getOverchargeBehaviorInterface();
							if( obi )
							{
								descrip.concat( L"\n" );
								if( obi->isOverchargeActive() )
									descrip.concat( TheGameText->fetch( "TOOLTIP:TooltipNukeReactorOverChargeIsOn" ) );
								else
									descrip.concat( TheGameText->fetch( "TOOLTIP:TooltipNukeReactorOverChargeIsOff" ) );
							}
						}
					}
				}
				//Special case: When building units & buildings, the CanMakeType determines reasons for not being able to buy stuff.
				else if( thingTemplate )
				{
					CanMakeType makeType = TheBuildAssistant->canMakeUnit( selectedObject, commandButton->getThingTemplate() );
					switch( makeType )
					{
						case CANMAKE_NO_MONEY:
							descrip.concat( L"\n\n" );
							descrip.concat( TheGameText->fetch( "TOOLTIP:TooltipNotEnoughMoneyToBuild" ) );
							break;
						case CANMAKE_QUEUE_FULL:
							descrip.concat( L"\n\n" );
							descrip.concat( TheGameText->fetch( "TOOLTIP:TooltipCannotPurchaseBecauseQueueFull" ) );
							break;
						case CANMAKE_PARKING_PLACES_FULL:
							descrip.concat( L"\n\n" );
							descrip.concat( TheGameText->fetch( "TOOLTIP:TooltipCannotBuildUnitBecauseParkingFull" ) );
							break;
						case CANMAKE_MAXED_OUT_FOR_PLAYER:
							descrip.concat( L"\n\n" );
							if ( thingTemplate->isKindOf( KINDOF_STRUCTURE ) )
							{
								bool exists;
								UnicodeString text = TheGameText->fetch("TOOLTIP:TooltipCannotBuildBuildingBecauseMaximumNumber", &exists);
								if (!exists)
								{
									// TheSuperHackers @info The prior string does not exist in Generals.
									text = TheGameText->fetch("TOOLTIP:TooltipCannotBuildUnitBecauseMaximumNumber");
								}
								descrip.concat(text);
							}
							else
							{
								descrip.concat( TheGameText->fetch( "TOOLTIP:TooltipCannotBuildUnitBecauseMaximumNumber" ) );
							}
							break;
						//case CANMAKE_NO_PREREQ:
						//	descrip.concat( L"\n\n" );
						//	descrip.concat( TheGameText->fetch( "TOOLTIP:TooltipCannotBuildDueToPrerequisites" ) );
						//	break;
					}
				}

				//Special case: When building upgrades
				else if( upgradeTemplate && !player->hasUpgradeInProduction( upgradeTemplate ) )
				{
					if( commandButton->getCommandType() == GUI_COMMAND_PLAYER_UPGRADE ||
						  commandButton->getCommandType() == GUI_COMMAND_OBJECT_UPGRADE )
					{
						ProductionUpdateInterface *pui = selectedObject->getProductionUpdateInterface();
						if( pui && pui->getProductionCount() == MAX_BUILD_QUEUE_BUTTONS )
						{
							descrip.concat( L"\n\n" );
							descrip.concat( TheGameText->fetch( "TOOLTIP:TooltipCannotPurchaseBecauseQueueFull" ) );
						}
						else if( !TheUpgradeCenter->canAffordUpgrade( ThePlayerList->getLocalPlayer(), upgradeTemplate, FALSE ) )
						{
							descrip.concat( L"\n\n" );
							descrip.concat( TheGameText->fetch( "TOOLTIP:TooltipNotEnoughMoneyToBuild" ) );
						}
					}
				}

			}

		}

		name = TheHotKeyManager->getButtonLabel(commandButton->getName(), commandButton->getTextLabel());

		// grid hotkeys key a bar slot by its place, so mark the key the slot really holds
		if( TheGlobalData->m_gridHotkeysEnabled )
		{
			for( Int i = 0; i < MAX_COMMANDS_PER_SET; ++i )
			{
				if( m_commandWindows[ i ] && GadgetButtonGetData( m_commandWindows[ i ] ) == commandButton )
				{
					name = HotKeyManager::markLabel( TheGameText->fetch( commandButton->getTextLabel() ),
							TheHotKeyManager->getHotKeyForWindow( m_commandWindows[ i ] ) );
					break;
				}
			}
		}

#if RTS_ZEROHOUR
		if( commandButton->getName().compareNoCase( "NonCommand_IdleWorker" ) == 0 )
		{
			name = HotkeysMenuAddKey( name, GameMessage::MSG_META_SELECT_NEXT_IDLE_WORKER, &keyFirst, &keyCount );
		}
#endif

		if( thingTemplate && commandButton->getCommandType() != GUI_COMMAND_PURCHASE_SCIENCE )
		{
			//We are either looking at building a unit or a structure that may or may not have any
			//prerequisites.

			//Format the cost only when we have to pay for it.
			costToBuild = thingTemplate->calcCostToBuild( player );
			if( costToBuild > 0 )
			{
				cost.format( L"$%d", costToBuild );
			}

			// TheSuperHackers @feature calcTimeToBuild folds in the current energy penalty,
			// so this tracks the player's power state as it changes.
			buildTimeText = formatBuildTimeForTooltip( thingTemplate->calcTimeToBuild( player ) );

			// EnergyProduction is already signed, so consumers print as -5 and reactors as +8
			if( thingTemplate->getEnergyProduction() != 0 )
				powerText.format( L"%+d", thingTemplate->getEnergyProduction() );

			// ask each prerequisite to give us a list of the non satisfied prerequisites
			for( Int i=0; i<thingTemplate->getPrereqCount(); i++ )
			{
				prereq = thingTemplate->getNthPrereq(i);
				requiresList = prereq->getRequiresList(player);

				if( requiresList != UnicodeString::TheEmptyString )
				{
					// make sure to put in 'returns' to space things correctly
					if (firstRequirement)
						firstRequirement = false;
					else
						requiresFormat.concat(L", ");
				}
				requiresFormat.concat(requiresList);
			}
			if( !requiresFormat.isEmpty() )
			{
				UnicodeString requireFormat = TheGameText->fetch("CONTROLBAR:Requirements");
				requiresFormat.format(requireFormat.str(), requiresFormat.str());
				if(!descrip.isEmpty())
					descrip.concat(L"\n");
				descrip.concat(requiresFormat);

			}
		}
		else if( upgradeTemplate )
		{
			//We are looking at an upgrade purchase icon. Maybe we already purchased it?

			Bool hasUpgradeAlready = player->hasUpgradeComplete( upgradeTemplate );
			Bool hasConflictingUpgrade = FALSE;
			Bool missingScience = FALSE;
			Bool playerUpgradeButton = commandButton->getCommandType() == GUI_COMMAND_PLAYER_UPGRADE;
			Bool objectUpgradeButton = commandButton->getCommandType() == GUI_COMMAND_OBJECT_UPGRADE;

			if( !hasUpgradeAlready )
			{
				//Check if the first selected object has the specified upgrade.
				Drawable *draw = TheInGameUI->getFirstSelectedDrawable();
				if( draw )
				{
					Object *object = draw->getObject();
					if( object )
					{
						hasUpgradeAlready = object->hasUpgrade( upgradeTemplate );
						if( objectUpgradeButton )
						{
							hasConflictingUpgrade = !object->affectedByUpgrade( upgradeTemplate );
						}
					}
				}
			}
			if( hasConflictingUpgrade && !hasUpgradeAlready )
			{
				if( commandButton->getConflictingLabel().isNotEmpty() )
				{
					descrip = TheGameText->fetch( commandButton->getConflictingLabel() );
				}
				else
				{
					descrip = TheGameText->fetch( "TOOLTIP:HasConflictingUpgradeDefault" );
				}
			}
			else if( hasUpgradeAlready && ( playerUpgradeButton || objectUpgradeButton ) )
			{
				//See if we can fetch the "already upgraded" text for this upgrade. If not.... use the default "fill me in".
				if( commandButton->getPurchasedLabel().isNotEmpty() )
				{
					descrip = TheGameText->fetch( commandButton->getPurchasedLabel() );
				}
				else
				{
					descrip = TheGameText->fetch( "TOOLTIP:AlreadyUpgradedDefault" );
				}
			}
#ifdef RTS_ZEROHOUR
			if (hasUpgradeAlready && (playerUpgradeButton || objectUpgradeButton))
			{
				descrip = TheGameText->fetch(commandButton->getDescriptionLabel());
				descrip.concat(L"\n\nResearched");
			}
			else
#endif
			if( !hasUpgradeAlready )
			{

				//Do we have a prerequisite science?
				for( size_t i = 0; i < commandButton->getScienceVec().size(); i++ )
				{
					ScienceType st = commandButton->getScienceVec()[ i ];
					if( !player->hasScience( st ) )
					{
						missingScience = TRUE;
						break;
					}
				}

				//Determine the cost of the upgrade.
				costToBuild = upgradeTemplate->calcCostToBuild( player );
				if( costToBuild > 0 )
				{
					cost.format( L"$%d", costToBuild );
				}

				// TheSuperHackers @feature Upgrades carry no energy penalty in the engine, so
				// unlike units this time does not change with the player's power state.
				buildTimeText = formatBuildTimeForTooltip( upgradeTemplate->calcTimeToBuild( player ) );

				if( missingScience )
				{
					if( !descrip.isEmpty() )
						descrip.concat(L"\n");
					requiresFormat.format( TheGameText->fetch( "CONTROLBAR:Requirements" ).str(), TheGameText->fetch( "CONTROLBAR:GeneralsPromotion" ).str() );
					descrip.concat( requiresFormat );
				}
			}
		}
		else if( st != SCIENCE_INVALID && !fireScienceButton )
		{
			TheScienceStore->getNameAndDescription(st, name, descrip);

			// Do not override cost when special power has cost
			if (!isUseSpecialpowerButtonWithCost) {
				costToBuild = TheScienceStore->getSciencePurchaseCost(st);
				if (costToBuild > 0)
				{
					cost.format(TheGameText->fetch("TOOLTIP:ScienceCost"), costToBuild);
				}
			}

			// ask each prerequisite to give us a list of the non satisfied prerequisites
			if( thingTemplate )
			{
				for( Int i=0; i<thingTemplate->getPrereqCount(); i++ )
				{
					prereq = thingTemplate->getNthPrereq(i);
					requiresList = prereq->getRequiresList(player);

					if( requiresList != UnicodeString::TheEmptyString )
					{
						// make sure to put in 'returns' to space things correctly
						if (firstRequirement)
							firstRequirement = false;
						else
							requiresFormat.concat(L", ");
					}
					requiresFormat.concat(requiresList);
				}
				if( !requiresFormat.isEmpty() )
				{
					UnicodeString requireFormat = TheGameText->fetch("CONTROLBAR:Requirements");
					requiresFormat.format(requireFormat.str(), requiresFormat.str());
					if(!descrip.isEmpty())
						descrip.concat(L"\n");
					descrip.concat(requiresFormat);
				}
			}

		}
	}
	else if(tooltipWin)
	{
#ifdef RTS_ZEROHOUR
		const CommandButton *cameoCommand;
		const ThingTemplate *cameoThing;
		const UpgradeTemplate *cameoUpgrade;
		if (resolveLocalTooltip(tooltipWin, cameoCommand, cameoThing, cameoUpgrade))
		{
			const Image *image = nullptr;
			UnicodeString status;
			if (cameoCommand)
			{
				name = TheGameText->fetch(cameoCommand->getTextLabel());
				if (cameoCommand->getDescriptionLabel().isNotEmpty())
				{
					descrip = TheGameText->fetch(cameoCommand->getDescriptionLabel());
				}
			}
			if (cameoThing)
			{
				name = cameoThing->getDisplayName();
				image = cameoThing->getSelectedPortraitImage();
				status = UnicodeString::TheEmptyString;
				collectLocalTooltipMetrics(cameoCommand, cameoThing, nullptr, player, nullptr, FALSE);
			}
			if (cameoUpgrade)
			{
				image = cameoUpgrade->getButtonImage();
				if (name.isEmpty())
				{
					name = TheGameText->fetch(cameoUpgrade->getDisplayNameLabel());
				}
				Drawable *focused = m_currentSelectedDrawable;
				Object *object = focused ? focused->getObject() : nullptr;
				const Bool researched = object && (object->hasUpgrade(cameoUpgrade) || object->getControllingPlayer()->hasUpgradeComplete(cameoUpgrade));
				status = researched ? UnicodeString(L"Researched") : UnicodeString::TheEmptyString;
				collectLocalTooltipMetrics(cameoCommand, nullptr, cameoUpgrade,
					object ? object->getControllingPlayer() : player, object, !researched);

			}
			layoutLocalTooltip(m_buildToolTipLayout, tooltipWin, image, name, status, descrip);
			return;
		}
#endif

		if( tooltipWin == TheWindowManager->winGetWindowFromId(nullptr, TheNameKeyGenerator->nameToKey("ControlBar.wnd:MoneyDisplay")))
		{
			name = TheGameText->fetch("CONTROLBAR:Money");
			descrip = TheGameText->fetch("CONTROLBAR:MoneyDescription");
		}
		else if(tooltipWin == TheWindowManager->winGetWindowFromId(nullptr, TheNameKeyGenerator->nameToKey("ControlBar.wnd:PowerWindow")) )
		{
			name = TheGameText->fetch("CONTROLBAR:Power");
			descrip = TheGameText->fetch("CONTROLBAR:PowerDescription");

#if defined(GENONLINE)
			Player *playerToDisplay = nullptr;
			if(TheControlBar->isObserverControlBarOn())
				playerToDisplay = TheControlBar->getObserverLookAtPlayer();
			else
				playerToDisplay = ThePlayerList->getLocalPlayer();
#else
			Player* playerToDisplay = getCurrentlyViewedPlayer();
#endif

			if( playerToDisplay && playerToDisplay->getEnergy() )
			{
				Energy *energy = playerToDisplay->getEnergy();
				descrip.format(descrip, energy->getProduction(), energy->getConsumption());
			}
			else
			{
				descrip.format(descrip, 0, 0);
			}
		}
		else if(tooltipWin == TheWindowManager->winGetWindowFromId(nullptr, TheNameKeyGenerator->nameToKey("ControlBar.wnd:GeneralsExp")) )
		{
			name = TheGameText->fetch("CONTROLBAR:GeneralsExp");
			descrip = TheGameText->fetch("CONTROLBAR:GeneralsExpDescription");
		}
		else
		{
			DEBUG_CRASH(("ControlBar::populateBuildTooltipLayout We attempted to call the popup tooltip on a game window that has yet to be hand coded in as this fuction was/is designed for only buttons but has been hacked to work with GameWindows."));
			return;
		}

#ifdef RTS_ZEROHOUR
				{
			layoutLocalTooltip(m_buildToolTipLayout, tooltipWin, nullptr, name, UnicodeString::TheEmptyString, descrip);
			return;
		}
#endif

	}
#ifdef RTS_ZEROHOUR
	if (prevWindow && commandButton)
	{
		Drawable *focused = m_currentSelectedDrawable;
		Object *source = focused ? focused->getObject() : nullptr;
		if (!source)
		{
			focused = TheInGameUI->getFirstSelectedDrawable();
			source = focused ? focused->getObject() : nullptr;
		}
		collectLocalTooltipMetrics(commandButton, commandButton->getThingTemplate(),
			commandButton->getUpgradeTemplate(), player, source, !cost.isEmpty());
		name = TheGameText->fetch(commandButton->getTextLabel());
		prepareLocalTooltipText(commandButton, source, name, descrip);
		layoutLocalTooltip(m_buildToolTipLayout, prevWindow, commandButton->getButtonImage(), name,
			UnicodeString::TheEmptyString, descrip);
		return;
	}
#endif
	GameWindow *win = TheWindowManager->winGetWindowFromId(m_buildToolTipLayout->getFirstWindow(), TheNameKeyGenerator->nameToKey("ControlBarPopupDescription.wnd:StaticTextName"));
	if(win)
	{
		GadgetStaticTextSetText(win, name);
		( (TextData *)win->winGetUserData() )->text->setHighlight( keyFirst, keyCount, TheGlobalData->m_hotKeyTextColor );
	}

	win = TheWindowManager->winGetWindowFromId(m_buildToolTipLayout->getFirstWindow(), TheNameKeyGenerator->nameToKey("ControlBarPopupDescription.wnd:StaticTextCost"));
	if(win)
	{
		// Glyph fields stay on the cost line because the description window sits directly beneath it
		UnicodeString costLine = cost;
		if( !buildTimeText.isEmpty() )
		{
			if( !costLine.isEmpty() )
				costLine.concat( L"   " );
			costLine.concat( (WideChar)0x231A );	// WATCH
			costLine.concat( buildTimeText );
		}

		if( !powerText.isEmpty() )
		{
			if( !costLine.isEmpty() )
				costLine.concat( L"   " );
			costLine.concat( (WideChar)0x26A1 );	// HIGH VOLTAGE SIGN
			costLine.concat( powerText );
		}

		if( !costLine.isEmpty() )
		{
			win->winHide( FALSE );
			GadgetStaticTextSetText(win, costLine);
		}
		else
		{
			win->winHide( TRUE );
		}
	}

	win = TheWindowManager->winGetWindowFromId(m_buildToolTipLayout->getFirstWindow(), TheNameKeyGenerator->nameToKey("ControlBarPopupDescription.wnd:StaticTextDescription"));
	if(win)
	{

		static NameKeyType winNamekey	= TheNameKeyGenerator->nameToKey( "ControlBar.wnd:BackgroundMarker" );
		static ICoord2D lastOffset = { 0, 0 };

		ICoord2D size, newSize, pos;
		Int diffSize;

		DisplayString *tempDString = TheDisplayStringManager->newDisplayString();
		win->winGetSize(&size.x, &size.y);
		tempDString->setFont(win->winGetFont());
		tempDString->setWordWrap(size.x - 10);
		tempDString->setText(descrip);
		tempDString->getSize(&newSize.x, &newSize.y);
		TheDisplayStringManager->freeDisplayString(tempDString);
		tempDString = nullptr;
		diffSize = newSize.y - size.y;
 		GameWindow *parent = m_buildToolTipLayout->getFirstWindow();
 		if(!parent)
 			return;

 		parent->winGetSize(&size.x, &size.y);
 		if(size.y + diffSize < 102) {
			diffSize = 102 - size.y;
		}

		parent->winSetSize(size.x, size.y + diffSize);
 		parent->winGetPosition(&pos.x, &pos.y);
//		if(size.y + diffSize < 102)
//		{
//
//			parent->winSetPosition(pos.x, pos.y -  (102 - (newSize.y + size.y + diffSize) ));
//		}
//		else

//		heightChange = controlBarPos.y - m_defaultControlBarPosition.y;

		GameWindow *marker =  TheWindowManager->winGetWindowFromId(nullptr,winNamekey);
		static ICoord2D basePos;
		if(!marker)
		{
			return;
		}
		getBackgroundMarkerPos(&basePos.x, &basePos.y);
		ICoord2D curPos, offset;
		marker->winGetScreenPosition(&curPos.x,&curPos.y);

		offset.x = curPos.x - basePos.x;
		offset.y = curPos.y - basePos.y;

		parent->winSetPosition(pos.x, (pos.y - diffSize) + (offset.y - lastOffset.y));

		lastOffset.x = offset.x;
		lastOffset.y = offset.y;

		win->winGetSize(&size.x, &size.y);
 		win->winSetSize(size.x, size.y + diffSize);

		GadgetStaticTextSetText(win, descrip);
	}
	m_buildToolTipLayout->hide(FALSE);
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void ControlBar::hideBuildTooltipLayout()
{
	if(theAnimateWindowManager && theAnimateWindowManager->isReversed())
		return;
	if(useAnimation && theAnimateWindowManager && TheGlobalData->m_animateWindows)
		theAnimateWindowManager->reverseAnimateWindow();
	else
		deleteBuildTooltipLayout();

}

void ControlBar::deleteBuildTooltipLayout()
{
#ifdef RTS_ZEROHOUR
	s_cardHover.clear();
	s_cardPopulated = FALSE;
	s_cardImage = nullptr;
#endif
	m_showBuildToolTipLayout = FALSE;
	prevWindow= nullptr;
	if (m_buildToolTipLayout)
	{
		m_buildToolTipLayout->hide(TRUE);
	}
//	if(!m_buildToolTipLayout)
//		return;
//
//	m_buildToolTipLayout->destroyWindows();
//	deleteInstance(m_buildToolTipLayout);
//	m_buildToolTipLayout = nullptr;

	delete theAnimateWindowManager;
	theAnimateWindowManager = nullptr;

}
