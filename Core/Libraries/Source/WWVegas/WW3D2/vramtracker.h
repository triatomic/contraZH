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

#pragma once

// Counts the video memory of live D3D9 resources in cheat builds, by hooking the device's creation calls. Does nothing in other builds.
class VramTrackerClass
{
public:
	enum { LARGEST_COUNT = 20, MAX_SUMMARY_LENGTH = 1024 };

	static void Attach_Device();
	static void Release_Device();

	// Names a resource in the list of the largest ones. The label must be a literal.
	static void Set_Label(const void * resource, const char * label);

	// Logs the totals once a minute.
	static void End_Frame();

	// Writes one line per category for the overlay.
	static void Get_Summary(char * buffer, int size);

	// Logs the largest textures and render targets. Returns how many were listed.
	static int Log_Largest();
};
