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
// FILE: ReplayDetails.h
// Description: Panel of the replay menu showing the map, length and teams of the selected replay
///////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "Common/Recorder.h"

class GameWindow;
class MapMetaData;

/// Finds the panel's windows. Without them in the layout the other functions do nothing.
void ReplayDetailsInit( GameWindow *parent );
void ReplayDetailsShutdown();

Bool ReplayDetailsExist();
void ReplayDetailsClear();

/// Fills the panel. Random factions, colors and start spots of `info` are replaced by the ones the match drew.
void ReplayDetailsShow( const AsciiString &filename, const RecorderClass::ReplayHeader &header, ReplayGameInfo &info, const MapMetaData *mapData,
	const UnicodeString &mapName );
