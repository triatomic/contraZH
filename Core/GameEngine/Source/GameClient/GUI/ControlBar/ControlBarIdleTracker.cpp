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

// TheSuperHackers @feature Idle unit tracker box. One cell per kind of idle unit, with the count as
// a badge, in the build queue bar's frame above the superweapon timers. InGameUI counts the units
// and handles the clicks.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/FunctionLexicon.h"
#include "Common/NameKeyGenerator.h"
#include "GameClient/ControlBar.h"
#include "GameClient/ControlBarScheme.h"
#include "GameClient/Display.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"

static const char *const IDLE_TRACKER_KINDS[ MAX_IDLE_TRACKER_BUTTONS ] = { "Infantry", "Vehicle", "Aircraft", "Support" };

// the backing when the scheme has no frame art
static const Color IDLE_TRACKER_PLAIN_COLOR = GameMakeColor( 0, 0, 0, 160 );

//-------------------------------------------------------------------------------------------------
static void IdleTrackerDraw( GameWindow *window, WinInstanceData *instData )
{
	TheControlBar->drawIdleTracker();
}

//-------------------------------------------------------------------------------------------------
/** The kind's cell in the scheme's faction colours, or the plain icon when that art is missing. */
//-------------------------------------------------------------------------------------------------
static const Image *findIdleTrackerImage( const ControlBarScheme *scheme, Int kind )
{
	const char *side = "America";
	if( scheme && scheme->m_side.startsWithNoCase( "China" ) )
	{
		side = "China";
	}
	else if( scheme && scheme->m_side.startsWithNoCase( "GLA" ) )
	{
		side = "GLA";
	}

	AsciiString name;
	name.format( "IdleTracker%s%s", side, IDLE_TRACKER_KINDS[ kind ] );
	const Image *image = TheMappedImageCollection->findImageByName( name );
	if( image == nullptr )
	{
		name.format( "QueueBar%s", IDLE_TRACKER_KINDS[ kind ] );
		image = TheMappedImageCollection->findImageByName( name );
	}
	return image;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void ControlBar::initIdleTracker()
{
	GameWinSystemFunc systemFunc = TheFunctionLexicon->gameWinSystemFunc( TheNameKeyGenerator->nameToKey( "QueueBarSystem" ) );
	m_idleTrackerParent = createCameoBox( systemFunc, IdleTrackerDraw, MAX_IDLE_TRACKER_BUTTONS, m_idleTrackerButtons );
	if( m_idleTrackerParent == nullptr )
	{
		return;
	}

	styleCameoCountBadges( m_idleTrackerButtons, MAX_IDLE_TRACKER_BUTTONS );

	for( Int i = 0; i < MAX_IDLE_TRACKER_BUTTONS; i++ )
	{
		if( m_idleTrackerButtons[ i ] )
		{
			AsciiString label;
			label.format( "TOOLTIP:QueueBar%s", IDLE_TRACKER_KINDS[ i ] );
			m_idleTrackerButtons[ i ]->winSetTooltip( TheGameText->fetch( label ) );
		}
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void ControlBar::destroyIdleTracker()
{
	if( m_idleTrackerParent )
	{
		TheWindowManager->winDestroy( m_idleTrackerParent );
	}
	m_idleTrackerParent = nullptr;
	for( Int i = 0; i < MAX_IDLE_TRACKER_BUTTONS; i++ )
	{
		m_idleTrackerButtons[ i ] = nullptr;
	}
	m_idleTrackerBottom = 0;
}

//-------------------------------------------------------------------------------------------------
/** Every frame, since the images and the frame inset follow the active scheme. */
//-------------------------------------------------------------------------------------------------
void ControlBar::updateIdleTracker( const Int *counts, Int right )
{
	if( m_idleTrackerParent == nullptr )
	{
		return;
	}

	ICoord2D inset;
	getCameoFrameInset( &inset, COMMAND_GROUP_FRAME_PERCENT );
	const ControlBarScheme *scheme = m_controlBarSchemeManager ? m_controlBarSchemeManager->getCurrentScheme() : nullptr;
	const Int stride = m_commandGroupButtonSize.x + CAMEO_ROW_GAP;

	Int shown = 0;
	for( Int i = 0; i < MAX_IDLE_TRACKER_BUTTONS; i++ )
	{
		GameWindow *button = m_idleTrackerButtons[ i ];
		if( button == nullptr )
		{
			continue;
		}
		const Bool hide = counts == nullptr || counts[ i ] <= 0;
		if( button->winIsHidden() != hide )
		{
			button->winHide( hide );
		}
		if( hide )
		{
			continue;
		}

		UnicodeString count;
		if( counts[ i ] <= MAX_CAMEO_COUNT_BADGE )
		{
			count.format( L"%d", counts[ i ] );
		}
		if( count != button->winGetText() )
		{
			GadgetButtonSetText( button, count );
		}
		GadgetButtonSetEnabledImage( button, findIdleTrackerImage( scheme, i ) );
		button->winSetPosition( inset.x + shown * stride, inset.y );
		shown++;
	}

	const Int height = m_commandGroupButtonSize.y + 2 * inset.y;
	m_idleTrackerBottom = counts ? COMMAND_GROUP_SCREEN_MARGIN + height : 0;
	if( shown > 0 )
	{
		const Int width = shown * stride - CAMEO_ROW_GAP + 2 * inset.x;
		const Int maxRight = TheDisplay->getWidth() - COMMAND_GROUP_SCREEN_MARGIN;
		m_idleTrackerParent->winSetPosition( MAX( MIN( right, maxRight ) - width, 0 ), COMMAND_GROUP_SCREEN_MARGIN );
		m_idleTrackerParent->winSetSize( width, height );
	}
	if( m_idleTrackerParent->winIsHidden() != ( shown == 0 ) )
	{
		m_idleTrackerParent->winHide( shown == 0 );
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void ControlBar::drawIdleTracker()
{
	if( m_idleTrackerParent == nullptr )
	{
		return;
	}

	ICoord2D inset;
	if( getCameoFrameInset( &inset, COMMAND_GROUP_FRAME_PERCENT ) )
	{
		drawCameoBoxFrame( m_idleTrackerParent );
		return;
	}
	ICoord2D pos, size;
	m_idleTrackerParent->winGetScreenPosition( &pos.x, &pos.y );
	m_idleTrackerParent->winGetSize( &size.x, &size.y );
	TheDisplay->drawFillRect( pos.x, pos.y, size.x, size.y, IDLE_TRACKER_PLAIN_COLOR );
}
