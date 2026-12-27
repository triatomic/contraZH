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

// Options.ini SwapHudSides: the radar sits at the bottom right of the screen and the selected unit's
// panel and the special power shortcut bar at the left. The layouts and schemes keep their usual places, and the bar mirrors them.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/NameKeyGenerator.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/WindowLayout.h"

#include <Utility/algorithm_adapter.h>

// The windows ControlBarScheme::init places
static const char *const SCHEME_WINDOWS[] =
{
	"ControlBar.wnd:PopupCommunicator",
	"ControlBar.wnd:ButtonIdleWorker",
	"ControlBar.wnd:ButtonOptions",
	"ControlBar.wnd:ButtonPlaceBeacon",
	"ControlBar.wnd:MoneyDisplay",
	"ControlBar.wnd:PowerWindow",
	"ControlBar.wnd:ButtonGeneral",
	"ControlBar.wnd:ButtonLarge",
	"ControlBar.wnd:WinUAttack",
};

//-------------------------------------------------------------------------------------------------
static Bool isSchemeWindow( GameWindow *window )
{
	for( size_t i = 0; i < ARRAY_SIZE( SCHEME_WINDOWS ); ++i )
	{
		if( window->winGetWindowId() == (Int)TheNameKeyGenerator->nameToKey( SCHEME_WINDOWS[ i ] ) )
		{
			return TRUE;
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
static void mirrorOnScreen( GameWindow *window )
{
	ICoord2D pos, screenPos, size;
	window->winGetPosition( &pos.x, &pos.y );
	window->winGetScreenPosition( &screenPos.x, &screenPos.y );
	window->winGetSize( &size.x, &size.y );
	window->winSetPosition( pos.x + (Int)TheDisplay->getWidth() - 2 * screenPos.x - size.x, pos.y );
}

//-------------------------------------------------------------------------------------------------
static void mirrorChildrenInside( GameWindow *parent )
{
	ICoord2D parentSize, pos, size;
	parent->winGetSize( &parentSize.x, &parentSize.y );
	for( GameWindow *child = parent->winGetChild(); child; child = child->winGetNext() )
	{
		child->winGetPosition( &pos.x, &pos.y );
		child->winGetSize( &size.x, &size.y );
		child->winSetPosition( parentSize.x - pos.x - size.x, pos.y );
	}
}

//-------------------------------------------------------------------------------------------------
/** A left to right flipped copy of the image, kept for the rest of the run. */
//-------------------------------------------------------------------------------------------------
const Image *ControlBar::getMirroredImage( const Image *source )
{
	static std::map<const Image *, Image *> copies;
	if( source == nullptr )
	{
		return nullptr;
	}

	Image *&copy = copies[ source ];
	if( cropCameoImage( copy, source, *source->getImageSize() ) == source )
	{
		return source;
	}

	Region2D uv = *copy->getUV();
	// a rotated image draws V across the screen
	if( BitIsSet( copy->getStatus(), IMAGE_STATUS_ROTATED_90_CLOCKWISE ) )
	{
		std::swap( uv.lo.y, uv.hi.y );
	}
	else
	{
		std::swap( uv.lo.x, uv.hi.x );
	}
	copy->setUV( &uv );
	return copy;
}

//-------------------------------------------------------------------------------------------------
/** The image as the current sides need it. A flipped copy keeps the name of its original. */
//-------------------------------------------------------------------------------------------------
const Image *ControlBar::getSideImage( const Image *image ) const
{
	const Image *original = image ? TheMappedImageCollection->findImageByName( image->getName() ) : nullptr;
	if( original == nullptr )
	{
		return image;
	}
	return m_hudSidesSwapped ? getMirroredImage( original ) : original;
}

//-------------------------------------------------------------------------------------------------
/** The Pro art draws the command buttons as a piece of their own, which keeps its place. */
//-------------------------------------------------------------------------------------------------
void ControlBar::findHudCentre()
{
	m_hudCentreLeft = 0;
	if( m_buildQueueRadarWindow == nullptr || m_contextParent[ CP_COMMAND ] == nullptr )
	{
		return;
	}

	ICoord2D radarPos, radarSize, commandPos;
	m_buildQueueRadarWindow->winGetScreenPosition( &radarPos.x, &radarPos.y );
	m_buildQueueRadarWindow->winGetSize( &radarSize.x, &radarSize.y );
	m_contextParent[ CP_COMMAND ]->winGetScreenPosition( &commandPos.x, &commandPos.y );
	if( radarPos.x + radarSize.x < commandPos.x )
	{
		m_hudCentreLeft = ( radarPos.x + radarSize.x + commandPos.x ) / 2;
	}
}

//-------------------------------------------------------------------------------------------------
Bool ControlBar::isInHudCentre( GameWindow *window ) const
{
	if( m_hudCentreLeft == 0 )
	{
		return FALSE;
	}
	ICoord2D pos, size;
	window->winGetScreenPosition( &pos.x, &pos.y );
	window->winGetSize( &size.x, &size.y );
	return pos.x >= m_hudCentreLeft && pos.x + size.x <= (Int)TheDisplay->getWidth() - m_hudCentreLeft;
}

//-------------------------------------------------------------------------------------------------
/** Mirrors what ControlBar.wnd places. A panel moves whole, so its contents keep their order. */
//-------------------------------------------------------------------------------------------------
void ControlBar::mirrorLayoutWindows()
{
	// the scheme art is drawn relative to this one
	static const NameKeyType markerKey = TheNameKeyGenerator->nameToKey( "ControlBar.wnd:BackgroundMarker" );
	static const NameKeyType portraitKey = TheNameKeyGenerator->nameToKey( "ControlBar.wnd:WinGeneralPortrait" );
	const Int spanningWidth = (Int)TheDisplay->getWidth() * 9 / 10;

	for( GameWindow *window = m_contextParent[ CP_MASTER ]->winGetChild(); window; window = window->winGetNext() )
	{
		if( window->winGetWindowId() == (Int)markerKey || isSchemeWindow( window ) || isInHudCentre( window ) )
		{
			continue;
		}

		ICoord2D size;
		window->winGetSize( &size.x, &size.y );
		if( size.x >= spanningWidth )
		{
			for( GameWindow *child = window->winGetChild(); child; child = child->winGetNext() )
			{
				mirrorOnScreen( child );
			}
			continue;
		}
		mirrorOnScreen( window );
	}

	// the Pro observer panels grow out of the radar, so their contents turn with its frame
	GameWindow *observerInfo = m_contextParent[ CP_OBSERVER_INFO ];
	GameWindow *observerList = m_contextParent[ CP_OBSERVER_LIST ];
	if( m_hudCentreLeft > 0 && observerInfo && observerList )
	{
		mirrorChildrenInside( observerList );
		mirrorChildrenInside( observerInfo );
		GameWindow *panel = TheWindowManager->winGetWindowFromId( observerInfo, portraitKey );
		if( panel )
		{
			panel->winSetEnabledImage( 0, getSideImage( panel->winGetEnabledImage( 0 ) ) );
		}
	}

	// the command button tooltip opens above the radar
	if( m_buildToolTipLayout && m_buildToolTipLayout->getFirstWindow() )
	{
		mirrorOnScreen( m_buildToolTipLayout->getFirstWindow() );
	}

	if( m_radarModeParent )
	{
		ICoord2D size;
		m_radarModeParent->winGetSize( &size.x, &size.y );
		m_radarModeHome.x = (Int)TheDisplay->getWidth() - m_radarModeHome.x - size.x;
		mirrorChildrenInside( m_radarModeParent );
		m_radarModeLayout = -1;
	}
}

//-------------------------------------------------------------------------------------------------
/** Mirrors what the scheme places, each time it places them. */
//-------------------------------------------------------------------------------------------------
void ControlBar::mirrorSchemeWindows()
{
	// an observer's money and power sit on the panel beside the radar
	const Bool observer = strcmp( getSchemeArmy(), "Observer" ) == 0;
	for( size_t i = 0; i < ARRAY_SIZE( SCHEME_WINDOWS ); ++i )
	{
		GameWindow *window = TheWindowManager->winGetWindowFromId( nullptr, TheNameKeyGenerator->nameToKey( SCHEME_WINDOWS[ i ] ) );
		if( window && ( observer || !isInHudCentre( window ) ) )
		{
			mirrorOnScreen( window );
		}
	}

	if( m_radarAttackGlowWindow )
	{
		m_radarAttackGlowWindow->winSetEnabledImage( 0, getSideImage( m_radarAttackGlowWindow->winGetEnabledImage( 0 ) ) );
		m_radarAttackGlowWindow->winSetDisabledImage( 0, getSideImage( m_radarAttackGlowWindow->winGetDisabledImage( 0 ) ) );
	}
}

//-------------------------------------------------------------------------------------------------
/** The caller rebuilds the special power shortcut bar, which changes sides as it loads. */
//-------------------------------------------------------------------------------------------------
void ControlBar::setHudSidesSwapped( Bool swapped )
{
	if( swapped == m_hudSidesSwapped || m_contextParent[ CP_MASTER ] == nullptr )
	{
		return;
	}
	m_hudSidesSwapped = swapped;
	mirrorLayoutWindows();
	mirrorSchemeWindows();
}

//-------------------------------------------------------------------------------------------------
/** A scheme image, whose rect is given for the usual sides. */
//-------------------------------------------------------------------------------------------------
void ControlBar::drawSchemeImage( const Image *image, Int left, Int top, Int right, Int bottom ) const
{
	if( !m_hudSidesSwapped )
	{
		TheDisplay->drawImage( image, left, top, right, bottom );
		return;
	}

	const Int width = TheDisplay->getWidth();
	const Image *mirrored = getMirroredImage( image );
	if( m_hudCentreLeft == 0 )
	{
		TheDisplay->drawImage( mirrored, width - right, top, width - left, bottom );
		return;
	}

	IRegion2D clip;
	clip.lo.y = 0;
	clip.hi.y = TheDisplay->getHeight();
	clip.lo.x = 0;
	clip.hi.x = m_hudCentreLeft;
	TheDisplay->setClipRegion( &clip );
	TheDisplay->drawImage( mirrored, width - right, top, width - left, bottom );
	clip.lo.x = m_hudCentreLeft;
	clip.hi.x = width - m_hudCentreLeft;
	TheDisplay->setClipRegion( &clip );
	TheDisplay->drawImage( image, left, top, right, bottom );
	clip.lo.x = width - m_hudCentreLeft;
	clip.hi.x = width;
	TheDisplay->setClipRegion( &clip );
	TheDisplay->drawImage( mirrored, width - right, top, width - left, bottom );
	TheDisplay->enableClipping( FALSE );
}

//-------------------------------------------------------------------------------------------------
/** Turns the loaded shortcut columns over to the left edge, above the selected unit's panel. */
//-------------------------------------------------------------------------------------------------
void ControlBar::mirrorShortcutColumns()
{
	GameWindow *columns[ 1 + MAX_SPECIAL_POWER_SHORTCUT_EXTRA_COLUMNS ];
	columns[ 0 ] = m_specialPowerShortcutParent;
	for( Int extra = 0; extra < MAX_SPECIAL_POWER_SHORTCUT_EXTRA_COLUMNS; ++extra )
	{
		columns[ 1 + extra ] = m_specialPowerExtraParents[ extra ];
	}

	for( size_t i = 0; i < ARRAY_SIZE( columns ); ++i )
	{
		if( columns[ i ] == nullptr )
		{
			continue;
		}
		mirrorOnScreen( columns[ i ] );
		mirrorChildrenInside( columns[ i ] );
		for( GameWindow *slot = columns[ i ]->winGetChild(); slot; slot = slot->winGetNext() )
		{
			mirrorChildrenInside( slot );
			slot->winSetEnabledImage( 0, getSideImage( slot->winGetEnabledImage( 0 ) ) );
		}
	}

	for( Int i = 0; i < MAX_SPECIAL_POWER_SHORTCUTS; ++i )
	{
		if( m_specialPowerShortcutButtonParents[ i ] )
		{
			Int y;
			m_specialPowerShortcutButtonParents[ i ]->winGetPosition( &m_specialPowerShortcutSlotRestX[ i ], &y );
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** Screen x where the shortcut slots shown at the left edge end, counting those that start above
	* bottom, or 0 when there are none. A slot pulled out under the cursor counts at its resting place. */
//-------------------------------------------------------------------------------------------------
Int ControlBar::getLeftShortcutBarEdge( Int bottom ) const
{
	if( !m_hudSidesSwapped || m_specialPowerShortcutParent == nullptr || m_specialPowerShortcutParent->winIsHidden() )
	{
		return 0;
	}

	Int edge = 0;
	for( Int i = 0; i < m_currentlyUsedSpecialPowersButtons; ++i )
	{
		GameWindow *slot = m_specialPowerShortcutButtonParents[ i ];
		if( slot == nullptr || slot->winIsHidden() )
		{
			continue;
		}
		ICoord2D pos, screenPos, size;
		slot->winGetPosition( &pos.x, &pos.y );
		slot->winGetScreenPosition( &screenPos.x, &screenPos.y );
		slot->winGetSize( &size.x, &size.y );
		if( screenPos.y < bottom )
		{
			edge = std::max( edge, screenPos.x - pos.x + m_specialPowerShortcutSlotRestX[ i ] + size.x );
		}
	}
	return edge;
}
