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

#include "dx8compat.h"

// Runs the Direct3D calls of the game on a thread of their own. The device it makes records each call and returns at once,
// and the thread replays the calls in order. A call that has to answer waits until the thread caught up.
class RenderThreadClass
{
public:
	// Takes effect with the next device. Off unless the game asks for it. CONTRA_RENDERTHREAD=0 keeps it off.
	static void Set_Enabled(bool enabled) { Enabled = enabled; }
	static bool Is_Enabled();

#if defined(BUILD_WITH_D3D9)
	// Returns a device that owns the given one, which must be created with D3DCREATE_MULTITHREADED.
	static IDirect3DDevice9Ex * Wrap_Device(IDirect3DDevice9Ex * device);

	// Copies the data now and writes it in order with the recorded calls. Returns false if the device has no thread.
	static bool Upload_Buffer(IDirect3DVertexBuffer9 * buffer, unsigned offset, const void * data, unsigned size);

	// Keeps the texture alive while DX8Wrapper remembers it as bound to the stage, without a reference for each bind.
	// Returns false if the device has no thread, and the caller has to hold the reference.
	static bool Hold_Cached_Texture(unsigned stage, IDirect3DBaseTexture9 * texture);

	// The bound depth surface without a reference, or null if it is not known.
	static IDirect3DSurface9 * Peek_Depth_Surface();
#endif

	// Waits for the texture uploads recorded so far, before their system memory source is written again.
	static void Wait_For_Uploads();

	// In low latency mode, waits until the last frame is presented. Call it right before reading the window's messages, every frame.
	static void Wait_Before_Input();

private:
	static bool Enabled;
};

#if defined(BUILD_WITH_D3D9)
// Writes the first rows of a dynamic texture in order with the recorded calls, and leaves the rest of it undefined. The data has no gaps between rows.
bool Update_Dynamic_Texture(IDirect3DTexture9 * texture, const void * data, unsigned row_size, unsigned rows);
#endif
