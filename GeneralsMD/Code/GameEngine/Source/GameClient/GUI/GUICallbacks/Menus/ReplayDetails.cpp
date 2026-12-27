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

///////////////////////////////////////////////////////////////////////////////////////
// FILE: ReplayDetails.cpp
// Description: Panel of the replay menu showing the map, length and teams of the selected replay
///////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/ReplayDetails.h"

#include "Common/GameState.h"
#include "Common/MultiplayerSettings.h"
#include "Common/NameKeyGenerator.h"
#include "Common/PlayerTemplate.h"
#include "Common/version.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/MapUtil.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/GameMode.h"

#include <Utility/algorithm_adapter.h>

enum DetailsText
{
	DETAILS_MAP,
	DETAILS_LENGTH_LABEL,
	DETAILS_LENGTH,
	DETAILS_PLAYED_LABEL,
	DETAILS_PLAYED,
	DETAILS_VERSION_LABEL,
	DETAILS_VERSION,
	DETAILS_NOTE,
	DETAILS_TEXT_COUNT
};

static const char *const detailsTextNames[] =
{
	"ReplayMenu.wnd:StaticTextReplayMap",
	"ReplayMenu.wnd:StaticTextReplayLengthLabel",
	"ReplayMenu.wnd:StaticTextReplayLength",
	"ReplayMenu.wnd:StaticTextReplayPlayedLabel",
	"ReplayMenu.wnd:StaticTextReplayPlayed",
	"ReplayMenu.wnd:StaticTextReplayVersionLabel",
	"ReplayMenu.wnd:StaticTextReplayVersion",
	"ReplayMenu.wnd:StaticTextReplayNote"
};
static_assert( ARRAY_SIZE( detailsTextNames ) == DETAILS_TEXT_COUNT, "Incorrect array size" );

struct ReplayPlayerLine
{
	DisplayString *name;
	DisplayString *faction;
	DisplayString *spotText;
	const Image *icon;
	Color color;
	Bool hasSpot;
	Coord2D spot;	///< start position as a fraction of the map, from its top left
};

struct ReplayTeamGroup
{
	DisplayString *title;
	Bool wide;	///< spans both columns
	std::vector< ReplayPlayerLine > players;
};

static GameWindow *mapWindow = nullptr;
static GameWindow *playersWindow = nullptr;
static GameWindow *textWindows[DETAILS_TEXT_COUNT];

static std::vector< ReplayTeamGroup > teamGroups;
static DisplayString *mapMessage = nullptr;
static const Image *mapImage = nullptr;
static Region3D mapExtent;

static const Color whiteColor = GameMakeColor( 255, 255, 255, 255 );
static const Color blackColor = GameMakeColor( 0, 0, 0, 255 );
static const Color clearColor = GameMakeColor( 0, 0, 0, 0 );
static const Color dimColor = GameMakeColor( 169, 169, 169, 255 );
static const Color unknownPlayerColor = GameMakeColor( 138, 138, 138, 255 );

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
static DisplayString *makeString( const UnicodeString &text, GameFont *font )
{
	DisplayString *string = TheDisplayStringManager->newDisplayString();
	string->setFont( font );
	string->setText( text );
	return string;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
static void freeString( DisplayString *&string )
{
	if( string )
	{
		TheDisplayStringManager->freeDisplayString( string );
	}
	string = nullptr;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
static DisplayString *makeFittedString( UnicodeString text, GameFont *font, Int maxWidth )
{
	DisplayString *string = makeString( text, font );
	while( string->getWidth() > maxWidth && text.getLength() > 1 )
	{
		text.truncateBy( 1 );
		UnicodeString shortened = text;
		shortened.concat( L"..." );
		string->setText( shortened );
	}
	return string;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
static GameFont *getSmallFont()
{
	GameWindow *label = textWindows[DETAILS_LENGTH_LABEL];
	return label ? label->winGetFont() : playersWindow->winGetFont();
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
static Int getColumnGap( Int width )
{
	return width / 40;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
static Int getColorBarWidth( Int iconSize )
{
	return std::max( 3, iconSize / 7 );
}

//-------------------------------------------------------------------------------------------------
/** Room for the color bar, the icon and the gaps between them. */
//-------------------------------------------------------------------------------------------------
static Int getPlayerTextOffset( Int iconSize )
{
	return iconSize + 3 * getColorBarWidth( iconSize );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
static void setText( DetailsText which, const UnicodeString &text )
{
	if( textWindows[which] )
	{
		GadgetStaticTextSetText( textWindows[which], text );
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
static void drawDisc( Int centerX, Int centerY, Int radius, Color color )
{
	for( Int y = -radius; y <= radius; ++y )
	{
		const Int half = REAL_TO_INT( sqrtf( (Real)( radius * radius - y * y ) ) );
		TheDisplay->drawFillRect( centerX - half, centerY + y, 2 * half + 1, 1, color );
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
static void drawCenteredString( DisplayString *string, Int centerX, Int centerY, Color color )
{
	Int width, height;
	string->getSize( &width, &height );
	string->draw( centerX - width / 2, centerY - height / 2, color, clearColor );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
static Color getReadableTextColor( Color background )
{
	UnsignedByte r, g, b, a;
	GameGetColorComponents( background, &r, &g, &b, &a );
	return r * 3 + g * 6 + b > 1100 ? blackColor : whiteColor;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
static void drawReplayMap( GameWindow *window, WinInstanceData *instData )
{
	Int x, y, width, height;
	window->winGetScreenPosition( &x, &y );
	window->winGetSize( &width, &height );
	TheDisplay->drawFillRect( x, y, width, height, blackColor );

	if( mapImage )
	{
		ICoord2D ul, lr;
		findDrawPositions( x, y, width, height, mapExtent, &ul, &lr );
		TheDisplay->drawImage( mapImage, ul.x, ul.y, lr.x, lr.y );

		const Int radius = std::max( 6, height / 22 );
		for( size_t t = 0; t < teamGroups.size(); ++t )
		{
			const std::vector< ReplayPlayerLine > &players = teamGroups[t].players;
			for( size_t p = 0; p < players.size(); ++p )
			{
				const ReplayPlayerLine &player = players[p];
				if( !player.hasSpot )
				{
					continue;
				}
				const Int spotX = ul.x + REAL_TO_INT( player.spot.x * ( lr.x - ul.x ) );
				const Int spotY = ul.y + REAL_TO_INT( player.spot.y * ( lr.y - ul.y ) );
				drawDisc( spotX, spotY, radius + 2, whiteColor );
				drawDisc( spotX, spotY, radius + 1, blackColor );
				drawDisc( spotX, spotY, radius - 1, player.color );
				if( player.spotText )
				{
					drawCenteredString( player.spotText, spotX, spotY, getReadableTextColor( player.color ) );
				}
			}
		}
	}
	else if( mapMessage )
	{
		drawCenteredString( mapMessage, x + width / 2, y + height / 2, dimColor );
	}

	TheDisplay->drawOpenRect( x, y, width, height, 1.0f, window->winGetEnabledBorderColor( 0 ) );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
static Int getRowCount( const ReplayTeamGroup &group )
{
	const Int count = (Int)group.players.size();
	return group.wide ? ( count + 1 ) / 2 : count;
}

//-------------------------------------------------------------------------------------------------
/** Narrow groups fill the left and right column in turn, so a pair of them shares its rows. */
//-------------------------------------------------------------------------------------------------
static Int getPairedRowCount( size_t index, Bool *paired )
{
	*paired = !teamGroups[index].wide && index + 1 < teamGroups.size() && !teamGroups[index + 1].wide;
	const Int rows = getRowCount( teamGroups[index] );
	return *paired ? std::max( getRowCount( teamGroups[index + 1] ), rows ) : rows;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
static void drawPlayerLine( const ReplayPlayerLine &player, Int x, Int y, Int rowHeight, Int nameHeight, Int factionHeight, Color frameColor )
{
	const Int size = std::min( rowHeight - 2, nameHeight + factionHeight );
	const Int barWidth = getColorBarWidth( size );
	TheDisplay->drawFillRect( x, y, barWidth, size, player.color );
	TheDisplay->drawOpenRect( x, y, barWidth, size, 1.0f, frameColor );

	const Int iconX = x + 2 * barWidth;
	if( player.icon )
	{
		TheDisplay->drawImage( player.icon, iconX, y, iconX + size, y + size );
	}
	else
	{
		TheDisplay->drawOpenRect( iconX, y, size, size, 1.0f, frameColor );
	}

	const Int textX = x + getPlayerTextOffset( size );
	const Bool showFaction = size >= nameHeight + factionHeight;
	const Int textHeight = showFaction ? nameHeight + factionHeight : nameHeight;
	const Int textY = y + ( size - textHeight ) / 2;
	player.name->draw( textX, textY, whiteColor, blackColor );
	if( showFaction )
	{
		player.faction->draw( textX, textY + nameHeight, dimColor, blackColor );
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
static void drawReplayPlayers( GameWindow *window, WinInstanceData *instData )
{
	if( teamGroups.empty() )
	{
		return;
	}

	Int x, y, width, height;
	window->winGetScreenPosition( &x, &y );
	window->winGetSize( &width, &height );

	Int unused, titleHeight, nameHeight, factionHeight;
	teamGroups[0].title->getSize( &unused, &titleHeight );
	teamGroups[0].players[0].name->getSize( &unused, &nameHeight );
	teamGroups[0].players[0].faction->getSize( &unused, &factionHeight );
	const Int headerHeight = titleHeight + 6;
	const Int groupGap = titleHeight / 2;

	Int rows = 0;
	Int fixedHeight = 0;
	Bool paired;
	for( size_t i = 0; i < teamGroups.size(); i += paired ? 2 : 1 )
	{
		rows += getPairedRowCount( i, &paired );
		fixedHeight += headerHeight + groupGap;
	}

	// Rows shrink when a full lobby does not fit, down to the name alone
	Int rowHeight = ( nameHeight + factionHeight ) * 5 / 4;
	rowHeight = std::max( nameHeight + 2, std::min( ( height - fixedHeight ) / rows, rowHeight ) );

	const Color lineColor = window->winGetEnabledBorderColor( 0 );
	const Color titleColor = window->winGetEnabledTextColor();
	const Int gap = getColumnGap( width );
	const Int columnWidth = ( width - gap ) / 2;
	for( size_t i = 0; i < teamGroups.size(); i += paired ? 2 : 1 )
	{
		const Int groupRows = getPairedRowCount( i, &paired );
		for( size_t g = i; g <= i + ( paired ? 1 : 0 ); ++g )
		{
			const ReplayTeamGroup &group = teamGroups[g];
			const Int groupX = g == i ? x : x + columnWidth + gap;
			group.title->draw( groupX, y, titleColor, blackColor );
			TheDisplay->drawFillRect( groupX, y + titleHeight + 1, group.wide ? width : columnWidth, 1, lineColor );
			for( size_t p = 0; p < group.players.size(); ++p )
			{
				const Int column = group.wide ? (Int)p % 2 : 0;
				const Int row = group.wide ? (Int)p / 2 : (Int)p;
				drawPlayerLine( group.players[p], groupX + column * ( columnWidth + gap ), y + headerHeight + row * rowHeight,
					rowHeight, nameHeight, factionHeight, lineColor );
			}
		}
		y += headerHeight + groupRows * rowHeight + groupGap;
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void ReplayDetailsInit( GameWindow *parent )
{
	ReplayDetailsShutdown();

	mapWindow = TheWindowManager->winGetWindowFromId( parent, TheNameKeyGenerator->nameToKey( "ReplayMenu.wnd:WinReplayMap" ) );
	playersWindow = TheWindowManager->winGetWindowFromId( parent, TheNameKeyGenerator->nameToKey( "ReplayMenu.wnd:WinReplayPlayers" ) );
	if( !ReplayDetailsExist() )
	{
		mapWindow = nullptr;
		playersWindow = nullptr;
		return;
	}
	for( Int i = 0; i < DETAILS_TEXT_COUNT; ++i )
	{
		textWindows[i] = TheWindowManager->winGetWindowFromId( parent, TheNameKeyGenerator->nameToKey( detailsTextNames[i] ) );
	}

	mapWindow->winSetDrawFunc( drawReplayMap );
	playersWindow->winSetDrawFunc( drawReplayPlayers );
	ReplayDetailsClear();
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void ReplayDetailsShutdown()
{
	ReplayDetailsClear();
	mapWindow = nullptr;
	playersWindow = nullptr;
	for( Int i = 0; i < DETAILS_TEXT_COUNT; ++i )
	{
		textWindows[i] = nullptr;
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Bool ReplayDetailsExist()
{
	return mapWindow != nullptr && playersWindow != nullptr;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void ReplayDetailsClear()
{
	for( size_t t = 0; t < teamGroups.size(); ++t )
	{
		freeString( teamGroups[t].title );
		for( size_t p = 0; p < teamGroups[t].players.size(); ++p )
		{
			freeString( teamGroups[t].players[p].name );
			freeString( teamGroups[t].players[p].faction );
			freeString( teamGroups[t].players[p].spotText );
		}
	}
	teamGroups.clear();
	freeString( mapMessage );
	mapImage = nullptr;

	for( Int i = 0; i < DETAILS_TEXT_COUNT; ++i )
	{
		setText( (DetailsText)i, UnicodeString::TheEmptyString );
	}
}

//-------------------------------------------------------------------------------------------------
/** Faction numbers mean the same in every release of one mod, told by the first words of its version text. */
//-------------------------------------------------------------------------------------------------
static Bool isFromSameMod( const UnicodeString &replayVersion )
{
	enum { WORDS_TO_MATCH = 4 };	// "Version 1.04 Contra X"
	const UnicodeString gameVersion = TheVersion->getUnicodeVersion();
	const WideChar *a = replayVersion.str();
	const WideChar *b = gameVersion.str();
	Int words = 0;
	while( *a && *a == *b )
	{
		if( *a == L' ' && ++words == WORDS_TO_MATCH )
		{
			return TRUE;
		}
		++a;
		++b;
	}
	return ( *a == 0 || *a == L' ' ) && ( *b == 0 || *b == L' ' ) && ( words == WORDS_TO_MATCH - 1 || *a == *b );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
static UnicodeString formatLength( UnsignedInt seconds )
{
	UnicodeString text;
	if( seconds >= 3600 )
	{
		text.format( L"%u:%02u:%02u", seconds / 3600, seconds / 60 % 60, seconds % 60 );
	}
	else
	{
		text.format( L"%u:%02u", seconds / 60, seconds % 60 );
	}
	return text;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
static void showLength( const AsciiString &filename, const RecorderClass::ReplayHeader &header )
{
	// A game that crashed or was closed leaves no end time, so its last command tells the length
	const Bool cutOff = header.endTime < header.startTime || header.endTime == 0;
	UnsignedInt seconds = 0;
	if( cutOff )
	{
		// GenOnline builds run the logic at 60 Hz, and only they write the GF key
		const Bool isGenOnline = header.originalGameMode == GAME_INTERNET || strstr( header.gameOptions.str(), ";GF=" ) != nullptr;
		seconds = TheRecorder->findLastReplayFrame( filename ) / ( isGenOnline ? 2 * BaseFps : BaseFps );
	}
	else
	{
		seconds = (UnsignedInt)( header.endTime - header.startTime );
	}

	setText( DETAILS_LENGTH_LABEL, cutOff ? TheGameText->FETCH_OR_SUBSTITUTE( "GUI:ReplayLengthCutOff", L"Length (cut off)" ) :
		TheGameText->FETCH_OR_SUBSTITUTE( "GUI:ReplayLength", L"Length" ) );
	setText( DETAILS_LENGTH, seconds > 0 ? formatLength( seconds ) : TheGameText->FETCH_OR_SUBSTITUTE( "GUI:ReplayLengthUnknown", L"Unknown" ) );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
static UnicodeString getPlayerName( const GameSlot *slot )
{
	switch( slot->getState() )
	{
		case SLOT_EASY_AI:
			return TheGameText->fetch( "GUI:EasyAI" );
		case SLOT_MED_AI:
			return TheGameText->fetch( "GUI:MediumAI" );
		case SLOT_BRUTAL_AI:
			return TheGameText->fetch( "GUI:HardAI" );
		default:
			return slot->getName();
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
static UnicodeString getFactionText( const GameSlot *slot, Bool wasRandom, Bool knownFactions )
{
	const Int index = slot->getPlayerTemplate();
	if( index == PLAYERTEMPLATE_OBSERVER )
	{
		return TheGameText->fetch( "GUI:Observer" );
	}
	if( IsRandomPlayerTemplate( index ) )
	{
		return TheGameText->fetch( "GUI:Random" );
	}
	if( !knownFactions )
	{
		return TheGameText->FETCH_OR_SUBSTITUTE( "GUI:ReplayUnknownFaction", L"Unknown faction" );
	}

	UnicodeString text = ThePlayerTemplateStore->getNthPlayerTemplate( index )->getDisplayName();
	static const WideChar suffix[] = L" General";
	const Int suffixLength = ARRAY_SIZE( suffix ) - 1;
	if( text.getLength() > suffixLength && wcscmp( text.str() + text.getLength() - suffixLength, suffix ) == 0 )
	{
		text.truncateBy( suffixLength );
	}
	if( wasRandom )
	{
		UnicodeString randomText;
		randomText.format( L" (%ls)", TheGameText->FETCH_OR_SUBSTITUTE( "GUI:ReplayRandomFaction", L"random" ).str() );
		text.concat( randomText );
	}
	return text;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
static Bool findStartSpot( const MapMetaData *mapData, Int startPos, Coord2D *spot )
{
	if( mapData == nullptr || startPos < 0 || mapData->m_extent.width() <= 0.0f || mapData->m_extent.height() <= 0.0f )
	{
		return FALSE;
	}
	AsciiString waypoint;
	waypoint.format( "Player_%d_Start", startPos + 1 );
	WaypointMap::const_iterator it = mapData->m_waypoints.find( waypoint );
	if( it == mapData->m_waypoints.end() )
	{
		return FALSE;
	}
	spot->x = ( it->second.x - mapData->m_extent.lo.x ) / mapData->m_extent.width();
	spot->y = 1.0f - ( it->second.y - mapData->m_extent.lo.y ) / mapData->m_extent.height();
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
static void addGroup( const std::vector< Int > &slots, const UnicodeString &title, Bool wide, const ReplayGameInfo &info,
	const RecorderClass::ReplayHeader &header, const Bool *wasRandom, Bool knownFactions, const MapMetaData *mapData )
{
	if( slots.empty() )
	{
		return;
	}

	GameFont *nameFont = playersWindow->winGetFont();
	GameFont *smallFont = getSmallFont();
	Int width, height;
	playersWindow->winGetSize( &width, &height );
	const Int columnWidth = ( width - getColumnGap( width ) ) / 2;
	const Int iconSize = TheWindowManager->winFontHeight( nameFont ) + TheWindowManager->winFontHeight( smallFont );
	const Int maxWidth = columnWidth - getPlayerTextOffset( iconSize );

	teamGroups.push_back( ReplayTeamGroup() );
	ReplayTeamGroup &group = teamGroups.back();
	group.title = makeString( title, smallFont );
	group.wide = wide;

	for( size_t i = 0; i < slots.size(); ++i )
	{
		const GameSlot *slot = info.getConstSlot( slots[i] );
		const Int templateIndex = slot->getPlayerTemplate();

		// the line has room for one remark
		const Bool wasDisconnected = header.playerDiscons[slots[i]];
		UnicodeString faction = getFactionText( slot, wasRandom[slots[i]] && !wasDisconnected, knownFactions );
		if( wasDisconnected )
		{
			UnicodeString disconnected;
			disconnected.format( L", %ls", TheGameText->FETCH_OR_SUBSTITUTE( "GUI:ReplayDisconnected", L"disconnected" ).str() );
			faction.concat( disconnected );
		}

		ReplayPlayerLine player;
		player.name = makeFittedString( getPlayerName( slot ), nameFont, maxWidth );
		player.faction = makeFittedString( faction, smallFont, maxWidth );

		player.icon = nullptr;
		if( templateIndex >= 0 && knownFactions )
		{
			player.icon = ThePlayerTemplateStore->getNthPlayerTemplate( templateIndex )->getSideIconImage();
		}

		const MultiplayerColorDefinition *color = slot->getColor() >= 0 ? TheMultiplayerSettings->getColor( slot->getColor() ) : nullptr;
		player.color = color ? color->getColor() : unknownPlayerColor;

		player.hasSpot = templateIndex != PLAYERTEMPLATE_OBSERVER && findStartSpot( mapData, slot->getStartPos(), &player.spot );
		player.spotText = nullptr;
		if( player.hasSpot && slot->getTeamNumber() >= 0 )
		{
			UnicodeString number;
			number.format( L"%d", slot->getTeamNumber() + 1 );
			player.spotText = makeString( number, smallFont );
		}
		group.players.push_back( player );
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void ReplayDetailsShow( const AsciiString &filename, const RecorderClass::ReplayHeader &header, ReplayGameInfo &info, const MapMetaData *mapData,
	const UnicodeString &mapName )
{
	ReplayDetailsClear();
	if( !ReplayDetailsExist() )
	{
		return;
	}

	Bool wasRandom[MAX_SLOTS];
	for( Int i = 0; i < MAX_SLOTS; ++i )
	{
		wasRandom[i] = IsRandomPlayerTemplate( info.getConstSlot( i )->getPlayerTemplate() );
	}
	const Bool knownFactions = isFromSameMod( header.versionString );
	if( knownFactions )
	{
		PreviewRandomSlots( &info, header.originalGameMode == GAME_INTERNET );
	}

	// map
	mapImage = mapData ? getMapPreviewImage( mapData->m_fileName ) : nullptr;
	if( mapImage )
	{
		mapExtent = mapData->m_extent;
	}
	else
	{
		mapMessage = makeString( mapData ? TheGameText->FETCH_OR_SUBSTITUTE( "GUI:ReplayNoPreview", L"No map preview" ) :
			TheGameText->FETCH_OR_SUBSTITUTE( "GUI:ReplayMapNotInstalled", L"Map not installed" ), getSmallFont() );
	}
	setText( DETAILS_MAP, mapName );

	// facts
	showLength( filename, header );
	setText( DETAILS_PLAYED_LABEL, TheGameText->FETCH_OR_SUBSTITUTE( "GUI:ReplayPlayed", L"Played" ) );
	UnicodeString played;
	played.format( L"%ls %ls", getUnicodeTimeBuffer( header.timeVal ).str(), getUnicodeDateBuffer( header.timeVal ).str() );
	setText( DETAILS_PLAYED, played );
	setText( DETAILS_VERSION_LABEL, TheGameText->FETCH_OR_SUBSTITUTE( "GUI:ReplayVersion", L"Version" ) );
	static const WideChar versionPrefix[] = L"Version ";
	const size_t prefixLength = ARRAY_SIZE( versionPrefix ) - 1;
	const Bool hasPrefix = wcsncmp( header.versionString.str(), versionPrefix, prefixLength ) == 0;
	setText( DETAILS_VERSION, UnicodeString( header.versionString.str() + ( hasPrefix ? prefixLength : 0 ) ) );

	if( mapData == nullptr )
	{
		setText( DETAILS_NOTE, TheGameText->FETCH_OR_SUBSTITUTE( "GUI:ReplayNoteNoMap", L"Install the map to watch this replay" ) );
	}
	else if( header.desyncGame )
	{
		setText( DETAILS_NOTE, TheGameText->FETCH_OR_SUBSTITUTE( "GUI:ReplayNoteDesync", L"This match went out of sync" ) );
	}
	else if( mapData->m_CRC != info.getMapCRC() )
	{
		setText( DETAILS_NOTE, TheGameText->FETCH_OR_SUBSTITUTE( "GUI:ReplayNoteOtherMap", L"Recorded on another version of the map" ) );
	}

	// players
	std::vector< Int > teams[MAX_SLOTS];
	std::vector< Int > randomTeams;
	std::vector< Int > noTeam;
	std::vector< Int > observers;
	for( Int i = 0; i < MAX_SLOTS; ++i )
	{
		const GameSlot *slot = info.getConstSlot( i );
		if( !slot->isOccupied() )
		{
			continue;
		}
		const Int team = slot->getTeamNumber();
		if( slot->getPlayerTemplate() == PLAYERTEMPLATE_OBSERVER )
		{
			observers.push_back( i );
		}
		else if( team >= 0 && team < MAX_SLOTS )
		{
			teams[team].push_back( i );
		}
		else if( team == SLOT_TEAM_RANDOM )
		{
			randomTeams.push_back( i );
		}
		else
		{
			noTeam.push_back( i );
		}
	}
	for( Int t = 0; t < MAX_SLOTS; ++t )
	{
		UnicodeString title;
		title.format( L"%ls %d", TheGameText->fetch( "GUI:Team" ).str(), t + 1 );
		addGroup( teams[t], title, FALSE, info, header, wasRandom, knownFactions, mapData );
	}
	addGroup( randomTeams, TheGameText->FETCH_OR_SUBSTITUTE( "GUI:ReplayRandomTeams", L"Random teams" ), TRUE, info, header, wasRandom, knownFactions, mapData );
	addGroup( noTeam, TheGameText->FETCH_OR_SUBSTITUTE( "GUI:ReplayNoTeam", L"No team" ), TRUE, info, header, wasRandom, knownFactions, mapData );
	addGroup( observers, TheGameText->FETCH_OR_SUBSTITUTE( "GUI:ReplayObservers", L"Observers" ), TRUE, info, header, wasRandom, knownFactions, mapData );
}
