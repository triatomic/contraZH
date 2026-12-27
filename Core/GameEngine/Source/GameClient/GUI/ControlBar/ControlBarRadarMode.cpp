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

// TheSuperHackers @feature Radar mode button. A small screen in the radar's frame that shows the
// current RadarLayout and steps through them. ControlBar.wnd holds one button per side, because
// each side's frame has room in a different spot.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GlobalData.h"
#include "Common/NameKeyGenerator.h"
#include "Common/OptionPreferences.h"
#include "Common/Radar.h"
#include "GameClient/ControlBar.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"

#include <Utility/algorithm_adapter.h>

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void ControlBar::initRadarModeButton()
{
	m_radarModeParent = TheWindowManager->winGetWindowFromId( nullptr, TheNameKeyGenerator->nameToKey( "ControlBar.wnd:RadarModeParent" ) );
	if( m_radarModeParent == nullptr )
	{
		return;
	}

	m_radarModeParent->winGetPosition( &m_radarModeHome.x, &m_radarModeHome.y );
	// the container covers more of the frame than the button does
	m_radarModeParent->winSetStatus( WIN_STATUS_HIT_CHILDREN_ONLY );
}

//-------------------------------------------------------------------------------------------------
/** Every frame, since the control bar slides, hides and changes its scheme on its own schedule. */
//-------------------------------------------------------------------------------------------------
void ControlBar::updateRadarModeButton()
{
	if( m_radarModeParent == nullptr )
	{
		return;
	}

	GameWindow *master = m_contextParent[ CP_MASTER ];
	const Bool hide = master == nullptr || master->winIsHidden() || !TheRadar->hasLayouts();
	if( m_radarModeParent->winIsHidden() != hide )
	{
		m_radarModeParent->winHide( hide );
	}
	if( hide )
	{
		return;
	}

	ICoord2D pos;
	master->winGetPosition( &pos.x, &pos.y );
	m_radarModeParent->winSetPosition( m_radarModeHome.x + pos.x - m_defaultControlBarPosition.x, m_radarModeHome.y + pos.y - m_defaultControlBarPosition.y );

	const char *side = getSchemeArmy();
	const Int layout = TheGlobalData->m_radarLayout;
	if( side == m_radarModeSide && layout == m_radarModeLayout )
	{
		return;
	}
	m_radarModeLayout = layout;

	AsciiString name;
	if( side != m_radarModeSide )
	{
		if( m_radarModeButton )
		{
			m_radarModeButton->winHide( TRUE );
		}
		m_radarModeSide = side;
		name.format( "ControlBar.wnd:ButtonRadarMode%s", side );
		m_radarModeButton = TheWindowManager->winGetWindowFromId( m_radarModeParent, TheNameKeyGenerator->nameToKey( name ) );
	}
	if( m_radarModeButton == nullptr )
	{
		return;
	}

	name.format( "RadarMode%s%s", side, OptionPreferences::getRadarLayoutName( (RadarLayout)layout ) );
	const Image *image = getSideImage( TheMappedImageCollection->findImageByName( name ) );
	name.concat( "H" );
	const Image *hiliteImage = getSideImage( TheMappedImageCollection->findImageByName( name ) );

	m_radarModeButton->winHide( image == nullptr );
	GadgetButtonSetEnabledImage( m_radarModeButton, image );
	GadgetButtonSetHiliteImage( m_radarModeButton, hiliteImage );
	GadgetButtonSetHiliteSelectedImage( m_radarModeButton, hiliteImage );

	AsciiString label;
	label.format( "GUI:RadarLayout%d", layout );
	UnicodeString tooltip;
	tooltip.format( L"%ls: %ls", TheGameText->fetch( "GUI:RadarLayout" ).str(), TheGameText->fetch( label ).str() );
	m_radarModeButton->winSetTooltip( tooltip );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Bool ControlBar::isRadarModeButton( GameWindow *window ) const
{
	return m_radarModeParent && window->winGetParent() == m_radarModeParent;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void ControlBar::cycleRadarMode( Int direction )
{
	const Int layout = ( TheGlobalData->m_radarLayout + direction + RadarLayout_Count ) % RadarLayout_Count;
	GlobalData::setInAllOverrides( &GlobalData::m_radarLayout, layout );

	OptionPreferences pref;
	pref[ "RadarLayout" ] = OptionPreferences::getRadarLayoutName( (RadarLayout)layout );
	pref.write();
}

//-------------------------------------------------------------------------------------------------
/** Screen y of the shown button, or bottom when none shows. */
//-------------------------------------------------------------------------------------------------
Int ControlBar::getRadarModeButtonTop( Int bottom ) const
{
	if( m_radarModeButton == nullptr || m_radarModeButton->winIsHidden() || m_radarModeParent->winIsHidden() )
	{
		return bottom;
	}
	Int x, y;
	m_radarModeButton->winGetScreenPosition( &x, &y );
	return std::min( y, bottom );
}
