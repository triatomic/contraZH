/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2026 TheSuperHackers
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

///////////////////////////////////////////////////////////////////////////////

#pragma once

#include <cstdint>
#include <string>

// Releases with no logic change share a logic generation, so a replay of one plays on another. The service keeps the
// table and the client keeps the last copy it read, so replays play offline too.
namespace GenOnlineReplayGenerations
{
// Reads the table from the service and stores it, until one read of this process succeeds. It never waits for the answer.
void FetchOnce(const std::string& origin);

// TRUE when both pairs of checksums belong to releases of the same logic generation.
bool SameGeneration(uint32_t replayExeCRC, uint32_t replayIniCRC, uint32_t gameExeCRC, uint32_t gameIniCRC);
}
