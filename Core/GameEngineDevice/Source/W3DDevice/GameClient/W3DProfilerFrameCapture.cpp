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

#include "Lib/Profile.h"

#include <Utility/algorithm_adapter.h>

#ifdef PROFILER_ENABLED

#include "W3DDevice/GameClient/W3DProfilerFrameCapture.h"

#include "WW3D2/dx8wrapper.h"
#include "WW3D2/surfaceclass.h"
#include "WW3D2/texture.h"
#include "WW3D2/ww3d.h"
#include "WW3D2/ww3dformat.h"
#include "WWMath/wwmath.h"
#include <cstring>

W3DProfilerFrameCapture::W3DProfilerFrameCapture()
{
}

W3DProfilerFrameCapture::~W3DProfilerFrameCapture()
{
	if (m_swizzleShader)
	{
		DX8_DELETE_PIXEL_SHADER(DX8Wrapper::_Get_D3D_Device8(), m_swizzleShader);
		m_swizzleShader = 0;
	}
}

bool W3DProfilerFrameCapture::ShouldReuseLastCapture(UnsignedInt currentTimeMs) const
{
	return PROFILER_FRAME_IMAGE_INTERVAL_MS > 0 &&
		currentTimeMs - m_lastCaptureTimeMs < PROFILER_FRAME_IMAGE_INTERVAL_MS &&
		!m_lastCapturePixels.empty();
}

void W3DProfilerFrameCapture::Capture(UnsignedInt displayWidth, UnsignedInt displayHeight)
{
	if (!PROFILER_IS_CONNECTED)
		return;

	// the profiler expects an image every render frame. resend the last capture if we're inside the capture interval.
	const UnsignedInt currentTimeMs = WW3D::Get_Logic_Time_Milliseconds();
	if (ShouldReuseLastCapture(currentTimeMs))
	{
		PROFILER_FRAME_IMAGE(m_lastCapturePixels.data(), PROFILER_FRAME_IMAGE_SIZE, m_lastCaptureHeight, 0, false);
		return;
	}

	// D3D9 scales the frame with StretchRect and swaps BGRA to RGBA on the CPU, so it needs no D3DX shader.
	SurfaceClass *backBuffer = DX8Wrapper::_Get_DX8_Back_Buffer();
	if (!backBuffer)
	{
		return;
	}

	IDirect3DDevice8 *device = DX8Wrapper::_Get_D3D_Device8();
	IDirect3DSurface8 *source = backBuffer->Peek_D3D_Surface();
	D3DSURFACE_DESC sourceDesc;
	if (FAILED(source->GetDesc(&sourceDesc)) || (sourceDesc.Format != D3DFMT_X8R8G8B8 && sourceDesc.Format != D3DFMT_A8R8G8B8))
	{
		REF_PTR_RELEASE(backBuffer);
		return;
	}

	const Real aspectRatio = (Real)displayHeight / (Real)displayWidth;
	const UnsignedInt imageHeight = min((int)WWMath::Roundf(PROFILER_FRAME_IMAGE_SIZE * aspectRatio), PROFILER_FRAME_IMAGE_SIZE);

	// StretchRect cannot resolve multisampling and scale at once, so a multisampled frame resolves at full size first.
	IDirect3DSurface8 *resolved = nullptr;
	IDirect3DSurface8 *scaled = nullptr;
	IDirect3DSurface8 *readback = nullptr;
	IDirect3DSurface8 *scaleFrom = source;
	Bool copied = TRUE;
	if (sourceDesc.MultiSampleType != D3DMULTISAMPLE_NONE)
	{
		copied = SUCCEEDED(device->CreateRenderTarget(sourceDesc.Width, sourceDesc.Height, sourceDesc.Format, D3DMULTISAMPLE_NONE, 0, FALSE, &resolved, nullptr))
			&& SUCCEEDED(device->StretchRect(source, nullptr, resolved, nullptr, D3DTEXF_NONE));
		scaleFrom = resolved;
	}
	copied = copied
		&& SUCCEEDED(device->CreateRenderTarget(PROFILER_FRAME_IMAGE_SIZE, imageHeight, sourceDesc.Format, D3DMULTISAMPLE_NONE, 0, FALSE, &scaled, nullptr))
		&& SUCCEEDED(device->CreateOffscreenPlainSurface(PROFILER_FRAME_IMAGE_SIZE, imageHeight, sourceDesc.Format, D3DPOOL_SYSTEMMEM, &readback, nullptr))
		&& SUCCEEDED(device->StretchRect(scaleFrom, nullptr, scaled, nullptr, D3DTEXF_LINEAR))
		&& SUCCEEDED(device->GetRenderTargetData(scaled, readback));
	REF_PTR_RELEASE(backBuffer);

	D3DLOCKED_RECT locked;
	if (copied && SUCCEEDED(readback->LockRect(&locked, nullptr, D3DLOCK_READONLY)))
	{
		const size_t rowBytes = (size_t)PROFILER_FRAME_IMAGE_SIZE * 4;
		m_lastCaptureHeight = imageHeight;
		m_lastCapturePixels.resize(rowBytes * imageHeight);
		for (UnsignedInt row = 0; row < imageHeight; ++row)
		{
			const UnsignedByte *from = static_cast<const UnsignedByte *>(locked.pBits) + row * locked.Pitch;
			UnsignedByte *to = m_lastCapturePixels.data() + row * rowBytes;
			for (UnsignedInt column = 0; column < PROFILER_FRAME_IMAGE_SIZE; ++column)
			{
				to[column * 4 + 0] = from[column * 4 + 2];
				to[column * 4 + 1] = from[column * 4 + 1];
				to[column * 4 + 2] = from[column * 4 + 0];
				to[column * 4 + 3] = 255;
			}
		}
		readback->UnlockRect();

		PROFILER_FRAME_IMAGE(m_lastCapturePixels.data(), PROFILER_FRAME_IMAGE_SIZE, m_lastCaptureHeight, 0, false);
		m_lastCaptureTimeMs = currentTimeMs;
	}

	if (readback)
	{
		readback->Release();
	}
	if (scaled)
	{
		scaled->Release();
	}
	if (resolved)
	{
		resolved->Release();
	}
}

#endif // PROFILER_ENABLED
