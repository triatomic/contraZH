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

#include "vramtracker.h"
#include "dx8wrapper.h"
#include <stdio.h>

#if defined(BUILD_WITH_D3D9) && (defined(RTS_DEBUG) || defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE))
#define VRAM_TRACKER_ACTIVE
#endif

#if defined(VRAM_TRACKER_ACTIVE)

#include "assetmgr.h"
#include "formconv.h"
#include "texture.h"
#include "ww3dformat.h"
#include <dxgi1_4.h>
#include <algorithm>
#include <mutex>
#include <vector>

enum CategoryType
{
	CATEGORY_TEXTURES,
	CATEGORY_RENDER_TARGETS,
	CATEGORY_DEPTH,
	CATEGORY_VERTEX_BUFFERS,
	CATEGORY_INDEX_BUFFERS,
	CATEGORY_VIDEO_COUNT,
	CATEGORY_SYSTEM = CATEGORY_VIDEO_COUNT,		// textures and surfaces in main memory, the lockable copies among them
	CATEGORY_COUNT
};

static const char * const CategoryNames[CATEGORY_COUNT] =
{
	"textures", "render targets", "depth buffers", "vertex buffers", "index buffers", "system copies"
};

// IDirect3DDevice9 vtable slots, fixed by the COM ABI
enum
{
	SLOT_CREATE_TEXTURE = 23,
	SLOT_CREATE_VOLUME_TEXTURE = 24,
	SLOT_CREATE_CUBE_TEXTURE = 25,
	SLOT_CREATE_VERTEX_BUFFER = 26,
	SLOT_CREATE_INDEX_BUFFER = 27,
	SLOT_CREATE_RENDER_TARGET = 28,
	SLOT_CREATE_DEPTH_STENCIL = 29,
	SLOT_CREATE_OFFSCREEN_SURFACE = 36,
	SLOT_COUNT
};

typedef HRESULT (__stdcall * CreateTextureType)(IDirect3DDevice9 *, UINT, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DTexture9 **, HANDLE *);
typedef HRESULT (__stdcall * CreateVolumeTextureType)(IDirect3DDevice9 *, UINT, UINT, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DVolumeTexture9 **, HANDLE *);
typedef HRESULT (__stdcall * CreateCubeTextureType)(IDirect3DDevice9 *, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DCubeTexture9 **, HANDLE *);
typedef HRESULT (__stdcall * CreateVertexBufferType)(IDirect3DDevice9 *, UINT, DWORD, DWORD, D3DPOOL, IDirect3DVertexBuffer9 **, HANDLE *);
typedef HRESULT (__stdcall * CreateIndexBufferType)(IDirect3DDevice9 *, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DIndexBuffer9 **, HANDLE *);
typedef HRESULT (__stdcall * CreateTargetType)(IDirect3DDevice9 *, UINT, UINT, D3DFORMAT, D3DMULTISAMPLE_TYPE, DWORD, BOOL, IDirect3DSurface9 **, HANDLE *);
typedef HRESULT (__stdcall * CreateOffscreenSurfaceType)(IDirect3DDevice9 *, UINT, UINT, D3DFORMAT, D3DPOOL, IDirect3DSurface9 **, HANDLE *);

struct UsageStruct
{
	unsigned __int64 Bytes;
	unsigned Count;
};

static UsageStruct Usage[CATEGORY_COUNT];

// The render thread can drop the last reference to a resource.
static std::recursive_mutex Mutex;

static void ** HookedTable = nullptr;
static void * Originals[SLOT_COUNT];
static IDXGIAdapter3 * Adapter = nullptr;
static DWORD LastLogTime = 0;

// {7C1B9D52-3E0A-4B7E-9C55-2A7D1F64E8B3}
static const GUID TrackedResourceGuid = { 0x7c1b9d52, 0x3e0a, 0x4b7e, { 0x9c, 0x55, 0x2a, 0x7d, 0x1f, 0x64, 0xe8, 0xb3 } };

// A resource holds this as private data, so the runtime releases it when the resource goes away.
class TrackedResourceClass : public IUnknown
{
public:
	TrackedResourceClass(CategoryType category, unsigned __int64 bytes, unsigned __int64 system_bytes)
		: Resource(nullptr), Label(nullptr), Category(category), Bytes(bytes), SystemBytes(system_bytes), Width(0), Height(0), Levels(1), Samples(1),
		Format(D3DFMT_UNKNOWN), References(1), Previous(nullptr), Next(nullptr)
	{
		std::lock_guard<std::recursive_mutex> lock(Mutex);
		Next = First;
		if (First != nullptr)
		{
			First->Previous = this;
		}
		First = this;
		Usage[Category].Bytes += Bytes;
		++Usage[Category].Count;
		if (SystemBytes != 0)
		{
			Usage[CATEGORY_SYSTEM].Bytes += SystemBytes;
			++Usage[CATEGORY_SYSTEM].Count;
		}
	}

	virtual HRESULT __stdcall QueryInterface(REFIID iid, void ** object)
	{
		if (iid != __uuidof(IUnknown))
		{
			*object = nullptr;
			return E_NOINTERFACE;
		}
		*object = this;
		AddRef();
		return S_OK;
	}

	virtual ULONG __stdcall AddRef()
	{
		return ++References;
	}

	virtual ULONG __stdcall Release()
	{
		const ULONG references = --References;
		if (references == 0)
		{
			delete this;
		}
		return references;
	}

	static TrackedResourceClass * First;

	const void * Resource;
	const char * Label;
	CategoryType Category;
	unsigned __int64 Bytes;
	unsigned __int64 SystemBytes;
	UINT Width;
	UINT Height;
	UINT Levels;
	UINT Samples;
	D3DFORMAT Format;

private:
	~TrackedResourceClass()
	{
		std::lock_guard<std::recursive_mutex> lock(Mutex);
		if (Previous != nullptr)
		{
			Previous->Next = Next;
		}
		else
		{
			First = Next;
		}
		if (Next != nullptr)
		{
			Next->Previous = Previous;
		}
		Usage[Category].Bytes -= Bytes;
		--Usage[Category].Count;
		if (SystemBytes != 0)
		{
			Usage[CATEGORY_SYSTEM].Bytes -= SystemBytes;
			--Usage[CATEGORY_SYSTEM].Count;
		}
	}

	ULONG References;
	TrackedResourceClass * Previous;

public:
	TrackedResourceClass * Next;
};

TrackedResourceClass * TrackedResourceClass::First = nullptr;

static unsigned Format_Bits(D3DFORMAT format)
{
	switch ((DWORD)format)
	{
	case MAKEFOURCC('N','U','L','L'):
		return 0;
	case D3DFMT_DXT1:
		return 4;
	case D3DFMT_DXT2:
	case D3DFMT_DXT3:
	case D3DFMT_DXT4:
	case D3DFMT_DXT5:
	case D3DFMT_R3G3B2:
	case D3DFMT_A8:
	case D3DFMT_P8:
	case D3DFMT_L8:
	case D3DFMT_A4L4:
		return 8;
	case D3DFMT_R5G6B5:
	case D3DFMT_X1R5G5B5:
	case D3DFMT_A1R5G5B5:
	case D3DFMT_A4R4G4B4:
	case D3DFMT_X4R4G4B4:
	case D3DFMT_A8R3G3B2:
	case D3DFMT_A8P8:
	case D3DFMT_A8L8:
	case D3DFMT_V8U8:
	case D3DFMT_L6V5U5:
	case D3DFMT_L16:
	case D3DFMT_R16F:
	case D3DFMT_D16:
	case D3DFMT_D16_LOCKABLE:
	case D3DFMT_D15S1:
		return 16;
	case D3DFMT_A16B16G16R16:
	case D3DFMT_A16B16G16R16F:
	case D3DFMT_Q16W16V16U16:
	case D3DFMT_G32R32F:
		return 64;
	case D3DFMT_A32B32G32R32F:
		return 128;
	default:
		return 32;
	}
}

static unsigned __int64 Level_Bytes(UINT width, UINT height, UINT depth, D3DFORMAT format)
{
	if (format == D3DFMT_DXT1 || format == D3DFMT_DXT2 || format == D3DFMT_DXT3 || format == D3DFMT_DXT4 || format == D3DFMT_DXT5)
	{
		width = (width + 3) & ~3u;
		height = (height + 3) & ~3u;
	}
	return (unsigned __int64)width * height * depth * Format_Bits(format) / 8;
}

static TrackedResourceClass * Track(IDirect3DResource9 * resource, CategoryType category, D3DPOOL pool, unsigned __int64 bytes)
{
	const bool system_only = pool == D3DPOOL_SYSTEMMEM || pool == D3DPOOL_SCRATCH;
	TrackedResourceClass * tracked = new TrackedResourceClass(system_only ? CATEGORY_SYSTEM : category, bytes, pool == D3DPOOL_MANAGED ? bytes : 0);
	tracked->Resource = resource;
	resource->SetPrivateData(TrackedResourceGuid, tracked, sizeof(IUnknown *), D3DSPD_IUNKNOWN);
	tracked->Release();
	return tracked;
}

static void Track_Image(IDirect3DResource9 * resource, UINT width, UINT height, UINT depth, UINT faces, UINT levels, UINT samples,
	DWORD usage, D3DFORMAT format, D3DPOOL pool)
{
	// The runtime reports one level for a chain it generates itself
	if (usage & D3DUSAGE_AUTOGENMIPMAP)
	{
		levels = 32;
	}

	unsigned __int64 bytes = 0;
	UINT level_width = width;
	UINT level_height = height;
	UINT level_depth = depth;
	UINT level = 0;
	while (level < levels)
	{
		bytes += Level_Bytes(level_width, level_height, level_depth, format);
		++level;
		if (level_width == 1 && level_height == 1 && level_depth == 1)
		{
			break;
		}
		level_width = level_width > 1 ? level_width / 2 : 1;
		level_height = level_height > 1 ? level_height / 2 : 1;
		level_depth = level_depth > 1 ? level_depth / 2 : 1;
	}

	const CategoryType category = (usage & D3DUSAGE_DEPTHSTENCIL) ? CATEGORY_DEPTH :
		((usage & D3DUSAGE_RENDERTARGET) ? CATEGORY_RENDER_TARGETS : CATEGORY_TEXTURES);
	TrackedResourceClass * tracked = Track(resource, category, pool, bytes * faces * samples);
	tracked->Width = width;
	tracked->Height = height;
	tracked->Levels = level;
	tracked->Samples = samples;
	tracked->Format = format;
}

static UINT Sample_Count(D3DMULTISAMPLE_TYPE type)
{
	return type >= D3DMULTISAMPLE_2_SAMPLES ? (UINT)type : 1;
}

static HRESULT __stdcall Hook_Create_Texture(IDirect3DDevice9 * device, UINT width, UINT height, UINT levels, DWORD usage, D3DFORMAT format,
	D3DPOOL pool, IDirect3DTexture9 ** texture, HANDLE * shared)
{
	const HRESULT hr = ((CreateTextureType)Originals[SLOT_CREATE_TEXTURE])(device, width, height, levels, usage, format, pool, texture, shared);
	if (SUCCEEDED(hr))
	{
		Track_Image(*texture, width, height, 1, 1, (*texture)->GetLevelCount(), 1, usage, format, pool);
	}
	return hr;
}

static HRESULT __stdcall Hook_Create_Volume_Texture(IDirect3DDevice9 * device, UINT width, UINT height, UINT depth, UINT levels, DWORD usage,
	D3DFORMAT format, D3DPOOL pool, IDirect3DVolumeTexture9 ** texture, HANDLE * shared)
{
	const HRESULT hr = ((CreateVolumeTextureType)Originals[SLOT_CREATE_VOLUME_TEXTURE])(device, width, height, depth, levels, usage, format, pool, texture, shared);
	if (SUCCEEDED(hr))
	{
		Track_Image(*texture, width, height, depth, 1, (*texture)->GetLevelCount(), 1, usage, format, pool);
	}
	return hr;
}

static HRESULT __stdcall Hook_Create_Cube_Texture(IDirect3DDevice9 * device, UINT edge, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool,
	IDirect3DCubeTexture9 ** texture, HANDLE * shared)
{
	const HRESULT hr = ((CreateCubeTextureType)Originals[SLOT_CREATE_CUBE_TEXTURE])(device, edge, levels, usage, format, pool, texture, shared);
	if (SUCCEEDED(hr))
	{
		Track_Image(*texture, edge, edge, 1, 6, (*texture)->GetLevelCount(), 1, usage, format, pool);
	}
	return hr;
}

static HRESULT __stdcall Hook_Create_Vertex_Buffer(IDirect3DDevice9 * device, UINT length, DWORD usage, DWORD fvf, D3DPOOL pool,
	IDirect3DVertexBuffer9 ** buffer, HANDLE * shared)
{
	const HRESULT hr = ((CreateVertexBufferType)Originals[SLOT_CREATE_VERTEX_BUFFER])(device, length, usage, fvf, pool, buffer, shared);
	if (SUCCEEDED(hr))
	{
		Track(*buffer, CATEGORY_VERTEX_BUFFERS, pool, length);
	}
	return hr;
}

static HRESULT __stdcall Hook_Create_Index_Buffer(IDirect3DDevice9 * device, UINT length, DWORD usage, D3DFORMAT format, D3DPOOL pool,
	IDirect3DIndexBuffer9 ** buffer, HANDLE * shared)
{
	const HRESULT hr = ((CreateIndexBufferType)Originals[SLOT_CREATE_INDEX_BUFFER])(device, length, usage, format, pool, buffer, shared);
	if (SUCCEEDED(hr))
	{
		Track(*buffer, CATEGORY_INDEX_BUFFERS, pool, length);
	}
	return hr;
}

static HRESULT __stdcall Hook_Create_Render_Target(IDirect3DDevice9 * device, UINT width, UINT height, D3DFORMAT format, D3DMULTISAMPLE_TYPE type,
	DWORD quality, BOOL lockable, IDirect3DSurface9 ** surface, HANDLE * shared)
{
	const HRESULT hr = ((CreateTargetType)Originals[SLOT_CREATE_RENDER_TARGET])(device, width, height, format, type, quality, lockable, surface, shared);
	if (SUCCEEDED(hr))
	{
		Track_Image(*surface, width, height, 1, 1, 1, Sample_Count(type), D3DUSAGE_RENDERTARGET, format, D3DPOOL_DEFAULT);
	}
	return hr;
}

static HRESULT __stdcall Hook_Create_Depth_Stencil(IDirect3DDevice9 * device, UINT width, UINT height, D3DFORMAT format, D3DMULTISAMPLE_TYPE type,
	DWORD quality, BOOL discard, IDirect3DSurface9 ** surface, HANDLE * shared)
{
	const HRESULT hr = ((CreateTargetType)Originals[SLOT_CREATE_DEPTH_STENCIL])(device, width, height, format, type, quality, discard, surface, shared);
	if (SUCCEEDED(hr))
	{
		Track_Image(*surface, width, height, 1, 1, 1, Sample_Count(type), D3DUSAGE_DEPTHSTENCIL, format, D3DPOOL_DEFAULT);
	}
	return hr;
}

static HRESULT __stdcall Hook_Create_Offscreen_Surface(IDirect3DDevice9 * device, UINT width, UINT height, D3DFORMAT format, D3DPOOL pool,
	IDirect3DSurface9 ** surface, HANDLE * shared)
{
	const HRESULT hr = ((CreateOffscreenSurfaceType)Originals[SLOT_CREATE_OFFSCREEN_SURFACE])(device, width, height, format, pool, surface, shared);
	if (SUCCEEDED(hr))
	{
		Track_Image(*surface, width, height, 1, 1, 1, 1, 0, format, pool);
	}
	return hr;
}

struct HookStruct
{
	int Slot;
	void * Hook;
};

static const HookStruct Hooks[] =
{
	{ SLOT_CREATE_TEXTURE, (void *)&Hook_Create_Texture },
	{ SLOT_CREATE_VOLUME_TEXTURE, (void *)&Hook_Create_Volume_Texture },
	{ SLOT_CREATE_CUBE_TEXTURE, (void *)&Hook_Create_Cube_Texture },
	{ SLOT_CREATE_VERTEX_BUFFER, (void *)&Hook_Create_Vertex_Buffer },
	{ SLOT_CREATE_INDEX_BUFFER, (void *)&Hook_Create_Index_Buffer },
	{ SLOT_CREATE_RENDER_TARGET, (void *)&Hook_Create_Render_Target },
	{ SLOT_CREATE_DEPTH_STENCIL, (void *)&Hook_Create_Depth_Stencil },
	{ SLOT_CREATE_OFFSCREEN_SURFACE, (void *)&Hook_Create_Offscreen_Surface },
};

static const int HOOK_COUNT = sizeof(Hooks) / sizeof(Hooks[0]);

// The vtable lives in read only memory.
static bool Write_Slot(void ** table, int slot, void * value)
{
	DWORD old_protect = 0;
	if (!VirtualProtect(&table[slot], sizeof(void *), PAGE_EXECUTE_READWRITE, &old_protect))
	{
		return false;
	}
	table[slot] = value;
	VirtualProtect(&table[slot], sizeof(void *), old_protect, &old_protect);
	return true;
}

// Finds the DXGI adapter of the D3D9 device, which stays null before Windows 10.
static void Open_Adapter(IDirect3DDevice9 * device)
{
	typedef HRESULT (WINAPI * CreateFactoryType)(REFIID, void **);
	HMODULE library = LoadLibraryA("dxgi.dll");
	CreateFactoryType create = library != nullptr ? (CreateFactoryType)GetProcAddress(library, "CreateDXGIFactory1") : nullptr;
	IDXGIFactory1 * factory = nullptr;
	if (create == nullptr || FAILED(create(__uuidof(IDXGIFactory1), (void **)&factory)))
	{
		return;
	}

	// Only the Ex interface names its adapter; a plain device takes the first, which drives the primary monitor
	LUID luid = { 0, 0 };
	bool match = false;
	D3DDEVICE_CREATION_PARAMETERS creation;
	if (DX8Wrapper::Is_Ex() && SUCCEEDED(device->GetCreationParameters(&creation)))
	{
		match = SUCCEEDED(static_cast<IDirect3D9Ex *>(DX8Wrapper::_Get_D3D8())->GetAdapterLUID(creation.AdapterOrdinal, &luid));
	}

	IDXGIAdapter1 * candidate = nullptr;
	for (UINT i = 0; Adapter == nullptr && SUCCEEDED(factory->EnumAdapters1(i, &candidate)); ++i)
	{
		DXGI_ADAPTER_DESC1 desc;
		if (SUCCEEDED(candidate->GetDesc1(&desc)) &&
			(!match || (desc.AdapterLuid.LowPart == luid.LowPart && desc.AdapterLuid.HighPart == luid.HighPart)))
		{
			if (FAILED(candidate->QueryInterface(__uuidof(IDXGIAdapter3), (void **)&Adapter)))
			{
				Adapter = nullptr;
				candidate->Release();
				break;
			}
		}
		candidate->Release();
	}
	factory->Release();
}

// The device makes these itself, so no hook sees them.
static unsigned __int64 Swap_Chain_Bytes()
{
	IDirect3DDevice9 * device = DX8Wrapper::_Get_D3D_Device8();
	IDirect3DSwapChain9 * swap_chain = nullptr;
	if (device == nullptr || FAILED(device->GetSwapChain(0, &swap_chain)))
	{
		return 0;
	}
	D3DPRESENT_PARAMETERS params;
	unsigned __int64 bytes = 0;
	if (SUCCEEDED(swap_chain->GetPresentParameters(&params)))
	{
		const UINT buffers = (params.BackBufferCount > 0 ? params.BackBufferCount : 1) + (params.Windowed ? 0 : 1);
		bytes = Level_Bytes(params.BackBufferWidth, params.BackBufferHeight, 1, params.BackBufferFormat) * buffers;
		if (params.EnableAutoDepthStencil)
		{
			bytes += Level_Bytes(params.BackBufferWidth, params.BackBufferHeight, 1, params.AutoDepthStencilFormat);
		}
		bytes *= Sample_Count(params.MultiSampleType);
	}
	swap_chain->Release();
	return bytes;
}

struct TotalsStruct
{
	bool HasProcess;
	double Used;		// megabytes, as are the rest
	double Budget;
	double Shared;
	double SwapChain;
	double Tracked;
};

static double Megabytes(unsigned __int64 bytes)
{
	return (double)bytes / (1024.0 * 1024.0);
}

static void Get_Totals(TotalsStruct & totals)
{
	DXGI_QUERY_VIDEO_MEMORY_INFO local;
	DXGI_QUERY_VIDEO_MEMORY_INFO shared;
	totals.HasProcess = Adapter != nullptr &&
		SUCCEEDED(Adapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &local)) &&
		SUCCEEDED(Adapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL, &shared));
	totals.Used = totals.HasProcess ? Megabytes(local.CurrentUsage) : 0.0;
	totals.Budget = totals.HasProcess ? Megabytes(local.Budget) : 0.0;
	totals.Shared = totals.HasProcess ? Megabytes(shared.CurrentUsage) : 0.0;

	unsigned __int64 tracked = Swap_Chain_Bytes();
	totals.SwapChain = Megabytes(tracked);
	for (int i = 0; i < CATEGORY_VIDEO_COUNT; ++i)
	{
		tracked += Usage[i].Bytes;
	}
	totals.Tracked = Megabytes(tracked);
}

static void Log_Totals()
{
	TotalsStruct totals;
	Get_Totals(totals);

	char process[96] = "process total unavailable";
	if (totals.HasProcess)
	{
		snprintf(process, sizeof(process), "process %.0f of %.0f MB budget, shared %.0f", totals.Used, totals.Budget, totals.Shared);
	}
	RENDER_LOG(("VRAM: %s | tracked %.0f: %s %.0f, %s %.0f, %s %.0f, %s %.0f, %s %.0f, swap chain %.0f | %s %.0f", process, totals.Tracked,
		CategoryNames[0], Megabytes(Usage[0].Bytes), CategoryNames[1], Megabytes(Usage[1].Bytes), CategoryNames[2], Megabytes(Usage[2].Bytes),
		CategoryNames[3], Megabytes(Usage[3].Bytes), CategoryNames[4], Megabytes(Usage[4].Bytes), totals.SwapChain,
		CategoryNames[CATEGORY_SYSTEM], Megabytes(Usage[CATEGORY_SYSTEM].Bytes)));
}

static bool Is_Larger(const TrackedResourceClass * a, const TrackedResourceClass * b)
{
	return a->Bytes > b->Bytes;
}

static const char * Find_Texture_Name(const TrackedResourceClass & image)
{
	if (image.Label != nullptr)
	{
		return image.Label;
	}
	if (WW3DAssetManager::Get_Instance() != nullptr)
	{
		HashTemplateIterator<StringClass, TextureClass *> it(WW3DAssetManager::Get_Instance()->Texture_Hash());
		for (it.First(); !it.Is_Done(); it.Next())
		{
			TextureClass * texture = it.Peek_Value();
			if (texture != nullptr && static_cast<IDirect3DResource9 *>(texture->Peek_D3D_Base_Texture()) == image.Resource)
			{
				return texture->Get_Texture_Name();
			}
		}
	}
	return "";
}

static void Get_Format_Name(D3DFORMAT format, char (&name)[32])
{
	const DWORD code = (DWORD)format;
	const WW3DFormat ww3d_format = D3DFormat_To_WW3DFormat(format);
	if (ww3d_format != WW3D_FORMAT_UNKNOWN)
	{
		StringClass text;
		Get_WW3D_Format_Name(ww3d_format, text);
		snprintf(name, sizeof(name), "%s", text.str());
	}
	else if (D3DFormat_To_WW3DZFormat(format) != WW3D_ZFORMAT_UNKNOWN)
	{
		StringClass text;
		Get_WW3D_ZFormat_Name(D3DFormat_To_WW3DZFormat(format), text);
		snprintf(name, sizeof(name), "%s", text.str());
	}
	else if (code > 0xffffff)
	{
		snprintf(name, sizeof(name), "%c%c%c%c", (char)code, (char)(code >> 8), (char)(code >> 16), (char)(code >> 24));
	}
	else
	{
		snprintf(name, sizeof(name), "D3DFMT %u", (unsigned)code);
	}
}

#endif

void VramTrackerClass::Attach_Device()
{
#if defined(VRAM_TRACKER_ACTIVE)
	IDirect3DDevice9 * device = DX8Wrapper::_Get_D3D_Device8();
	if (device == nullptr || HookedTable != nullptr)
	{
		return;
	}
	HookedTable = *(void ***)device;
	for (int i = 0; i < HOOK_COUNT; ++i)
	{
		Originals[Hooks[i].Slot] = HookedTable[Hooks[i].Slot];
		Write_Slot(HookedTable, Hooks[i].Slot, Hooks[i].Hook);
	}
	Open_Adapter(device);
	LastLogTime = timeGetTime();
#endif
}

void VramTrackerClass::Release_Device()
{
#if defined(VRAM_TRACKER_ACTIVE)
	if (HookedTable == nullptr)
	{
		return;
	}
	for (int i = 0; i < HOOK_COUNT; ++i)
	{
		// A slot something else has hooked since keeps that hook
		if (HookedTable[Hooks[i].Slot] == Hooks[i].Hook)
		{
			Write_Slot(HookedTable, Hooks[i].Slot, Originals[Hooks[i].Slot]);
		}
	}
	HookedTable = nullptr;
	if (Adapter != nullptr)
	{
		Adapter->Release();
		Adapter = nullptr;
	}
#endif
}

void VramTrackerClass::Set_Label(const void * resource, const char * label)
{
#if defined(VRAM_TRACKER_ACTIVE)
	std::lock_guard<std::recursive_mutex> lock(Mutex);
	for (TrackedResourceClass * tracked = TrackedResourceClass::First; resource != nullptr && tracked != nullptr; tracked = tracked->Next)
	{
		if (tracked->Resource == resource)
		{
			tracked->Label = label;
			return;
		}
	}
#endif
}

void VramTrackerClass::End_Frame()
{
#if defined(VRAM_TRACKER_ACTIVE)
	const DWORD now = timeGetTime();
	if (now - LastLogTime >= 60000)
	{
		LastLogTime = now;
		Log_Totals();
	}
#endif
}

void VramTrackerClass::Get_Summary(char * buffer, int size)
{
	buffer[0] = '\0';
#if defined(VRAM_TRACKER_ACTIVE)
	TotalsStruct totals;
	Get_Totals(totals);

	int length = totals.HasProcess ?
		snprintf(buffer, size, "VRAM %.0f of %.0f MB budget\nShared memory %.0f MB\n\n", totals.Used, totals.Budget, totals.Shared) :
		snprintf(buffer, size, "VRAM total needs Windows 10\n\n");
	for (int i = 0; i < CATEGORY_VIDEO_COUNT && length < size; ++i)
	{
		length += snprintf(buffer + length, size - length, "%-15s%8.1f MB %6u\n", CategoryNames[i], Megabytes(Usage[i].Bytes), Usage[i].Count);
	}
	if (length < size)
	{
		length += snprintf(buffer + length, size - length, "%-15s%8.1f MB\n%-15s%8.1f MB\n", "swap chain", totals.SwapChain, "tracked", totals.Tracked);
	}
	if (length < size && totals.HasProcess)
	{
		length += snprintf(buffer + length, size - length, "%-15s%8.1f MB\n", "untracked", totals.Used + totals.Shared - totals.Tracked);
	}
	if (length < size)
	{
		snprintf(buffer + length, size - length, "\n%-15s%8.1f MB %6u", CategoryNames[CATEGORY_SYSTEM],
			Megabytes(Usage[CATEGORY_SYSTEM].Bytes), Usage[CATEGORY_SYSTEM].Count);
	}
#endif
}

int VramTrackerClass::Log_Largest()
{
#if defined(VRAM_TRACKER_ACTIVE)
	std::lock_guard<std::recursive_mutex> lock(Mutex);
	std::vector<const TrackedResourceClass *> images;
	for (const TrackedResourceClass * tracked = TrackedResourceClass::First; tracked != nullptr; tracked = tracked->Next)
	{
		if (tracked->Category <= CATEGORY_DEPTH)
		{
			images.push_back(tracked);
		}
	}
	const int count = std::min<int>(LARGEST_COUNT, (int)images.size());
	std::partial_sort(images.begin(), images.begin() + count, images.end(), Is_Larger);

	Log_Totals();
	RENDER_LOG(("VRAM: the %d largest of %d textures, render targets and depth buffers", count, (int)images.size()));
	for (int i = 0; i < count; ++i)
	{
		const TrackedResourceClass & image = *images[i];
		char format[32];
		Get_Format_Name(image.Format, format);
		RENDER_LOG(("VRAM: %2d. %7.2f MB  %5ux%-5u %2u mips %2ux  %-14s %-14s %s", i + 1, Megabytes(image.Bytes), image.Width, image.Height,
			image.Levels, image.Samples, format, CategoryNames[image.Category], Find_Texture_Name(image)));
	}
	return count;
#else
	return 0;
#endif
}
