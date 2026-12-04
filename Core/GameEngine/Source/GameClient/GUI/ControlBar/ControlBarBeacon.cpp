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

// FILE: ControlBarBeacon.cpp /////////////////////////////////////////////////////////////////////
// Author: Colin Day, March 2002
// Desc:   Methods specific to the control bar beacon display
///////////////////////////////////////////////////////////////////////////////////////////////////

// USER INCLUDES //////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/MultiplayerSettings.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GameText.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Module/BeaconClientUpdate.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
/** A layout without a Delete All button gets one in the lower half of its Delete button */
//-------------------------------------------------------------------------------------------------
static GameWindow *findOrCreateDeleteAllButton()
{
	static NameKeyType deleteAllButtonID = NAMEKEY("ControlBar.wnd:ButtonDeleteAllBeacons");
	static NameKeyType deleteButtonID = NAMEKEY("ControlBar.wnd:ButtonDeleteBeacon");

	GameWindow *button = TheWindowManager->winGetWindowFromId(nullptr, deleteAllButtonID);
	if (button)
	{
		return button;
	}

	GameWindow *style = TheWindowManager->winGetWindowFromId(nullptr, deleteButtonID);
	if (!style || !style->winGetParent())
	{
		return nullptr;
	}

	Int x, y, width, height;
	style->winGetPosition(&x, &y);
	style->winGetSize(&width, &height);
	const Int upperHeight = height / 2;

	WinInstanceData instData;
	instData.init();
	BitSet(instData.m_style, GWS_PUSH_BUTTON | GWS_MOUSE_TRACK);
	const UnsignedInt status = WIN_STATUS_ENABLED | (style->winGetStatus() &
		(WIN_STATUS_IMAGE | WIN_STATUS_NO_FOCUS | WIN_STATUS_WRAP_CENTERED | WIN_STATUS_ON_MOUSE_DOWN));
	button = TheWindowManager->gogoGadgetPushButton(style->winGetParent(), status, x, y + upperHeight, width, height - upperHeight,
		&instData, style->winGetFont(), FALSE);
	if (!button)
	{
		return nullptr;
	}

	style->winSetSize(width, upperHeight);
	button->winSetWindowId(deleteAllButtonID);
	for (Int i = 0; i < MAX_DRAW_DATA; ++i)
	{
		button->winSetEnabledImage(i, style->winGetEnabledImage(i));
		button->winSetEnabledColor(i, style->winGetEnabledColor(i));
		button->winSetEnabledBorderColor(i, style->winGetEnabledBorderColor(i));
		button->winSetDisabledImage(i, style->winGetDisabledImage(i));
		button->winSetDisabledColor(i, style->winGetDisabledColor(i));
		button->winSetDisabledBorderColor(i, style->winGetDisabledBorderColor(i));
		button->winSetHiliteImage(i, style->winGetHiliteImage(i));
		button->winSetHiliteColor(i, style->winGetHiliteColor(i));
		button->winSetHiliteBorderColor(i, style->winGetHiliteBorderColor(i));
	}
	button->winSetEnabledTextColors(style->winGetEnabledTextColor(), style->winGetEnabledTextBorderColor());
	button->winSetDisabledTextColors(style->winGetDisabledTextColor(), style->winGetDisabledTextBorderColor());
	button->winSetHiliteTextColors(style->winGetHiliteTextColor(), style->winGetHiliteTextBorderColor());
	GadgetButtonSetText( button, TheGameText->fetchOrSubstitute( "GUI:DeleteAllBeacons", L"Delete All" ) );

	return button;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void ControlBar::populateBeacon( Object *beacon )
{

	// set the portrait for the thing being constructed
	setPortraitByObject( beacon );

	GameWindow *deleteAllWin = findOrCreateDeleteAllButton();
	if (deleteAllWin)
	{
		deleteAllWin->winEnable( beacon->isLocallyControlled() );
	}

	static NameKeyType textID = NAMEKEY("ControlBar.wnd:EditBeaconText");
	static NameKeyType staticTextID = NAMEKEY("ControlBar.wnd:StaticTextBeaconLabel");
	static NameKeyType clearButtonID = NAMEKEY("ControlBar.wnd:ButtonClearBeaconText");

	GameWindow *textEntryWin = TheWindowManager->winGetWindowFromId(nullptr, textID);
	GameWindow *staticTextWin = TheWindowManager->winGetWindowFromId(nullptr, staticTextID);
	GameWindow *buttonWin = TheWindowManager->winGetWindowFromId(nullptr, clearButtonID);

	if (beacon->isLocallyControlled())
	{
		if (textEntryWin)
		{
			textEntryWin->winHide(FALSE);
			GadgetTextEntrySetText( textEntryWin, beacon->getDrawable()->getCaptionText() );
			TheWindowManager->winSetFocus( textEntryWin );
		}

		if (staticTextWin)
			staticTextWin->winHide(FALSE);

		if (buttonWin)
			buttonWin->winHide(FALSE);
	}
	else
	{
		if (textEntryWin)
			textEntryWin->winHide(TRUE);

		if (staticTextWin)
			staticTextWin->winHide(TRUE);

		if (buttonWin)
			buttonWin->winHide(TRUE);
	}
}

//-------------------------------------------------------------------------------------------------
/** Grey out the beacon button once the local player has placed the maximum */
//-------------------------------------------------------------------------------------------------
void ControlBar::updateBeaconButton()
{
	static NameKeyType beaconPlacementButtonID = NAMEKEY("ControlBar.wnd:ButtonPlaceBeacon");
	GameWindow *win = TheWindowManager->winGetWindowFromId(nullptr, beaconPlacementButtonID);
	if (!win)
	{
		return;
	}

	const Player *localPlayer = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	const ThingTemplate *thing = BeaconClientUpdate::findBeaconTemplate( localPlayer );
	if (!thing)
	{
		return;
	}

	Int count;
	localPlayer->countObjectsByThingTemplate( 1, &thing, false, &count );
	win->winEnable( count < TheMultiplayerSettings->getMaxBeaconsPerPlayer() );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void ControlBar::updateContextBeacon()
{

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType BeaconWindowInput( GameWindow *window, UnsignedInt msg,
																			 WindowMsgData mData1, WindowMsgData mData2 )
{
	if (msg == GWM_CHAR && mData1 == KEY_ESC)
	{
		TheInGameUI->deselectAllDrawables(); // there should only be one beacon and nothing else selected
		return MSG_HANDLED;
	}

	return MSG_IGNORED;

}
