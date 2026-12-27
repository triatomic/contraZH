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

// FILE: GUIUtil.cpp //////////////////////////////////////////////////////
// Author: Matthew D. Campbell, Sept 2002

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameNetwork/GUIUtil.h"
#include "GameNetwork/NetworkDefs.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/MapUtil.h"
#include "Common/NameKeyGenerator.h"

#include "Common/MultiplayerSettings.h"
#include "GameClient/GadgetListBox.h"
#include "GameClient/GadgetComboBox.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GadgetCheckBox.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GadgetCheckBox.h"
#include "GameClient/GameText.h"
#include "GameLogic/GameLogic.h" // SUPERWEAPON_RESTRICT_COUNT
#include "GameNetwork/GameInfo.h"
#include "Common/PlayerTemplate.h"
#include "GameNetwork/LANAPICallbacks.h" // for acceptTrueColor, etc
#include "GameClient/ChallengeGenerals.h"


// -----------------------------------------------------------------------------

static Bool winInitialized = FALSE;

void EnableSlotListUpdates( Bool val )
{
	winInitialized = val;
}

Bool AreSlotListUpdatesEnabled()
{
	return winInitialized;
}

// -----------------------------------------------------------------------------

void EnableAcceptControls(Bool Enabled, GameInfo *myGame, GameWindow *comboPlayer[],
										GameWindow *comboColor[], GameWindow *comboPlayerTemplate[],
										GameWindow *comboTeam[], GameWindow *buttonAccept[], GameWindow *buttonStart,
										GameWindow *buttonMapStartPosition[], Int slotNum)
{
#if defined(GENONLINE)
	// GenOnline @bugfix arcticdolphin 15/12/2026 A click after the player left the LAN game has no game or seat to read.
	if (myGame == nullptr)
		return;
#endif
	if(slotNum == -1 || slotNum >= MAX_SLOTS )
		slotNum = myGame->getLocalSlotNum();
#if defined(GENONLINE)
	if (slotNum < 0 || slotNum >= MAX_SLOTS || myGame->getConstSlot(slotNum) == nullptr)
		return;
#endif

	Bool isObserver = myGame->getConstSlot(slotNum)->getPlayerTemplate() == PLAYERTEMPLATE_OBSERVER;

	if( !myGame->amIHost() && (buttonStart != nullptr) )
		buttonStart->winEnable(Enabled);
	if(comboColor[slotNum])
	{
		if (isObserver)
		{
			GadgetComboBoxHideList(comboColor[slotNum]);
		}
		comboColor[slotNum]->winEnable(Enabled && !isObserver);
	}
	if(comboPlayerTemplate[slotNum])
		comboPlayerTemplate[slotNum]->winEnable(Enabled);
	if(comboTeam[slotNum])
	{
		if (isObserver)
		{
			GadgetComboBoxHideList(comboTeam[slotNum]);
		}
		comboTeam[slotNum]->winEnable(Enabled && !isObserver);
	}

	Bool canChooseStartSpot = FALSE;
	if (!isObserver)
		canChooseStartSpot = TRUE;
#if defined(GENONLINE)
	for (Int i=0; i<myGame->getSlotCount() && !canChooseStartSpot && myGame->amIHost(); ++i)
#else
	for (Int i=0; i<MAX_SLOTS && !canChooseStartSpot && myGame->amIHost(); ++i)
#endif
	{
		if (myGame->getConstSlot(i) && myGame->getConstSlot(i)->isAI())
			canChooseStartSpot = TRUE;
	}

	if (slotNum == myGame->getLocalSlotNum())
	{
		if (myGame->getConstSlot(myGame->getLocalSlotNum())->hasMap())
		{
#if defined(GENONLINE)
			for (Int i=0; i<myGame->getSlotCount(); ++i)
#else
			for (Int i=0; i<MAX_SLOTS; ++i)
#endif
			{
				if (buttonMapStartPosition[i])
				{
					buttonMapStartPosition[i]->winEnable(Enabled && canChooseStartSpot);
				}
			}
		}
		else
		{
#if defined(GENONLINE)
			for (Int i=0; i<myGame->getSlotCount(); ++i)
#else
			for (Int i=0; i<MAX_SLOTS; ++i)
#endif
			{
				if (buttonMapStartPosition[i])
					buttonMapStartPosition[i]->winEnable(FALSE);
			}
		}
	}
}

// -----------------------------------------------------------------------------

void ShowUnderlyingGUIElements( Bool show, const char *layoutFilename, const char *parentName,
															 const char **gadgetsToHide, const char **perPlayerGadgetsToHide )
{
	AsciiString parentNameStr;
	parentNameStr.format("%s:%s", layoutFilename, parentName);
	NameKeyType parentID = NAMEKEY(parentNameStr);
	GameWindow *parent = TheWindowManager->winGetWindowFromId( nullptr, parentID );
	if (!parent)
	{
		DEBUG_CRASH(("Window %s not found", parentNameStr.str()));
		return;
	}

	// hide some GUI elements of the screen underneath
	GameWindow *win;

	Int player;
	const char **text;

	text = gadgetsToHide;
	while (*text)
	{
		AsciiString gadgetName;
		gadgetName.format("%s:%s", layoutFilename, *text);
		win	= TheWindowManager->winGetWindowFromId( parent, NAMEKEY(gadgetName) );
		//DEBUG_ASSERTCRASH(win, ("Cannot find %s to show/hide it", gadgetName.str()));
		if (win)
		{
			win->winHide( !show );
		}
		++text;
	}

	text = perPlayerGadgetsToHide;
	while (*text)
	{
		for (player = 0; player < MAX_SLOTS; ++player)
		{
			AsciiString gadgetName;
			gadgetName.format("%s:%s%d", layoutFilename, *text, player);
			win	= TheWindowManager->winGetWindowFromId( parent, NAMEKEY(gadgetName) );
			//DEBUG_ASSERTCRASH(win, ("Cannot find %s to show/hide it", gadgetName.str()));
			if (win)
			{
				win->winHide( !show );
			}
		}
		++text;
	}
}

// -----------------------------------------------------------------------------

void PopulateColorComboBox(Int comboBox, GameWindow *comboArray[], GameInfo *myGame, Bool isObserver)
{
#if defined(GENONLINE)
	// GenOnline @feature arcticdolphin 28/11/2026 The colours past the retail eight belong to 12 slot games, where every player can pick any of them.
	Int numColors = GenOnlineIsWideSlotCount(GenOnlineOfferedSlotCount(myGame)) ? TheMultiplayerSettings->getNumColors() : GenOnlineColorCount(myGame);
#else
	Int numColors = TheMultiplayerSettings->getNumColors();
#endif
	UnicodeString colorName;
	std::vector<bool> availableColors;

	Int i = 0;
	for (; i < numColors; i++)
		availableColors.push_back(true);

#if defined(GENONLINE)
	for (i = 0; i < myGame->getSlotCount(); i++)
#else
	for (i = 0; i < MAX_SLOTS; i++)
#endif
	{
		GameSlot *slot = myGame->getSlot(i);
		if( slot && (i != comboBox) && (slot->getColor() >= 0 )&& (slot->getColor() < numColors))
		{
			DEBUG_ASSERTCRASH(slot->getColor() >= 0,("We've tried to access array %d and that ain't good",slot->getColor()));
			availableColors[slot->getColor()] = false;
		}
	}

	Bool wasObserver = (GadgetComboBoxGetLength(comboArray[comboBox]) == 1);
	GadgetComboBoxReset(comboArray[comboBox]);

	MultiplayerColorDefinition *def = TheMultiplayerSettings->getColor(PLAYERTEMPLATE_RANDOM);
	Int newIndex = GadgetComboBoxAddEntry(comboArray[comboBox],
		(isObserver)?TheGameText->fetch("GUI:None"):TheGameText->fetch("GUI:???"), def->getColor());
	GadgetComboBoxSetItemData(comboArray[comboBox], newIndex, (void *)-1);

	if (isObserver)
	{
		GadgetComboBoxSetSelectedPos(comboArray[comboBox], 0);
		return;
	}

	for (Int c=0; c<numColors; ++c)
	{
		def = TheMultiplayerSettings->getColor(c);
		if (!def || availableColors[c] == false)
			continue;

#if defined(GENONLINE)
		bool bFoundColorName = false;
		colorName = TheGameText->fetch(def->getTooltipName().str(), &bFoundColorName);

		if (!bFoundColorName) // use raw instead
		{
			// A colour name missing from the game text shows the part of its key after the colon.
			const char *rawName = strchr(def->getTooltipName().str(), ':');
			colorName.format(L"%hs", rawName != nullptr ? rawName + 1 : def->getTooltipName().str());
		}
#else
		colorName = TheGameText->fetch(def->getTooltipName().str());
#endif
		newIndex = GadgetComboBoxAddEntry(comboArray[comboBox], colorName, def->getColor());
		GadgetComboBoxSetItemData(comboArray[comboBox], newIndex, (void *)c);
	}
	if (wasObserver)
		GadgetComboBoxSetSelectedPos(comboArray[comboBox], 0);
}

// -----------------------------------------------------------------------------

// Same gates as the random pick in GameLogic.cpp and the preference load in UserPreferences.cpp
static Bool isSelectablePlayerTemplate(const PlayerTemplate *fac, const GameInfo *myGame)
{
	if (!fac)
	{
		return FALSE;
	}

	if (fac->getStartingBuilding().isEmpty())
	{
		return FALSE;
	}

	if ( myGame->oldFactionsOnly() && !fac->isOldFaction() )
	{
		return FALSE;
	}

	// @todo: unlock these when something rad happens
	Bool disallowLockedGenerals = TRUE;
	const GeneralPersona *general = TheChallengeGenerals->getGeneralByTemplateName(fac->getName());
	Bool startsLocked = general ? !general->isStartingEnabled() : FALSE;
	if (disallowLockedGenerals && startsLocked)
	{
		return FALSE;
	}

	return TRUE;
}

void PopulatePlayerTemplateComboBox(Int comboBox, GameWindow *comboArray[], GameInfo *myGame, Bool allowObservers)
{
	Int numPlayerTemplates = ThePlayerTemplateStore->getPlayerTemplateCount();
	UnicodeString playerTemplateName;

	GadgetComboBoxReset(comboArray[comboBox]);

	MultiplayerColorDefinition *def = TheMultiplayerSettings->getColor(PLAYERTEMPLATE_RANDOM);
	Int newIndex = GadgetComboBoxAddEntry(comboArray[comboBox], TheGameText->fetch("GUI:Random"), def->getColor());
	GadgetComboBoxSetItemData(comboArray[comboBox], newIndex, (void *)PLAYERTEMPLATE_RANDOM);

	std::set<AsciiString> seenSides;
	std::set<AsciiString> selectableBaseSides;

	for (Int c=0; c<numPlayerTemplates; ++c)
	{
		const PlayerTemplate *fac = ThePlayerTemplateStore->getNthPlayerTemplate(c);
		if (isSelectablePlayerTemplate(fac, myGame))
		{
			selectableBaseSides.insert(fac->getBaseSide());
		}
	}

	const Int baseSideCount = GetRandomBaseSideCount();
	for (Int n = 0; n < baseSideCount; ++n)
	{
		if (selectableBaseSides.find(GetRandomBaseSide(n)) == selectableBaseSides.end())
		{
			continue;
		}

		Int randomSide = PLAYERTEMPLATE_RANDOM_SIDE_FIRST - n;
		newIndex = GadgetComboBoxAddEntry(comboArray[comboBox], GetRandomPlayerTemplateDisplayName(randomSide), def->getColor());
		GadgetComboBoxSetItemData(comboArray[comboBox], newIndex, (void *)randomSide);
	}

	for (Int c=0; c<numPlayerTemplates; ++c)
	{
		const PlayerTemplate *fac = ThePlayerTemplateStore->getNthPlayerTemplate(c);
		if (!isSelectablePlayerTemplate(fac, myGame))
		{
			continue;
		}


		AsciiString side;
		side.format("SIDE:%s", fac->getSide().str());
		if (seenSides.find(side) != seenSides.end())
			continue;

		seenSides.insert(side);

		newIndex = GadgetComboBoxAddEntry(comboArray[comboBox], TheGameText->fetch(side), def->getColor());
		GadgetComboBoxSetItemData(comboArray[comboBox], newIndex, (void *)c);
	}
	seenSides.clear();

	// disabling observers for Multiplayer test
	if (allowObservers)
	{
		def = TheMultiplayerSettings->getColor(PLAYERTEMPLATE_OBSERVER);
		newIndex = GadgetComboBoxAddEntry(comboArray[comboBox], TheGameText->fetch("GUI:Observer"), def->getColor());
		GadgetComboBoxSetItemData(comboArray[comboBox], newIndex, (void *)PLAYERTEMPLATE_OBSERVER);
	}
	GadgetComboBoxSetSelectedPos(comboArray[comboBox], 0);

}

// -----------------------------------------------------------------------------

#if defined(GENONLINE)
// team colors for UI (team combo + minimap start positions).
UnsignedInt GetTeamUiColor(Int teamNumber)
{
    switch (teamNumber)
    {
        case 0:
            return GameMakeColor(255, 60, 60, 255);   // Red

        case 1:
            return GameMakeColor(60, 255, 60, 255);   // Green

        case 2:
            return GameMakeColor(60, 120, 255, 255);  // Blue

        case 3:
            return GameMakeColor(255, 220, 60, 255);  // Yellow

        // GenOnline @feature arcticdolphin 28/11/2026 Teams 5 and 6 exist in 12 slot games.
        case 4:
            return GameMakeColor(60, 230, 230, 255);  // Cyan

        case 5:
            return GameMakeColor(230, 60, 230, 255);  // Magenta
    }

    // Default: white (none) 
    return GameMakeColor(255, 255, 255, 255);
}

#endif
void PopulateTeamComboBox(Int comboBox, GameWindow *comboArray[], GameInfo *myGame, Bool isObserver, Bool allowRandom)
{
#if defined(GENONLINE)
	// GenOnline @bugfix arcticdolphin 11/12/2026 A game that keeps to the retail eight slots offers the retail four teams.
	Int numTeams = GenOnlineOfferedSlotCount(myGame)/2;
#else
	Int numTeams = MAX_SLOTS/2;
#endif
	UnicodeString teamName;

	GadgetComboBoxReset(comboArray[comboBox]);

	MultiplayerColorDefinition *def = TheMultiplayerSettings->getColor(PLAYERTEMPLATE_RANDOM);
	Int newIndex = GadgetComboBoxAddEntry(comboArray[comboBox], TheGameText->fetch("Team:0"), def->getColor());
	GadgetComboBoxSetItemData(comboArray[comboBox], newIndex, (void *)-1);

	if (isObserver)
	{
		GadgetComboBoxSetSelectedPos(comboArray[comboBox], 0);
		return;
	}

	if (allowRandom)
	{
		newIndex = GadgetComboBoxAddEntry(comboArray[comboBox], TheGameText->fetch("GUI:Random"), def->getColor());
		GadgetComboBoxSetItemData(comboArray[comboBox], newIndex, (void *)SLOT_TEAM_RANDOM);
	}

	for (Int c=0; c<numTeams; ++c)
	{
		AsciiString teamStr;
		teamStr.format("Team:%d", c + 1);
#if defined(GENONLINE)
		// GenOnline @feature arcticdolphin 28/11/2026 Retail strings stop at Team:4, so teams 5 and 6 of 12 slot games take the bare number the retail teams show.
		teamName = TheGameText->fetchOrSubstituteFormat(teamStr.str(), L"%d", c + 1);
        UnsignedInt teamColor = GetTeamUiColor(c);
        newIndex = GadgetComboBoxAddEntry(comboArray[comboBox],teamName,teamColor);
        GadgetComboBoxSetItemData(comboArray[comboBox], newIndex, (void *)c);
    }
#else
		teamName = TheGameText->fetch(teamStr.str());
		newIndex = GadgetComboBoxAddEntry(comboArray[comboBox], teamName, def->getColor());
		GadgetComboBoxSetItemData(comboArray[comboBox], newIndex, (void *)c);
	}
	GadgetComboBoxSetSelectedPos(comboArray[comboBox], 0);
#endif
}

// -----------------------------------------------------------------------------
static UnicodeString formatMoneyForStartingCashComboBox( const Money & moneyAmount )
{
  UnicodeString rtn;
  rtn.format( TheGameText->fetch( "GUI:StartingMoneyFormat" ), moneyAmount.countMoney() );
  return rtn;
}

static GameWindow *findLobbyWindow( GameWindow *parent, const char *layoutFilename, const char *name )
{
	AsciiString fullName;
	fullName.format( "%s:%s", layoutFilename, name );
	return TheWindowManager->winGetWindowFromId( parent, TheNameKeyGenerator->nameToKey( fullName ) );
}

void InitLobbyTabs( LobbyTabs &tabs, GameWindow *parent, const char *layoutFilename )
{
	AsciiString fullName;
	fullName.format( "%s:ButtonTabGame", layoutFilename );
	tabs.buttonGameID = TheNameKeyGenerator->nameToKey( fullName );
	fullName.format( "%s:ButtonTabRules", layoutFilename );
	tabs.buttonRulesID = TheNameKeyGenerator->nameToKey( fullName );
	tabs.buttonGame = TheWindowManager->winGetWindowFromId( parent, tabs.buttonGameID );
	tabs.buttonRules = TheWindowManager->winGetWindowFromId( parent, tabs.buttonRulesID );
	tabs.panelGame = findLobbyWindow( parent, layoutFilename, "PanelGame" );
	tabs.panelRules = findLobbyWindow( parent, layoutFilename, "PanelRules" );
	if (!tabs.buttonGame || !tabs.buttonRules || !tabs.panelGame || !tabs.panelRules)
	{
		tabs.buttonGame = nullptr;
		tabs.buttonRules = nullptr;
		tabs.panelGame = nullptr;
		tabs.panelRules = nullptr;
		return;
	}

	// The tab buttons start hidden so an exe without this code keeps the Game page
	GadgetButtonSetText( tabs.buttonRules, TheGameText->fetch("GUI:TabRules") );
	tabs.buttonGame->winHide( FALSE );
	tabs.buttonRules->winHide( FALSE );
	ShowLobbyTab( tabs, FALSE );
}

void ShowLobbyTab( LobbyTabs &tabs, Bool rules )
{
	if (!tabs.buttonGame)
	{
		return;
	}
	tabs.panelGame->winHide( rules );
	tabs.panelRules->winHide( !rules );
	GadgetCheckLikeButtonSetVisualCheck( tabs.buttonGame, !rules );
	GadgetCheckLikeButtonSetVisualCheck( tabs.buttonRules, rules );
	if (!rules)
	{
		GadgetButtonSetText( tabs.buttonGame, TheGameText->fetch("GUI:TabGame") );
	}
}

Bool IsLobbyRulesTabShown( const LobbyTabs &tabs )
{
	return tabs.panelRules && !tabs.panelRules->winIsHidden();
}

void MarkLobbyGameTab( LobbyTabs &tabs )
{
	if (!tabs.buttonGame)
	{
		return;
	}
	UnicodeString label = TheGameText->fetch("GUI:TabGame");
	label.concat( L" *" );
	GadgetButtonSetText( tabs.buttonGame, label );
}

struct LobbyRuleCaption
{
	const char *label;
	const char *tip;
};

static const LobbyRuleCaption s_lobbyRuleCaptions[LOBBY_RULE_COUNT] =
{
	{ "GUI:DiplomacyRule", "TOOLTIP:DiplomacyRule" },
	{ "GUI:FreeRadar", "TOOLTIP:FreeRadar" },
	{ "GUI:RevealMap", "TOOLTIP:RevealMap" },
	{ "GUI:CoopBuildings", "TOOLTIP:CoopBuildings" },
	{ "GUI:QuickGame", "TOOLTIP:QuickGame" },
	{ "GUI:AutoQueue", "TOOLTIP:AutoQueue" },
	{ "GUI:DayNightCycle", "TOOLTIP:DayNightCycle" },
	{ "GUI:SellBuildings", "TOOLTIP:SellBuildings" },
};

UnicodeString LobbyRuleName( LobbyRule rule )
{
	return TheGameText->fetch( s_lobbyRuleCaptions[rule].label );
}

void SetLobbyRuleCaption( GameWindow *check, LobbyRule rule )
{
	if (!check)
	{
		return;
	}
	GadgetCheckBoxSetText( check, LobbyRuleName( rule ) );
	check->winSetTooltip( TheGameText->fetch( s_lobbyRuleCaptions[rule].tip ) );
}

void PopulateStartingCashComboBox(GameWindow *comboBox, GameInfo *myGame)
{
  GadgetComboBoxReset(comboBox);

#if defined(GENONLINE)
  // GenOnline @bugfix arcticdolphin 26/11/2026 The online amounts follow the INI amounts, so the list sorts them and shows each once.
  MultiplayerStartingMoneyList startingCashMap = TheMultiplayerSettings->getStartingMoneyList();
  std::sort(startingCashMap.begin(), startingCashMap.end(), [](const Money &a, const Money &b) { return a.countMoney() < b.countMoney(); });
  startingCashMap.erase(std::unique(startingCashMap.begin(), startingCashMap.end(), [](const Money &a, const Money &b) { return a.amountEqual(b); }), startingCashMap.end());
#else
  const MultiplayerStartingMoneyList & startingCashMap = TheMultiplayerSettings->getStartingMoneyList();
#endif
  Int currentSelectionIndex = -1;

  for (MultiplayerStartingMoneyList::const_iterator it = startingCashMap.begin(); it != startingCashMap.end(); it++ )
  {
    Int newIndex = GadgetComboBoxAddEntry(comboBox, formatMoneyForStartingCashComboBox( *it ),
                                          comboBox->winGetEnabled() ? comboBox->winGetEnabledTextColor() : comboBox->winGetDisabledTextColor());
    GadgetComboBoxSetItemData(comboBox, newIndex, (void *)it->countMoney());

    if ( myGame->getStartingCash().amountEqual( *it ) )
    {
      currentSelectionIndex = newIndex;
    }
  }

#if defined(GENONLINE)
  // TODO_GENONLINE: Find why lobby creation can get here with no data, maybe async.
  if (myGame->getStartingCash().countMoney() == 0)
  {
	  currentSelectionIndex = 0;
  }

#endif
  if ( currentSelectionIndex == -1 )
  {
    DEBUG_CRASH( ("Current selection for starting cash not found in list") );
    currentSelectionIndex = GadgetComboBoxAddEntry(comboBox, formatMoneyForStartingCashComboBox( myGame->getStartingCash() ),
                                          comboBox->winGetEnabled() ? comboBox->winGetEnabledTextColor() : comboBox->winGetDisabledTextColor());
    GadgetComboBoxSetItemData(comboBox, currentSelectionIndex, (void *)myGame->getStartingCash().countMoney() );
  }

  GadgetComboBoxSetSelectedPos(comboBox, currentSelectionIndex);
}

// -----------------------------------------------------------------------------

//  -----------------------------------------------------------------------------------------
// The slot list displaying function
//-------------------------------------------------------------------------------------------------
void UpdateSlotList( GameInfo *myGame, GameWindow *comboPlayer[],
										GameWindow *comboColor[], GameWindow *comboPlayerTemplate[],
										GameWindow *comboTeam[], GameWindow *buttonAccept[],
										GameWindow *buttonStart, GameWindow *buttonMapStartPosition[] )
{
	if(!AreSlotListUpdatesEnabled())
		return;
	//LANGameInfo *myGame = TheLAN->GetMyGame();

	const MapMetaData *mapData = TheMapCache->findMap( myGame->getMap() );
	Bool willTransfer = TRUE;
	if (mapData)
	{
		willTransfer = !mapData->m_isOfficial;
	}
	else
	{
		willTransfer = WouldMapTransfer(myGame->getMap());
	}

	if (myGame)
	{
#if defined(GENONLINE)
		for( int i =0; i < myGame->getSlotCount(); i++ )
#else
		for( int i =0; i < MAX_SLOTS; i++ )
#endif
		{
			GameSlot * slot = myGame->getSlot(i);

			// if i'm host, enable the controls for AI
			if(myGame->amIHost() && slot->isAI())
			{
				EnableAcceptControls(TRUE, myGame, comboPlayer, comboColor, comboPlayerTemplate,
					comboTeam, buttonAccept, buttonStart, buttonMapStartPosition, i);
			}
			else if (myGame->getLocalSlotNum() == i)
			{
#if defined(GENONLINE)
				Bool lockFields = slot->isAccepted() && !myGame->amIHost();
				// GenOnline @bugfix arcticdolphin 20/12/2026 A ready player of the online or LAN lobby edits the own fields again once the 3 second lock ends.
				if (lockFields && GenOnlineReadyFieldLockMs(myGame) == 0)
				{
					lockFields = FALSE;
				}
				if(lockFields)
#else
				if(slot->isAccepted() && !myGame->amIHost())
#endif
				{
					EnableAcceptControls(FALSE, myGame, comboPlayer, comboColor, comboPlayerTemplate,
						comboTeam, buttonAccept, buttonStart, buttonMapStartPosition);
				}
				else
				{
					if (slot->hasMap()) {
						EnableAcceptControls(TRUE, myGame, comboPlayer, comboColor, comboPlayerTemplate,
							comboTeam, buttonAccept, buttonStart, buttonMapStartPosition);
					}
					else
					{
						EnableAcceptControls(willTransfer, myGame, comboPlayer, comboColor, comboPlayerTemplate,
							comboTeam, buttonAccept, buttonStart, buttonMapStartPosition);
					}
				}

			}
			else if(myGame->amIHost())
			{
				EnableAcceptControls(FALSE, myGame, comboPlayer, comboColor, comboPlayerTemplate,
					comboTeam, buttonAccept, buttonStart, buttonMapStartPosition, i);
			}
			if(slot->isHuman())
			{
				UnicodeString newName = slot->getName();
				UnicodeString oldName = GadgetComboBoxGetText(comboPlayer[i]);
				if (comboPlayer[i] && newName.compare(oldName))
				{
					GadgetComboBoxSetText(comboPlayer[i], newName);
				}
				if(i!= 0 && buttonAccept && buttonAccept[i])
				{
					buttonAccept[i]->winHide(FALSE);
				//Color In the little accepted boxes
					if(slot->isAccepted())
					{
						if(BitIsSet(buttonAccept[i]->winGetStatus(), WIN_STATUS_IMAGE	))
							buttonAccept[i]->winEnable(TRUE);
						else
							GadgetButtonSetEnabledColor(buttonAccept[i], acceptTrueColor );
					}
					else
					{
						if(BitIsSet(buttonAccept[i]->winGetStatus(), WIN_STATUS_IMAGE	))
							buttonAccept[i]->winEnable(FALSE);
						else
							GadgetButtonSetEnabledColor(buttonAccept[i], acceptFalseColor );
					}
				}
			}
			else
			{
				GadgetComboBoxSetSelectedPos(comboPlayer[i], slot->getState(), TRUE);
#if defined(GENONLINE)
				if (buttonAccept && buttonAccept[i])
					buttonAccept[i]->winHide(TRUE);

				// GenOnline: Support host migration, names can change for non-human occupied slots during migration
				GadgetComboBoxSetText(comboPlayer[i], slot->getName());
#else
        if( buttonAccept &&  buttonAccept[i] )
				  buttonAccept[i]->winHide(TRUE);

#endif
			}
/*
			if (myGame->getLocalSlotNum() == i && i!=0)
			{
				if (comboPlayer[i])
					comboPlayer[i]->winEnable( TRUE );
			}
			else*/ if (!myGame->amIHost())
			{
				if (comboPlayer[i])
					comboPlayer[i]->winEnable( FALSE );
			}
			//if( i == myGame->getLocalSlotNum())
      if((comboColor[i] != nullptr) && BitIsSet(comboColor[i]->winGetStatus(), WIN_STATUS_ENABLED))
				PopulateColorComboBox(i, comboColor, myGame, myGame->getConstSlot(i)->getPlayerTemplate() == PLAYERTEMPLATE_OBSERVER);
			Int max, idx;
			if (comboColor[i] != nullptr) {
				max = GadgetComboBoxGetLength(comboColor[i]);
				for (idx=0; idx<max; ++idx)
				{
					Int color = (Int)(intptr_t)GadgetComboBoxGetItemData(comboColor[i], idx);
					if (color == slot->getColor())
					{
						GadgetComboBoxSetSelectedPos(comboColor[i], idx, TRUE);
						break;
					}
				}
			}

			if (comboTeam[i] != nullptr) {
				max = GadgetComboBoxGetLength(comboTeam[i]);
				for (idx=0; idx<max; ++idx)
				{
					Int team = (Int)(intptr_t)GadgetComboBoxGetItemData(comboTeam[i], idx);
					if (team == slot->getTeamNumber())
					{
						GadgetComboBoxSetSelectedPos(comboTeam[i], idx, TRUE);
						break;
					}
				}
			}

			if (comboPlayerTemplate[i] != nullptr) {
				max = GadgetComboBoxGetLength(comboPlayerTemplate[i]);
				for (idx=0; idx<max; ++idx)
				{
					Int playerTemplate = (Int)(intptr_t)GadgetComboBoxGetItemData(comboPlayerTemplate[i], idx);
					if (playerTemplate == slot->getPlayerTemplate())
					{
						GadgetComboBoxSetSelectedPos(comboPlayerTemplate[i], idx, TRUE);
						break;
					}
				}
			}
		}
	}
}

// -----------------------------------------------------------------------------

// -----------------------------------------------------------------------------

GameWindow *CreateCheckBoxLike( GameWindow *lookLike, GameWindow *parent, Int x, Int y, const UnicodeString &text,
	const char *decoratedName )
{
	if( lookLike == nullptr || parent == nullptr )
	{
		return nullptr;
	}
	WinInstanceData *look = lookLike->winGetInstanceData();
	WinInstanceData instData;
	instData.init();
	instData.m_style = look->m_style;
	for( Int i = 0; i < MAX_DRAW_DATA; i++ )
	{
		instData.m_enabledDrawData[ i ] = look->m_enabledDrawData[ i ];
		instData.m_disabledDrawData[ i ] = look->m_disabledDrawData[ i ];
		instData.m_hiliteDrawData[ i ] = look->m_hiliteDrawData[ i ];
	}
	instData.m_enabledText = look->m_enabledText;
	instData.m_disabledText = look->m_disabledText;
	instData.m_hiliteText = look->m_hiliteText;
	instData.m_font = look->m_font;
	instData.m_decoratedNameString = decoratedName;
	Int width, height;
	lookLike->winGetSize( &width, &height );
	UnsignedInt status = lookLike->winGetStatus();
	BitClear( status, WIN_STATUS_HIDDEN );
	GameWindow *box = TheWindowManager->gogoGadgetCheckbox( parent, status, x, y, width, height, &instData, instData.m_font, FALSE );
	if( box )
	{
		box->winSetWindowId( TheNameKeyGenerator->nameToKey( decoratedName ) );
		GadgetCheckBoxSetText( box, text );
		GadgetCheckBoxSetChecked( box, FALSE );
	}
	return box;
}
