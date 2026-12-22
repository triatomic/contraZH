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

#include "renderthread.h"

#include <stdlib.h>
#include <thread>

bool RenderThreadClass::Enabled = false;

bool RenderThreadClass::Is_Enabled()
{
	const char * value = getenv("CONTRA_RENDERTHREAD");
	return Enabled && (value == nullptr || atoi(value) != 0) && std::thread::hardware_concurrency() >= 4;
}

#if defined(BUILD_WITH_D3D9)

#include <atomic>
#include <mutex>
#include <new>
#include <string.h>
#include <type_traits>
#include <unordered_map>

#include "WWDebug/wwdebug.h"

namespace
{

// Memory for buffer writes on their way to the thread. Blocks go back to a list by size, so a frame allocates nothing.
class StagingClass
{
public:
	struct BlockStruct
	{
		BlockStruct * Next;
		unsigned Class;

		void * Data() { return this + 1; }
	};

	~StagingClass()
	{
		for (int i = 0; i < CLASS_COUNT; ++i)
		{
			while (Free_List[i] != nullptr)
			{
				BlockStruct * block = Free_List[i];
				Free_List[i] = block->Next;
				free(block);
			}
		}
	}

	BlockStruct * Get(unsigned size)
	{
		unsigned index = 0;
		while (index < CLASS_COUNT - 1 && (MIN_SIZE << index) < size)
		{
			++index;
		}
		{
			std::lock_guard<std::mutex> lock(Mutex);
			if (Free_List[index] != nullptr)
			{
				BlockStruct * block = Free_List[index];
				Free_List[index] = block->Next;
				return block;
			}
		}
		BlockStruct * block = (BlockStruct *)malloc(sizeof(BlockStruct) + (size_t)(MIN_SIZE << index));
		if (block != nullptr)
		{
			block->Class = index;
		}
		return block;
	}

	void Put(BlockStruct * block)
	{
		std::lock_guard<std::mutex> lock(Mutex);
		block->Next = Free_List[block->Class];
		Free_List[block->Class] = block;
	}

private:
	static const unsigned MIN_SIZE = 4096;
	enum { CLASS_COUNT = 16 };

	std::mutex Mutex;
	BlockStruct * Free_List[CLASS_COUNT] = {};
};

// Holds one reference to each object that recorded calls use, until no call used it for a while.
// References of a multithreaded device take its lock, so one for each call would wait for the thread.
class KeepAliveClass
{
public:
	void Use(IUnknown * object)
	{
		RecentStruct & recent = Recent[((size_t)object >> 5) % RECENT_COUNT];
		if (recent.Object == object && recent.Frame == Frame)
		{
			return;
		}
		recent.Object = object;
		recent.Frame = Frame;
		const std::pair<std::unordered_map<IUnknown *, unsigned>::iterator, bool> entry = Objects.insert(std::make_pair(object, Frame));
		if (entry.second)
		{
			object->AddRef();
		}
		entry.first->second = Frame;
	}

	// Returns true if objects are due for release.
	bool End_Frame() { return ++Frame % UNUSED_FRAMES == 0; }

	void Release_Unused()
	{
		for (std::unordered_map<IUnknown *, unsigned>::iterator it = Objects.begin(); it != Objects.end();)
		{
			if (Frame - it->second > UNUSED_FRAMES)
			{
				it->first->Release();
				it = Objects.erase(it);
			}
			else
			{
				++it;
			}
		}
	}

	void Release_All()
	{
		for (std::unordered_map<IUnknown *, unsigned>::iterator it = Objects.begin(); it != Objects.end(); ++it)
		{
			it->first->Release();
		}
		Objects.clear();
		memset(Recent, 0, sizeof(Recent));
	}

private:
	struct RecentStruct
	{
		IUnknown * Object;
		unsigned Frame;
	};

	// The thread is at most one frame behind, so an object unused for longer is in no recorded call.
	static const unsigned UNUSED_FRAMES = 30;
	enum { RECENT_COUNT = 1024 };

	std::unordered_map<IUnknown *, unsigned> Objects;
	RecentStruct Recent[RECENT_COUNT] = {};
	unsigned Frame = 0;
};

class DeviceClass;

// A vertex or index buffer whose discarding and appending locks write to staging memory. Other locks wait for the thread.
template <typename Interface, typename Desc>
class BufferClass : public Interface
{
public:
	BufferClass(DeviceClass * device, Interface * buffer, UINT length) : Device(device), Buffer(buffer), Length(length) {}

	Interface * Peek() const { return Buffer; }

	virtual HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void ** object) override
	{
		if (riid != __uuidof(Interface) && riid != __uuidof(IDirect3DResource9) && riid != __uuidof(IUnknown))
		{
			*object = nullptr;
			return E_NOINTERFACE;
		}
		AddRef();
		*object = this;
		return S_OK;
	}
	virtual ULONG STDMETHODCALLTYPE AddRef() override { return ++References; }
	virtual ULONG STDMETHODCALLTYPE Release() override
	{
		const ULONG references = --References;
		if (references == 0)
		{
			// The device keeps the real buffer alive for the recorded calls.
			Buffer->Release();
			delete this;
		}
		return references;
	}

	virtual HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9 ** device) override;
	virtual HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID guid, const void * data, DWORD size, DWORD flags) override { return Buffer->SetPrivateData(guid, data, size, flags); }
	virtual HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID guid, void * data, DWORD * size) override { return Buffer->GetPrivateData(guid, data, size); }
	virtual HRESULT STDMETHODCALLTYPE FreePrivateData(REFGUID guid) override { return Buffer->FreePrivateData(guid); }
	virtual DWORD STDMETHODCALLTYPE SetPriority(DWORD priority) override { return Buffer->SetPriority(priority); }
	virtual DWORD STDMETHODCALLTYPE GetPriority() override { return Buffer->GetPriority(); }
	virtual void STDMETHODCALLTYPE PreLoad() override { Buffer->PreLoad(); }
	virtual D3DRESOURCETYPE STDMETHODCALLTYPE GetType() override { return Buffer->GetType(); }
	virtual HRESULT STDMETHODCALLTYPE GetDesc(Desc * desc) override { return Buffer->GetDesc(desc); }

	virtual HRESULT STDMETHODCALLTYPE Lock(UINT offset, UINT size, void ** data, DWORD flags) override;
	virtual HRESULT STDMETHODCALLTYPE Unlock() override;

private:
	virtual ~BufferClass() {}

	DeviceClass * Device;
	Interface * Buffer;
	UINT Length;
	std::atomic<ULONG> References{1};

	StagingClass::BlockStruct * Block = nullptr;	// the open staged lock
	UINT LockOffset = 0;
	UINT LockSize = 0;
	DWORD LockFlags = 0;
};

typedef BufferClass<IDirect3DVertexBuffer9, D3DVERTEXBUFFER_DESC> RecordedVertexBuffer;
typedef BufferClass<IDirect3DIndexBuffer9, D3DINDEXBUFFER_DESC> RecordedIndexBuffer;

// The game never uses state blocks, which would change states behind the copies kept here.
class DeviceClass : public IDirect3DDevice9Ex
{
public:
	explicit DeviceClass(IDirect3DDevice9Ex * device) : Device(device)
	{
		Ring = (char *)_aligned_malloc(RING_SIZE, ALIGNMENT);
		WakeEvent = CreateEvent(nullptr, FALSE, FALSE, nullptr);
		DoneEvent = CreateEvent(nullptr, FALSE, FALSE, nullptr);
		Thread = std::thread([this] { Run(); });
	}

	// Records a call. It runs on the thread as call(device, copy of data).
	template <typename Call>
	void Push(const Call & call, const void * data = nullptr, unsigned size = 0)
	{
		WWASSERT(GetCurrentThreadId() == OwnerThread);
		static_assert(std::is_trivially_destructible<Call>::value, "nothing destroys a recorded call");
		const unsigned call_size = Align(sizeof(Call));
		const unsigned total = sizeof(HeaderStruct) + call_size + Align(size);
		if (total > RING_SIZE / 4)
		{
			Sync();
			call(Device, data);
			return;
		}

		char * at = Reserve(total);
		HeaderStruct * header = (HeaderStruct *)at;
		header->Run = &Run_Call<Call>;
		header->Size = total;
		new (at + sizeof(HeaderStruct)) Call(call);
		if (size != 0)
		{
			memcpy(at + sizeof(HeaderStruct) + call_size, data, size);
		}
		Position += total;
		if (Position - Written.load(std::memory_order_relaxed) >= PUBLISH_BYTES)
		{
			Publish();
		}
	}

	void Sync()
	{
		Wait_For(Position);
	}

	void Wait_For_Uploads()
	{
		Wait_For(LastUpload);
	}

	bool Hold_Cached_Texture(unsigned stage, IDirect3DBaseTexture9 * texture)
	{
		WWASSERT(stage < CACHED_COUNT);
		CachedTextures[stage] = texture;
		if (texture != nullptr)
		{
			Kept.Use(texture);
		}
		return true;
	}

	IDirect3DSurface9 * Peek_Depth_Surface() const { return DepthKnown ? Depth : nullptr; }

	StagingClass & Get_Staging() { return Staging; }
	void Keep_Alive(IUnknown * object) { Kept.Use(object); }

	virtual HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void ** object) override
	{
		if (riid != __uuidof(IDirect3DDevice9Ex) && riid != __uuidof(IDirect3DDevice9) && riid != __uuidof(IUnknown))
		{
			*object = nullptr;
			return E_NOINTERFACE;
		}
		AddRef();
		*object = this;
		return S_OK;
	}
	virtual ULONG STDMETHODCALLTYPE AddRef() override { return ++References; }
	virtual ULONG STDMETHODCALLTYPE Release() override;

	// These only need the lock of the device itself.
	virtual HRESULT STDMETHODCALLTYPE TestCooperativeLevel() override { return Device->TestCooperativeLevel(); }
	virtual UINT STDMETHODCALLTYPE GetAvailableTextureMem() override { return Device->GetAvailableTextureMem(); }
	virtual HRESULT STDMETHODCALLTYPE GetDirect3D(IDirect3D9 **ppD3D9) override { return Device->GetDirect3D(ppD3D9); }
	virtual HRESULT STDMETHODCALLTYPE GetDeviceCaps(D3DCAPS9 *pCaps) override { return Device->GetDeviceCaps(pCaps); }
	virtual HRESULT STDMETHODCALLTYPE GetDisplayMode(UINT iSwapChain, D3DDISPLAYMODE *pMode) override { return Device->GetDisplayMode(iSwapChain, pMode); }
	virtual HRESULT STDMETHODCALLTYPE GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS *pParameters) override { return Device->GetCreationParameters(pParameters); }
	virtual HRESULT STDMETHODCALLTYPE SetCursorProperties(UINT XHotSpot, UINT YHotSpot, IDirect3DSurface9 *pCursorBitmap) override { return Device->SetCursorProperties(XHotSpot, YHotSpot, pCursorBitmap); }
	virtual void STDMETHODCALLTYPE SetCursorPosition(int X, int Y, DWORD Flags) override { Device->SetCursorPosition(X, Y, Flags); }
	virtual BOOL STDMETHODCALLTYPE ShowCursor(BOOL bShow) override { return Device->ShowCursor(bShow); }
	virtual UINT STDMETHODCALLTYPE GetNumberOfSwapChains() override { return Device->GetNumberOfSwapChains(); }
	virtual HRESULT STDMETHODCALLTYPE GetBackBuffer(UINT iSwapChain, UINT iBackBuffer, D3DBACKBUFFER_TYPE Type, IDirect3DSurface9 **ppBackBuffer) override { return Device->GetBackBuffer(iSwapChain, iBackBuffer, Type, ppBackBuffer); }
	virtual HRESULT STDMETHODCALLTYPE CreateTexture(UINT Width, UINT Height, UINT Levels, DWORD Usage, D3DFORMAT Format, D3DPOOL Pool, IDirect3DTexture9 **ppTexture, HANDLE *pSharedHandle) override { return Device->CreateTexture(Width, Height, Levels, Usage, Format, Pool, ppTexture, pSharedHandle); }
	virtual HRESULT STDMETHODCALLTYPE CreateVolumeTexture(UINT Width, UINT Height, UINT Depth, UINT Levels, DWORD Usage, D3DFORMAT Format, D3DPOOL Pool, IDirect3DVolumeTexture9 **ppVolumeTexture, HANDLE *pSharedHandle) override { return Device->CreateVolumeTexture(Width, Height, Depth, Levels, Usage, Format, Pool, ppVolumeTexture, pSharedHandle); }
	virtual HRESULT STDMETHODCALLTYPE CreateCubeTexture(UINT EdgeLength, UINT Levels, DWORD Usage, D3DFORMAT Format, D3DPOOL Pool, IDirect3DCubeTexture9 **ppCubeTexture, HANDLE *pSharedHandle) override { return Device->CreateCubeTexture(EdgeLength, Levels, Usage, Format, Pool, ppCubeTexture, pSharedHandle); }
	virtual HRESULT STDMETHODCALLTYPE CreateRenderTarget(UINT Width, UINT Height, D3DFORMAT Format, D3DMULTISAMPLE_TYPE MultiSample, DWORD MultisampleQuality, BOOL Lockable, IDirect3DSurface9 **ppSurface, HANDLE *pSharedHandle) override { return Device->CreateRenderTarget(Width, Height, Format, MultiSample, MultisampleQuality, Lockable, ppSurface, pSharedHandle); }
	virtual HRESULT STDMETHODCALLTYPE CreateDepthStencilSurface(UINT Width, UINT Height, D3DFORMAT Format, D3DMULTISAMPLE_TYPE MultiSample, DWORD MultisampleQuality, BOOL Discard, IDirect3DSurface9 **ppSurface, HANDLE *pSharedHandle) override { return Device->CreateDepthStencilSurface(Width, Height, Format, MultiSample, MultisampleQuality, Discard, ppSurface, pSharedHandle); }
	virtual HRESULT STDMETHODCALLTYPE CreateOffscreenPlainSurface(UINT Width, UINT Height, D3DFORMAT Format, D3DPOOL Pool, IDirect3DSurface9 **ppSurface, HANDLE *pSharedHandle) override { return Device->CreateOffscreenPlainSurface(Width, Height, Format, Pool, ppSurface, pSharedHandle); }
	virtual HRESULT STDMETHODCALLTYPE CreateVertexDeclaration(const D3DVERTEXELEMENT9 *pVertexElements, IDirect3DVertexDeclaration9 **ppDecl) override { return Device->CreateVertexDeclaration(pVertexElements, ppDecl); }
	virtual HRESULT STDMETHODCALLTYPE CreateVertexShader(const DWORD *pFunction, IDirect3DVertexShader9 **ppShader) override { return Device->CreateVertexShader(pFunction, ppShader); }
	virtual HRESULT STDMETHODCALLTYPE CreatePixelShader(const DWORD *pFunction, IDirect3DPixelShader9 **ppShader) override { return Device->CreatePixelShader(pFunction, ppShader); }
	virtual HRESULT STDMETHODCALLTYPE CheckDeviceState(HWND hDestinationWindow) override { return Device->CheckDeviceState(hDestinationWindow); }
	virtual HRESULT STDMETHODCALLTYPE CreateRenderTargetEx(UINT Width, UINT Height, D3DFORMAT Format, D3DMULTISAMPLE_TYPE MultiSample, DWORD MultisampleQuality, BOOL Lockable, IDirect3DSurface9 **ppSurface, HANDLE *pSharedHandle, DWORD Usage) override { return Device->CreateRenderTargetEx(Width, Height, Format, MultiSample, MultisampleQuality, Lockable, ppSurface, pSharedHandle, Usage); }
	virtual HRESULT STDMETHODCALLTYPE CreateOffscreenPlainSurfaceEx(UINT Width, UINT Height, D3DFORMAT Format, D3DPOOL Pool, IDirect3DSurface9 **ppSurface, HANDLE *pSharedHandle, DWORD Usage) override { return Device->CreateOffscreenPlainSurfaceEx(Width, Height, Format, Pool, ppSurface, pSharedHandle, Usage); }
	virtual HRESULT STDMETHODCALLTYPE CreateDepthStencilSurfaceEx(UINT Width, UINT Height, D3DFORMAT Format, D3DMULTISAMPLE_TYPE MultiSample, DWORD MultisampleQuality, BOOL Discard, IDirect3DSurface9 **ppSurface, HANDLE *pSharedHandle, DWORD Usage) override { return Device->CreateDepthStencilSurfaceEx(Width, Height, Format, MultiSample, MultisampleQuality, Discard, ppSurface, pSharedHandle, Usage); }
	virtual HRESULT STDMETHODCALLTYPE GetDisplayModeEx(UINT iSwapChain, D3DDISPLAYMODEEX *pMode, D3DDISPLAYROTATION *pRotation) override { return Device->GetDisplayModeEx(iSwapChain, pMode, pRotation); }

	// Rare calls wait for the thread and then go straight to the device.
	virtual HRESULT STDMETHODCALLTYPE EvictManagedResources() override { Sync(); return Device->EvictManagedResources(); }
	virtual HRESULT STDMETHODCALLTYPE CreateAdditionalSwapChain(D3DPRESENT_PARAMETERS *pPresentationParameters, IDirect3DSwapChain9 **pSwapChain) override { Sync(); return Device->CreateAdditionalSwapChain(pPresentationParameters, pSwapChain); }
	virtual HRESULT STDMETHODCALLTYPE GetSwapChain(UINT iSwapChain, IDirect3DSwapChain9 **pSwapChain) override { Sync(); return Device->GetSwapChain(iSwapChain, pSwapChain); }
	virtual HRESULT STDMETHODCALLTYPE GetRasterStatus(UINT iSwapChain, D3DRASTER_STATUS *pRasterStatus) override { Sync(); return Device->GetRasterStatus(iSwapChain, pRasterStatus); }
	virtual HRESULT STDMETHODCALLTYPE SetDialogBoxMode(BOOL bEnableDialogs) override { Sync(); return Device->SetDialogBoxMode(bEnableDialogs); }
	virtual void STDMETHODCALLTYPE SetGammaRamp(UINT iSwapChain, DWORD Flags, const D3DGAMMARAMP *pRamp) override { Sync(); Device->SetGammaRamp(iSwapChain, Flags, pRamp); }
	virtual void STDMETHODCALLTYPE GetGammaRamp(UINT iSwapChain, D3DGAMMARAMP *pRamp) override { Sync(); Device->GetGammaRamp(iSwapChain, pRamp); }
	virtual HRESULT STDMETHODCALLTYPE GetRenderTargetData(IDirect3DSurface9 *pRenderTarget, IDirect3DSurface9 *pDestSurface) override { Sync(); return Device->GetRenderTargetData(pRenderTarget, pDestSurface); }
	virtual HRESULT STDMETHODCALLTYPE GetFrontBufferData(UINT iSwapChain, IDirect3DSurface9 *pDestSurface) override { Sync(); return Device->GetFrontBufferData(iSwapChain, pDestSurface); }
	virtual HRESULT STDMETHODCALLTYPE GetMaterial(D3DMATERIAL9 *pMaterial) override { Sync(); return Device->GetMaterial(pMaterial); }
	virtual HRESULT STDMETHODCALLTYPE GetLight(DWORD Index, D3DLIGHT9 *arg1) override { Sync(); return Device->GetLight(Index, arg1); }
	virtual HRESULT STDMETHODCALLTYPE GetLightEnable(DWORD Index, BOOL *pEnable) override { Sync(); return Device->GetLightEnable(Index, pEnable); }
	virtual HRESULT STDMETHODCALLTYPE GetClipPlane(DWORD Index, float *pPlane) override { Sync(); return Device->GetClipPlane(Index, pPlane); }
	virtual HRESULT STDMETHODCALLTYPE CreateStateBlock(D3DSTATEBLOCKTYPE Type, IDirect3DStateBlock9 **ppSB) override { Sync(); return Device->CreateStateBlock(Type, ppSB); }
	virtual HRESULT STDMETHODCALLTYPE BeginStateBlock() override { Sync(); return Device->BeginStateBlock(); }
	virtual HRESULT STDMETHODCALLTYPE EndStateBlock(IDirect3DStateBlock9 **ppSB) override { Sync(); return Device->EndStateBlock(ppSB); }
	virtual HRESULT STDMETHODCALLTYPE SetClipStatus(const D3DCLIPSTATUS9 *pClipStatus) override { Sync(); return Device->SetClipStatus(pClipStatus); }
	virtual HRESULT STDMETHODCALLTYPE GetClipStatus(D3DCLIPSTATUS9 *pClipStatus) override { Sync(); return Device->GetClipStatus(pClipStatus); }
	virtual HRESULT STDMETHODCALLTYPE GetTexture(DWORD Stage, IDirect3DBaseTexture9 **ppTexture) override { Sync(); return Device->GetTexture(Stage, ppTexture); }
	virtual HRESULT STDMETHODCALLTYPE GetTextureStageState(DWORD Stage, D3DTEXTURESTAGESTATETYPE Type, DWORD *pValue) override { Sync(); return Device->GetTextureStageState(Stage, Type, pValue); }
	virtual HRESULT STDMETHODCALLTYPE GetSamplerState(DWORD Sampler, D3DSAMPLERSTATETYPE Type, DWORD *pValue) override { Sync(); return Device->GetSamplerState(Sampler, Type, pValue); }
	virtual HRESULT STDMETHODCALLTYPE ValidateDevice(DWORD *pNumPasses) override { Sync(); return Device->ValidateDevice(pNumPasses); }
	virtual HRESULT STDMETHODCALLTYPE SetPaletteEntries(UINT PaletteNumber, const PALETTEENTRY *pEntries) override { Sync(); return Device->SetPaletteEntries(PaletteNumber, pEntries); }
	virtual HRESULT STDMETHODCALLTYPE GetPaletteEntries(UINT PaletteNumber, PALETTEENTRY *pEntries) override { Sync(); return Device->GetPaletteEntries(PaletteNumber, pEntries); }
	virtual HRESULT STDMETHODCALLTYPE SetCurrentTexturePalette(UINT PaletteNumber) override { Sync(); return Device->SetCurrentTexturePalette(PaletteNumber); }
	virtual HRESULT STDMETHODCALLTYPE GetCurrentTexturePalette(UINT *PaletteNumber) override { Sync(); return Device->GetCurrentTexturePalette(PaletteNumber); }
	virtual HRESULT STDMETHODCALLTYPE GetScissorRect(RECT *pRect) override { Sync(); return Device->GetScissorRect(pRect); }
	virtual HRESULT STDMETHODCALLTYPE SetSoftwareVertexProcessing(BOOL bSoftware) override { Sync(); return Device->SetSoftwareVertexProcessing(bSoftware); }
	virtual BOOL STDMETHODCALLTYPE GetSoftwareVertexProcessing() override { Sync(); return Device->GetSoftwareVertexProcessing(); }
	virtual HRESULT STDMETHODCALLTYPE SetNPatchMode(float nSegments) override { Sync(); return Device->SetNPatchMode(nSegments); }
	virtual float STDMETHODCALLTYPE GetNPatchMode() override { Sync(); return Device->GetNPatchMode(); }
	virtual HRESULT STDMETHODCALLTYPE GetVertexDeclaration(IDirect3DVertexDeclaration9 **ppDecl) override { Sync(); return Device->GetVertexDeclaration(ppDecl); }
	virtual HRESULT STDMETHODCALLTYPE GetFVF(DWORD *pFVF) override { Sync(); return Device->GetFVF(pFVF); }
	virtual HRESULT STDMETHODCALLTYPE GetVertexShader(IDirect3DVertexShader9 **ppShader) override { Sync(); return Device->GetVertexShader(ppShader); }
	virtual HRESULT STDMETHODCALLTYPE GetVertexShaderConstantF(UINT StartRegister, float *pConstantData, UINT Vector4fCount) override { Sync(); return Device->GetVertexShaderConstantF(StartRegister, pConstantData, Vector4fCount); }
	virtual HRESULT STDMETHODCALLTYPE SetVertexShaderConstantI(UINT StartRegister, const int *pConstantData, UINT Vector4iCount) override { Sync(); return Device->SetVertexShaderConstantI(StartRegister, pConstantData, Vector4iCount); }
	virtual HRESULT STDMETHODCALLTYPE GetVertexShaderConstantI(UINT StartRegister, int *pConstantData, UINT Vector4iCount) override { Sync(); return Device->GetVertexShaderConstantI(StartRegister, pConstantData, Vector4iCount); }
	virtual HRESULT STDMETHODCALLTYPE SetVertexShaderConstantB(UINT StartRegister, const BOOL *pConstantData, UINT BoolCount) override { Sync(); return Device->SetVertexShaderConstantB(StartRegister, pConstantData, BoolCount); }
	virtual HRESULT STDMETHODCALLTYPE GetVertexShaderConstantB(UINT StartRegister, BOOL *pConstantData, UINT BoolCount) override { Sync(); return Device->GetVertexShaderConstantB(StartRegister, pConstantData, BoolCount); }
	virtual HRESULT STDMETHODCALLTYPE GetStreamSourceFreq(UINT StreamNumber, UINT *pSetting) override { Sync(); return Device->GetStreamSourceFreq(StreamNumber, pSetting); }
	virtual HRESULT STDMETHODCALLTYPE GetPixelShader(IDirect3DPixelShader9 **ppShader) override { Sync(); return Device->GetPixelShader(ppShader); }
	virtual HRESULT STDMETHODCALLTYPE GetPixelShaderConstantF(UINT StartRegister, float *pConstantData, UINT Vector4fCount) override { Sync(); return Device->GetPixelShaderConstantF(StartRegister, pConstantData, Vector4fCount); }
	virtual HRESULT STDMETHODCALLTYPE SetPixelShaderConstantI(UINT StartRegister, const int *pConstantData, UINT Vector4iCount) override { Sync(); return Device->SetPixelShaderConstantI(StartRegister, pConstantData, Vector4iCount); }
	virtual HRESULT STDMETHODCALLTYPE GetPixelShaderConstantI(UINT StartRegister, int *pConstantData, UINT Vector4iCount) override { Sync(); return Device->GetPixelShaderConstantI(StartRegister, pConstantData, Vector4iCount); }
	virtual HRESULT STDMETHODCALLTYPE SetPixelShaderConstantB(UINT StartRegister, const BOOL *pConstantData, UINT BoolCount) override { Sync(); return Device->SetPixelShaderConstantB(StartRegister, pConstantData, BoolCount); }
	virtual HRESULT STDMETHODCALLTYPE GetPixelShaderConstantB(UINT StartRegister, BOOL *pConstantData, UINT BoolCount) override { Sync(); return Device->GetPixelShaderConstantB(StartRegister, pConstantData, BoolCount); }
	virtual HRESULT STDMETHODCALLTYPE DrawRectPatch(UINT Handle, const float *pNumSegs, const D3DRECTPATCH_INFO *pRectPatchInfo) override { Sync(); return Device->DrawRectPatch(Handle, pNumSegs, pRectPatchInfo); }
	virtual HRESULT STDMETHODCALLTYPE DrawTriPatch(UINT Handle, const float *pNumSegs, const D3DTRIPATCH_INFO *pTriPatchInfo) override { Sync(); return Device->DrawTriPatch(Handle, pNumSegs, pTriPatchInfo); }
	virtual HRESULT STDMETHODCALLTYPE DeletePatch(UINT Handle) override { Sync(); return Device->DeletePatch(Handle); }
	virtual HRESULT STDMETHODCALLTYPE CreateQuery(D3DQUERYTYPE Type, IDirect3DQuery9 **ppQuery) override { Sync(); return Device->CreateQuery(Type, ppQuery); }
	virtual HRESULT STDMETHODCALLTYPE SetConvolutionMonoKernel(UINT width, UINT height, float *rows, float *columns) override { Sync(); return Device->SetConvolutionMonoKernel(width, height, rows, columns); }
	virtual HRESULT STDMETHODCALLTYPE GetGPUThreadPriority(INT *pPriority) override { Sync(); return Device->GetGPUThreadPriority(pPriority); }
	virtual HRESULT STDMETHODCALLTYPE SetGPUThreadPriority(INT Priority) override { Sync(); return Device->SetGPUThreadPriority(Priority); }
	virtual HRESULT STDMETHODCALLTYPE WaitForVBlank(UINT iSwapChain) override { Sync(); return Device->WaitForVBlank(iSwapChain); }
	virtual HRESULT STDMETHODCALLTYPE CheckResourceResidency(IDirect3DResource9 **pResourceArray, UINT32 NumResources) override { Sync(); return Device->CheckResourceResidency(pResourceArray, NumResources); }
	// At a latency of one the game also waits for its own frame to reach the driver.
	virtual HRESULT STDMETHODCALLTYPE SetMaximumFrameLatency(UINT latency) override
	{
		LowLatency = latency == 1;
		Sync();
		return Device->SetMaximumFrameLatency(latency);
	}
	virtual HRESULT STDMETHODCALLTYPE GetMaximumFrameLatency(UINT *pMaxLatency) override { Sync(); return Device->GetMaximumFrameLatency(pMaxLatency); }

	virtual HRESULT STDMETHODCALLTYPE Reset(D3DPRESENT_PARAMETERS * parameters) override
	{
		Sync();
		Forget_State();
		return Device->Reset(parameters);
	}
	virtual HRESULT STDMETHODCALLTYPE ResetEx(D3DPRESENT_PARAMETERS * parameters, D3DDISPLAYMODEEX * mode) override
	{
		Sync();
		Forget_State();
		return Device->ResetEx(parameters, mode);
	}

	virtual HRESULT STDMETHODCALLTYPE Present(const RECT * source, const RECT * target, HWND window, const RGNDATA * dirty) override
	{
		return PresentEx(source, target, window, dirty, 0);
	}
	// The result is that of the last frame the thread finished. The thread never falls more than one frame behind.
	virtual HRESULT STDMETHODCALLTYPE PresentEx(const RECT * source, const RECT * target, HWND window, const RGNDATA * dirty, DWORD flags) override
	{
		if (source != nullptr || target != nullptr || dirty != nullptr)
		{
			Sync();
			return Device->PresentEx(source, target, window, dirty, flags);
		}
		Push([this, window, flags](IDirect3DDevice9Ex * device, const void *)
		{
			const HRESULT hr = device->PresentEx(nullptr, nullptr, window, nullptr, flags);
			if (hr != S_OK)
			{
				PresentResult = hr;
			}
		});
		Publish();
		Wait_For(LastPresent);
		LastPresent = Position;
		if (LowLatency)
		{
			Sync();
		}
		if (Kept.End_Frame())
		{
			Release_Unused();
		}
		return PresentResult.exchange(S_OK);
	}

	virtual HRESULT STDMETHODCALLTYPE CreateVertexBuffer(UINT length, DWORD usage, DWORD fvf, D3DPOOL pool, IDirect3DVertexBuffer9 ** buffer, HANDLE * shared) override
	{
		IDirect3DVertexBuffer9 * real = nullptr;
		const HRESULT hr = Device->CreateVertexBuffer(length, usage, fvf, pool, &real, shared);
		*buffer = SUCCEEDED(hr) ? new RecordedVertexBuffer(this, real, length) : nullptr;
		return hr;
	}
	virtual HRESULT STDMETHODCALLTYPE CreateIndexBuffer(UINT length, DWORD usage, D3DFORMAT format, D3DPOOL pool, IDirect3DIndexBuffer9 ** buffer, HANDLE * shared) override
	{
		IDirect3DIndexBuffer9 * real = nullptr;
		const HRESULT hr = Device->CreateIndexBuffer(length, usage, format, pool, &real, shared);
		*buffer = SUCCEEDED(hr) ? new RecordedIndexBuffer(this, real, length) : nullptr;
		return hr;
	}

	virtual HRESULT STDMETHODCALLTYPE UpdateSurface(IDirect3DSurface9 * source, const RECT * source_rect, IDirect3DSurface9 * target, const POINT * target_point) override
	{
		const RECT rect = source_rect != nullptr ? *source_rect : RECT();
		const POINT point = target_point != nullptr ? *target_point : POINT();
		const bool has_rect = source_rect != nullptr;
		const bool has_point = target_point != nullptr;
		Keep_Alive(source);
		Keep_Alive(target);
		Push([=](IDirect3DDevice9Ex * device, const void *)
		{
			device->UpdateSurface(source, has_rect ? &rect : nullptr, target, has_point ? &point : nullptr);
		});
		LastUpload = Position;
		return D3D_OK;
	}
	virtual HRESULT STDMETHODCALLTYPE UpdateTexture(IDirect3DBaseTexture9 * source, IDirect3DBaseTexture9 * target) override
	{
		Keep_Alive(source);
		Keep_Alive(target);
		Push([=](IDirect3DDevice9Ex * device, const void *)
		{
			device->UpdateTexture(source, target);
		});
		LastUpload = Position;
		return D3D_OK;
	}
	virtual HRESULT STDMETHODCALLTYPE StretchRect(IDirect3DSurface9 * source, const RECT * source_rect, IDirect3DSurface9 * target, const RECT * target_rect, D3DTEXTUREFILTERTYPE filter) override
	{
		const RECT from = source_rect != nullptr ? *source_rect : RECT();
		const RECT to = target_rect != nullptr ? *target_rect : RECT();
		const bool has_from = source_rect != nullptr;
		const bool has_to = target_rect != nullptr;
		Keep_Alive(source);
		Keep_Alive(target);
		Push([=](IDirect3DDevice9Ex * device, const void *)
		{
			device->StretchRect(source, has_from ? &from : nullptr, target, has_to ? &to : nullptr, filter);
		});
		return D3D_OK;
	}
	virtual HRESULT STDMETHODCALLTYPE ColorFill(IDirect3DSurface9 * surface, const RECT * area, D3DCOLOR color) override
	{
		const RECT rect = area != nullptr ? *area : RECT();
		const bool has_rect = area != nullptr;
		Keep_Alive(surface);
		Push([=](IDirect3DDevice9Ex * device, const void *)
		{
			device->ColorFill(surface, has_rect ? &rect : nullptr, color);
		});
		return D3D_OK;
	}

	virtual HRESULT STDMETHODCALLTYPE SetRenderTarget(DWORD index, IDirect3DSurface9 * target) override
	{
		if (index >= TARGET_COUNT || (index == 0 && target == nullptr))
		{
			return D3DERR_INVALIDCALL;
		}
		Targets[index] = target;
		TargetKnown[index] = true;
		if (index == 0)
		{
			// The device sets the viewport to the whole target.
			D3DSURFACE_DESC desc;
			target->GetDesc(&desc);
			const D3DVIEWPORT9 viewport = { 0, 0, desc.Width, desc.Height, 0.0f, 1.0f };
			Viewport = viewport;
			ViewportKnown = true;
		}
		Push_Object(target, [=](IDirect3DDevice9Ex * device) { device->SetRenderTarget(index, target); });
		return D3D_OK;
	}
	virtual HRESULT STDMETHODCALLTYPE GetRenderTarget(DWORD index, IDirect3DSurface9 ** target) override
	{
		if (index >= TARGET_COUNT)
		{
			return D3DERR_INVALIDCALL;
		}
		if (!TargetKnown[index])
		{
			Sync();
			Device->GetRenderTarget(index, &Targets[index]);
			Keep_Queried(Targets[index]);
			TargetKnown[index] = true;
		}
		*target = Targets[index];
		if (*target == nullptr)
		{
			return D3DERR_NOTFOUND;
		}
		(*target)->AddRef();
		return D3D_OK;
	}
	virtual HRESULT STDMETHODCALLTYPE SetDepthStencilSurface(IDirect3DSurface9 * surface) override
	{
		Depth = surface;
		DepthKnown = true;
		Push_Object(surface, [=](IDirect3DDevice9Ex * device) { device->SetDepthStencilSurface(surface); });
		return D3D_OK;
	}
	virtual HRESULT STDMETHODCALLTYPE GetDepthStencilSurface(IDirect3DSurface9 ** surface) override
	{
		if (!DepthKnown)
		{
			Sync();
			Device->GetDepthStencilSurface(&Depth);
			Keep_Queried(Depth);
			DepthKnown = true;
		}
		*surface = Depth;
		if (Depth == nullptr)
		{
			return D3DERR_NOTFOUND;
		}
		Depth->AddRef();
		return D3D_OK;
	}

	virtual HRESULT STDMETHODCALLTYPE BeginScene() override
	{
		Push([](IDirect3DDevice9Ex * device, const void *) { device->BeginScene(); });
		return D3D_OK;
	}
	virtual HRESULT STDMETHODCALLTYPE EndScene() override
	{
		Push([](IDirect3DDevice9Ex * device, const void *) { device->EndScene(); });
		return D3D_OK;
	}
	virtual HRESULT STDMETHODCALLTYPE Clear(DWORD count, const D3DRECT * rects, DWORD flags, D3DCOLOR color, float z, DWORD stencil) override
	{
		Push([=](IDirect3DDevice9Ex * device, const void * data)
		{
			device->Clear(count, count != 0 ? (const D3DRECT *)data : nullptr, flags, color, z, stencil);
		}, rects, count * sizeof(D3DRECT));
		return D3D_OK;
	}

	virtual HRESULT STDMETHODCALLTYPE SetTransform(D3DTRANSFORMSTATETYPE state, const D3DMATRIX * matrix) override
	{
		const D3DMATRIX value = *matrix;
		if (state < TRANSFORM_COUNT)
		{
			Transforms[state] = value;
			TransformKnown[state] = true;
		}
		Push([=](IDirect3DDevice9Ex * device, const void *) { device->SetTransform(state, &value); });
		return D3D_OK;
	}
	virtual HRESULT STDMETHODCALLTYPE GetTransform(D3DTRANSFORMSTATETYPE state, D3DMATRIX * matrix) override
	{
		if (state >= TRANSFORM_COUNT || !TransformKnown[state])
		{
			Sync();
			return Device->GetTransform(state, matrix);
		}
		*matrix = Transforms[state];
		return D3D_OK;
	}
	virtual HRESULT STDMETHODCALLTYPE MultiplyTransform(D3DTRANSFORMSTATETYPE state, const D3DMATRIX * matrix) override
	{
		Sync();
		if (state < TRANSFORM_COUNT)
		{
			TransformKnown[state] = false;
		}
		return Device->MultiplyTransform(state, matrix);
	}
	virtual HRESULT STDMETHODCALLTYPE SetViewport(const D3DVIEWPORT9 * viewport) override
	{
		const D3DVIEWPORT9 value = *viewport;
		Viewport = value;
		ViewportKnown = true;
		Push([=](IDirect3DDevice9Ex * device, const void *) { device->SetViewport(&value); });
		return D3D_OK;
	}
	virtual HRESULT STDMETHODCALLTYPE GetViewport(D3DVIEWPORT9 * viewport) override
	{
		if (!ViewportKnown)
		{
			Sync();
			return Device->GetViewport(viewport);
		}
		*viewport = Viewport;
		return D3D_OK;
	}
	virtual HRESULT STDMETHODCALLTYPE SetMaterial(const D3DMATERIAL9 * material) override
	{
		const D3DMATERIAL9 value = *material;
		Push([=](IDirect3DDevice9Ex * device, const void *) { device->SetMaterial(&value); });
		return D3D_OK;
	}
	virtual HRESULT STDMETHODCALLTYPE SetLight(DWORD index, const D3DLIGHT9 * light) override
	{
		const D3DLIGHT9 value = *light;
		Push([=](IDirect3DDevice9Ex * device, const void *) { device->SetLight(index, &value); });
		return D3D_OK;
	}
	virtual HRESULT STDMETHODCALLTYPE LightEnable(DWORD index, BOOL enable) override
	{
		Push([=](IDirect3DDevice9Ex * device, const void *) { device->LightEnable(index, enable); });
		return D3D_OK;
	}
	virtual HRESULT STDMETHODCALLTYPE SetClipPlane(DWORD index, const float * plane) override
	{
		Push([=](IDirect3DDevice9Ex * device, const void * data) { device->SetClipPlane(index, (const float *)data); }, plane, 4 * sizeof(float));
		return D3D_OK;
	}
	virtual HRESULT STDMETHODCALLTYPE SetScissorRect(const RECT * area) override
	{
		const RECT rect = *area;
		Push([=](IDirect3DDevice9Ex * device, const void *) { device->SetScissorRect(&rect); });
		return D3D_OK;
	}

	virtual HRESULT STDMETHODCALLTYPE SetRenderState(D3DRENDERSTATETYPE state, DWORD value) override
	{
		if (state < STATE_COUNT)
		{
			States[state] = value;
			StateKnown[state] = true;
		}
		Push([=](IDirect3DDevice9Ex * device, const void *) { device->SetRenderState(state, value); });
		return D3D_OK;
	}
	virtual HRESULT STDMETHODCALLTYPE GetRenderState(D3DRENDERSTATETYPE state, DWORD * value) override
	{
		if (state >= STATE_COUNT)
		{
			return D3DERR_INVALIDCALL;
		}
		if (!StateKnown[state])
		{
			Sync();
			const HRESULT hr = Device->GetRenderState(state, &States[state]);
			if (FAILED(hr))
			{
				return hr;
			}
			StateKnown[state] = true;
		}
		*value = States[state];
		return D3D_OK;
	}
	virtual HRESULT STDMETHODCALLTYPE SetTexture(DWORD stage, IDirect3DBaseTexture9 * texture) override
	{
		Push_Object(texture, [=](IDirect3DDevice9Ex * device) { device->SetTexture(stage, texture); });
		return D3D_OK;
	}
	virtual HRESULT STDMETHODCALLTYPE SetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE type, DWORD value) override
	{
		Push([=](IDirect3DDevice9Ex * device, const void *) { device->SetTextureStageState(stage, type, value); });
		return D3D_OK;
	}
	virtual HRESULT STDMETHODCALLTYPE SetSamplerState(DWORD sampler, D3DSAMPLERSTATETYPE type, DWORD value) override
	{
		Push([=](IDirect3DDevice9Ex * device, const void *) { device->SetSamplerState(sampler, type, value); });
		return D3D_OK;
	}

	virtual HRESULT STDMETHODCALLTYPE SetVertexDeclaration(IDirect3DVertexDeclaration9 * declaration) override
	{
		Push_Object(declaration, [=](IDirect3DDevice9Ex * device) { device->SetVertexDeclaration(declaration); });
		return D3D_OK;
	}
	virtual HRESULT STDMETHODCALLTYPE SetFVF(DWORD fvf) override
	{
		Push([=](IDirect3DDevice9Ex * device, const void *) { device->SetFVF(fvf); });
		return D3D_OK;
	}
	virtual HRESULT STDMETHODCALLTYPE SetVertexShader(IDirect3DVertexShader9 * shader) override
	{
		Push_Object(shader, [=](IDirect3DDevice9Ex * device) { device->SetVertexShader(shader); });
		return D3D_OK;
	}
	virtual HRESULT STDMETHODCALLTYPE SetPixelShader(IDirect3DPixelShader9 * shader) override
	{
		Push_Object(shader, [=](IDirect3DDevice9Ex * device) { device->SetPixelShader(shader); });
		return D3D_OK;
	}
	virtual HRESULT STDMETHODCALLTYPE SetVertexShaderConstantF(UINT first, const float * constants, UINT count) override
	{
		Push([=](IDirect3DDevice9Ex * device, const void * data) { device->SetVertexShaderConstantF(first, (const float *)data, count); },
			constants, count * 4 * sizeof(float));
		return D3D_OK;
	}
	virtual HRESULT STDMETHODCALLTYPE SetPixelShaderConstantF(UINT first, const float * constants, UINT count) override
	{
		Push([=](IDirect3DDevice9Ex * device, const void * data) { device->SetPixelShaderConstantF(first, (const float *)data, count); },
			constants, count * 4 * sizeof(float));
		return D3D_OK;
	}

	virtual HRESULT STDMETHODCALLTYPE SetStreamSource(UINT stream, IDirect3DVertexBuffer9 * buffer, UINT offset, UINT stride) override
	{
		IDirect3DVertexBuffer9 * real = Peek_Real<RecordedVertexBuffer>(buffer);
		Push_Object(real, [=](IDirect3DDevice9Ex * device) { device->SetStreamSource(stream, real, offset, stride); });
		return D3D_OK;
	}
	virtual HRESULT STDMETHODCALLTYPE SetStreamSourceFreq(UINT stream, UINT setting) override
	{
		Push([=](IDirect3DDevice9Ex * device, const void *) { device->SetStreamSourceFreq(stream, setting); });
		return D3D_OK;
	}
	virtual HRESULT STDMETHODCALLTYPE SetIndices(IDirect3DIndexBuffer9 * buffer) override
	{
		IDirect3DIndexBuffer9 * real = Peek_Real<RecordedIndexBuffer>(buffer);
		Push_Object(real, [=](IDirect3DDevice9Ex * device) { device->SetIndices(real); });
		return D3D_OK;
	}
	// The device would answer with its own buffers, which must not reach the game.
	virtual HRESULT STDMETHODCALLTYPE GetStreamSource(UINT, IDirect3DVertexBuffer9 **, UINT *, UINT *) override { return D3DERR_INVALIDCALL; }
	virtual HRESULT STDMETHODCALLTYPE GetIndices(IDirect3DIndexBuffer9 **) override { return D3DERR_INVALIDCALL; }

	virtual HRESULT STDMETHODCALLTYPE DrawPrimitive(D3DPRIMITIVETYPE type, UINT start, UINT count) override
	{
		Push([=](IDirect3DDevice9Ex * device, const void *) { device->DrawPrimitive(type, start, count); });
		return D3D_OK;
	}
	virtual HRESULT STDMETHODCALLTYPE DrawIndexedPrimitive(D3DPRIMITIVETYPE type, INT base, UINT first_vertex, UINT vertex_count, UINT start, UINT count) override
	{
		Push([=](IDirect3DDevice9Ex * device, const void *) { device->DrawIndexedPrimitive(type, base, first_vertex, vertex_count, start, count); });
		return D3D_OK;
	}
	virtual HRESULT STDMETHODCALLTYPE DrawPrimitiveUP(D3DPRIMITIVETYPE type, UINT count, const void * vertices, UINT stride) override
	{
		Push([=](IDirect3DDevice9Ex * device, const void * data) { device->DrawPrimitiveUP(type, count, data, stride); },
			vertices, Vertices_Of(type, count) * stride);
		return D3D_OK;
	}
	virtual HRESULT STDMETHODCALLTYPE DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE type, UINT first_vertex, UINT vertex_count, UINT count, const void * indices,
		D3DFORMAT format, const void * vertices, UINT stride) override
	{
		Sync();
		return Device->DrawIndexedPrimitiveUP(type, first_vertex, vertex_count, count, indices, format, vertices, stride);
	}

	virtual HRESULT STDMETHODCALLTYPE ProcessVertices(UINT source, UINT target, UINT count, IDirect3DVertexBuffer9 * buffer, IDirect3DVertexDeclaration9 * declaration, DWORD flags) override
	{
		Sync();
		return Device->ProcessVertices(source, target, count, Peek_Real<RecordedVertexBuffer>(buffer), declaration, flags);
	}
	virtual HRESULT STDMETHODCALLTYPE ComposeRects(IDirect3DSurface9 * source, IDirect3DSurface9 * target, IDirect3DVertexBuffer9 * source_rects, UINT count,
		IDirect3DVertexBuffer9 * target_rects, D3DCOMPOSERECTSOP operation, int x, int y) override
	{
		Sync();
		return Device->ComposeRects(source, target, Peek_Real<RecordedVertexBuffer>(source_rects), count, Peek_Real<RecordedVertexBuffer>(target_rects), operation, x, y);
	}

private:
	struct HeaderStruct
	{
		void (*Run)(void * call, IDirect3DDevice9Ex * device);	// null for the unused end of the ring
		unsigned Size;
	};

	static const unsigned ALIGNMENT = 16;
	static const unsigned RING_SIZE = 2 * 1024 * 1024;	// a larger ring pushes the game out of the cache
	static const unsigned PUBLISH_BYTES = 4096;	// the threads share cache lines at every hand-over
	static const int SPINS = 2000;

	enum
	{
		TARGET_COUNT = 4,
		CACHED_COUNT = 16,
		TRANSFORM_COUNT = 257,
		STATE_COUNT = 256,
	};

	virtual ~DeviceClass() {}

	static unsigned Align(size_t size) { return ((unsigned)size + ALIGNMENT - 1) & ~(ALIGNMENT - 1); }

	template <typename Call>
	static void Run_Call(void * call, IDirect3DDevice9Ex * device)
	{
		(*(Call *)call)(device, (char *)call + Align(sizeof(Call)));
	}

	// The caller owns the reference of an answer, but the copies kept here do not.
	void Keep_Queried(IDirect3DSurface9 * surface)
	{
		if (surface != nullptr)
		{
			Kept.Use(surface);
			surface->Release();
		}
	}

	// Records a call with an object, which stays alive until the call ran.
	template <typename Object, typename Call>
	void Push_Object(Object * object, const Call & call)
	{
		if (object != nullptr)
		{
			Keep_Alive(object);
		}
		Push([=](IDirect3DDevice9Ex * device, const void *) { call(device); });
	}

	template <typename Recorded, typename Interface>
	static Interface * Peek_Real(Interface * buffer)
	{
		return buffer != nullptr ? static_cast<Recorded *>(buffer)->Peek() : nullptr;
	}

	static UINT Vertices_Of(D3DPRIMITIVETYPE type, UINT count)
	{
		switch (type)
		{
			case D3DPT_POINTLIST: return count;
			case D3DPT_LINELIST: return count * 2;
			case D3DPT_LINESTRIP: return count + 1;
			case D3DPT_TRIANGLELIST: return count * 3;
			default: return count + 2;
		}
	}

	void Release_Unused()
	{
		for (int i = 0; i < TARGET_COUNT; ++i)
		{
			if (Targets[i] != nullptr)
			{
				Kept.Use(Targets[i]);
			}
		}
		if (Depth != nullptr)
		{
			Kept.Use(Depth);
		}
		for (int i = 0; i < CACHED_COUNT; ++i)
		{
			if (CachedTextures[i] != nullptr)
			{
				Kept.Use(CachedTextures[i]);
			}
		}
		Kept.Release_Unused();
	}

	void Forget_State()
	{
		for (int i = 0; i < TARGET_COUNT; ++i)
		{
			Targets[i] = nullptr;
			TargetKnown[i] = false;
		}
		Depth = nullptr;
		DepthKnown = false;
		ViewportKnown = false;
		memset(StateKnown, 0, sizeof(StateKnown));
		memset(TransformKnown, 0, sizeof(TransformKnown));
		for (int i = 0; i < CACHED_COUNT; ++i)
		{
			if (CachedTextures[i] != nullptr)
			{
				CachedTextures[i]->AddRef();
			}
		}
		Kept.Release_All();
		for (int i = 0; i < CACHED_COUNT; ++i)
		{
			if (CachedTextures[i] != nullptr)
			{
				Kept.Use(CachedTextures[i]);
				CachedTextures[i]->Release();
			}
		}
	}

	// Returns room for a call in one piece, once the thread is far enough.
	char * Reserve(unsigned size)
	{
		const unsigned tail = RING_SIZE - (unsigned)(Position % RING_SIZE);
		if (size > tail)
		{
			Wait_For_Room(Position + tail);
			HeaderStruct * header = (HeaderStruct *)(Ring + Position % RING_SIZE);
			header->Run = nullptr;
			header->Size = tail;
			Position += tail;
		}
		Wait_For_Room(Position + size);
		return Ring + Position % RING_SIZE;
	}

	void Wait_For_Room(unsigned __int64 end)
	{
		if (end > KnownRead + RING_SIZE)
		{
			Wait_For(end - RING_SIZE);
			KnownRead = Read.load(std::memory_order_acquire);
		}
	}

	// Hands the recorded calls to the thread.
	void Publish()
	{
		Written.store(Position);
		if (Asleep.load() && Asleep.exchange(false))
		{
			SetEvent(WakeEvent);
		}
	}

	// Waits until the thread ran every call before the position.
	void Wait_For(unsigned __int64 position)
	{
		if (Read.load(std::memory_order_acquire) >= position)
		{
			return;
		}
		Publish();
		for (int i = 0; i < SPINS; ++i)
		{
			if (Read.load(std::memory_order_acquire) >= position)
			{
				return;
			}
			YieldProcessor();
		}
		for (;;)
		{
			// Set each time round, as a message handler below may wait too.
			Awaited.store(position);
			if (Read.load() >= position)
			{
				break;
			}
			// A present in exclusive fullscreen can send messages to the window of this thread.
			if (MsgWaitForMultipleObjects(1, &DoneEvent, FALSE, INFINITE, QS_SENDMESSAGE) == WAIT_OBJECT_0 + 1)
			{
				MSG message;
				PeekMessage(&message, nullptr, 0, 0, PM_NOREMOVE | PM_QS_SENDMESSAGE);
			}
		}
		Awaited.store(NOTHING_AWAITED);
	}

	void Run()
	{
		Name_Thread();
		unsigned __int64 position = 0;
		int idle = 0;
		for (;;)
		{
			const unsigned __int64 end = Written.load(std::memory_order_acquire);
			if (end == position)
			{
				if (++idle < SPINS)
				{
					YieldProcessor();
					continue;
				}
				idle = 0;
				Asleep.store(true);
				if (Written.load() == position && !Stopping.load())
				{
					WaitForSingleObject(WakeEvent, INFINITE);
				}
				Asleep.store(false);
				if (Stopping.load() && Written.load() == position)
				{
					return;
				}
				continue;
			}
			idle = 0;
			while (position != end)
			{
				HeaderStruct * header = (HeaderStruct *)(Ring + position % RING_SIZE);
				if (header->Run != nullptr)
				{
					header->Run(header + 1, Device);
				}
				position += header->Size;
				if (position - Read.load(std::memory_order_relaxed) >= RING_SIZE / 16)
				{
					Read.store(position, std::memory_order_release);
				}
			}
			Read.store(position);
			if (position >= Awaited.load())
			{
				SetEvent(DoneEvent);
			}
		}
	}

	// Windows 7 has no such call.
	static void Name_Thread()
	{
		typedef HRESULT (WINAPI * SetDescriptionType)(HANDLE, PCWSTR);
		SetDescriptionType set_description = (SetDescriptionType)GetProcAddress(GetModuleHandleA("kernel32.dll"), "SetThreadDescription");
		if (set_description != nullptr)
		{
			set_description(GetCurrentThread(), L"Render");
		}
	}

	static const unsigned __int64 NOTHING_AWAITED = ~0ui64;

	IDirect3DDevice9Ex * Device;
	std::atomic<ULONG> References{1};
	StagingClass Staging;
	KeepAliveClass Kept;

	// Positions count bytes and never wrap. Only the game thread moves Written, only the render thread moves Read.
	char * Ring;
	alignas(64) std::atomic<unsigned __int64> Written{0};
	alignas(64) std::atomic<unsigned __int64> Read{0};
	alignas(64) std::atomic<unsigned __int64> Awaited{NOTHING_AWAITED};
	std::atomic<bool> Asleep{false};
	std::atomic<bool> Stopping{false};
	std::atomic<HRESULT> PresentResult{S_OK};
	alignas(64) unsigned __int64 Position = 0;	// how far the game recorded
	unsigned __int64 KnownRead = 0;
	unsigned __int64 LastPresent = 0;
	unsigned __int64 LastUpload = 0;
	bool LowLatency = false;
	HANDLE WakeEvent;
	HANDLE DoneEvent;
	const DWORD OwnerThread = GetCurrentThreadId();	// the only thread that may record
	std::thread Thread;

	// What the recorded calls leave the device with, so reading a state back does not wait.
	IDirect3DSurface9 * Targets[TARGET_COUNT] = {};
	bool TargetKnown[TARGET_COUNT] = {};
	IDirect3DBaseTexture9 * CachedTextures[CACHED_COUNT] = {};
	IDirect3DSurface9 * Depth = nullptr;
	bool DepthKnown = false;
	D3DVIEWPORT9 Viewport = {};
	bool ViewportKnown = false;
	DWORD States[STATE_COUNT] = {};
	bool StateKnown[STATE_COUNT] = {};
	D3DMATRIX Transforms[TRANSFORM_COUNT] = {};
	bool TransformKnown[TRANSFORM_COUNT] = {};
};

DeviceClass * CurrentDevice = nullptr;

ULONG STDMETHODCALLTYPE DeviceClass::Release()
{
	const ULONG references = --References;
	if (references != 0)
	{
		return references;
	}

	Sync();
	Forget_State();
	Stopping.store(true);
	SetEvent(WakeEvent);
	Thread.join();
	if (CurrentDevice == this)
	{
		CurrentDevice = nullptr;
	}
	Device->Release();
	CloseHandle(WakeEvent);
	CloseHandle(DoneEvent);
	_aligned_free(Ring);
	delete this;
	return 0;
}

template <typename Interface, typename Desc>
HRESULT STDMETHODCALLTYPE BufferClass<Interface, Desc>::GetDevice(IDirect3DDevice9 ** device)
{
	Device->AddRef();
	*device = Device;
	return D3D_OK;
}

template <typename Interface, typename Desc>
HRESULT STDMETHODCALLTYPE BufferClass<Interface, Desc>::Lock(UINT offset, UINT size, void ** data, DWORD flags)
{
	if ((flags & (D3DLOCK_DISCARD | D3DLOCK_NOOVERWRITE)) != 0 && (flags & D3DLOCK_READONLY) == 0 && offset < Length)
	{
		LockSize = size != 0 ? size : Length - offset;
		Block = Device->Get_Staging().Get(LockSize);
		if (Block != nullptr)
		{
			LockOffset = offset;
			LockFlags = flags;
			*data = Block->Data();
			return D3D_OK;
		}
	}
	Device->Sync();
	return Buffer->Lock(offset, size, data, flags);
}

template <typename Interface, typename Desc>
HRESULT STDMETHODCALLTYPE BufferClass<Interface, Desc>::Unlock()
{
	if (Block == nullptr)
	{
		return Buffer->Unlock();
	}

	Interface * buffer = Buffer;
	StagingClass::BlockStruct * block = Block;
	StagingClass * staging = &Device->Get_Staging();
	const UINT offset = LockOffset;
	const UINT size = LockSize;
	const DWORD flags = LockFlags;
	Block = nullptr;
	Device->Keep_Alive(buffer);
	Device->Push([=](IDirect3DDevice9Ex *, const void *)
	{
		void * target = nullptr;
		if (SUCCEEDED(buffer->Lock(offset, size, &target, flags)))
		{
			memcpy(target, block->Data(), size);
			buffer->Unlock();
		}
		staging->Put(block);
	});
	return D3D_OK;
}

} // anonymous namespace

IDirect3DDevice9Ex * RenderThreadClass::Wrap_Device(IDirect3DDevice9Ex * device)
{
	CurrentDevice = new DeviceClass(device);
	return CurrentDevice;
}

bool RenderThreadClass::Upload_Buffer(IDirect3DVertexBuffer9 * buffer, unsigned offset, const void * data, unsigned size)
{
	if (CurrentDevice == nullptr)
	{
		return false;
	}
	IDirect3DVertexBuffer9 * real = static_cast<RecordedVertexBuffer *>(buffer)->Peek();
	CurrentDevice->Keep_Alive(real);
	CurrentDevice->Push([=](IDirect3DDevice9Ex *, const void * source)
	{
		void * target = nullptr;
		if (SUCCEEDED(real->Lock(offset, size, &target, 0)))
		{
			memcpy(target, source, size);
			real->Unlock();
		}
	}, data, size);
	return true;
}

bool RenderThreadClass::Hold_Cached_Texture(unsigned stage, IDirect3DBaseTexture9 * texture)
{
	return CurrentDevice != nullptr && CurrentDevice->Hold_Cached_Texture(stage, texture);
}

IDirect3DSurface9 * RenderThreadClass::Peek_Depth_Surface()
{
	return CurrentDevice != nullptr ? CurrentDevice->Peek_Depth_Surface() : nullptr;
}

void RenderThreadClass::Wait_For_Uploads()
{
	if (CurrentDevice != nullptr)
	{
		CurrentDevice->Wait_For_Uploads();
	}
}

static bool Write_Dynamic_Texture(IDirect3DTexture9 * texture, const void * data, unsigned row_size, unsigned rows)
{
	D3DLOCKED_RECT locked;
	if (FAILED(texture->LockRect(0, &locked, nullptr, D3DLOCK_DISCARD)))
	{
		return false;
	}
	for (unsigned row = 0; row < rows; ++row)
	{
		memcpy((char *)locked.pBits + row * locked.Pitch, (const char *)data + row * row_size, row_size);
	}
	texture->UnlockRect(0);
	return true;
}

bool Update_Dynamic_Texture(IDirect3DTexture9 * texture, const void * data, unsigned row_size, unsigned rows)
{
	if (CurrentDevice == nullptr)
	{
		return Write_Dynamic_Texture(texture, data, row_size, rows);
	}
	CurrentDevice->Keep_Alive(texture);
	CurrentDevice->Push([=](IDirect3DDevice9Ex *, const void * source)
	{
		Write_Dynamic_Texture(texture, source, row_size, rows);
	}, data, row_size * rows);
	return true;
}

#else

void RenderThreadClass::Wait_For_Uploads()
{
}

#endif
