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

/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : ww3d                                                         *
 *                                                                                             *
 *                     $Archive:: /Commando/Code/ww3d2/dx8wrapper.h                           $*
 *                                                                                             *
 *              Original Author:: Jani Penttinen                                               *
 *                                                                                             *
 *                       Author : Kenny Mitchell                                               *
 *                                                                                             *
 *                     $Modtime:: 08/05/02 2:40p                                              $*
 *                                                                                             *
 *                    $Revision:: 92                                                          $*
 *                                                                                             *
 * 06/26/02 KM Matrix name change to avoid MAX conflicts                                       *
 * 06/27/02 KM Render to shadow buffer texture support														*
 * 08/05/02 KM Texture class redesign
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "WWLib/always.h"
#include <Utility/bit_adapter.h>
#include "dllist.h"
#include "dx8compat.h"
#include "WWMath/matrix4.h"
#include "statistics.h"
#include "WWLib/wwstring.h"
#include "WW3D2/lightenvironment.h"
#include "WW3D2/shader.h"
#include "WWMath/vector4.h"
#include "WWLib/cpudetect.h"
#include "dx8caps.h"
#include "renderthread.h"

#include "texture.h"
#include "dx8vertexbuffer.h"
#include "dx8indexbuffer.h"
#include "WW3D2/vertmaterial.h"

/*
** Registry value names
*/
#define	VALUE_NAME_RENDER_DEVICE_NAME					"RenderDeviceName"
#define	VALUE_NAME_RENDER_DEVICE_WIDTH				"RenderDeviceWidth"
#define	VALUE_NAME_RENDER_DEVICE_HEIGHT				"RenderDeviceHeight"
#define	VALUE_NAME_RENDER_DEVICE_DEPTH				"RenderDeviceDepth"
#define	VALUE_NAME_RENDER_DEVICE_WINDOWED			"RenderDeviceWindowed"
#define	VALUE_NAME_RENDER_DEVICE_TEXTURE_DEPTH		"RenderDeviceTextureDepth"

const unsigned MAX_TEXTURE_STAGES=8;
const unsigned MAX_VERTEX_STREAMS=2;
#if defined(BUILD_WITH_D3D9)
// Skinning's bone palette fills the whole vs_2_0 register file.
const unsigned MAX_VERTEX_SHADER_CONSTANTS=256;
// The ps_3_0 register file; the ps_3_0 water reaches past the 32 of ps_2_0.
const unsigned MAX_PIXEL_SHADER_CONSTANTS=224;
#else
const unsigned MAX_VERTEX_SHADER_CONSTANTS=96;
const unsigned MAX_PIXEL_SHADER_CONSTANTS=8;
#endif
const unsigned MAX_SHADOW_MAPS=1;

enum {
	BUFFER_TYPE_DX8,
	BUFFER_TYPE_SORTING,
	BUFFER_TYPE_DYNAMIC_DX8,
	BUFFER_TYPE_DYNAMIC_SORTING,
	BUFFER_TYPE_INVALID
};

class VertexMaterialClass;
class CameraClass;
class LightEnvironmentClass;
class RenderDeviceDescClass;
class VertexBufferClass;
class DX8VertexBufferClass;
class DynamicVBAccessClass;
class IndexBufferClass;
class DynamicIBAccessClass;
class TextureClass;
class LightClass;
class SurfaceClass;

struct DX8FrameStatistics
{
	DX8FrameStatistics() :
		matrix_changes(0),
		material_changes(0),
		vertex_buffer_changes(0),
		index_buffer_changes(0),
		light_changes(0),
		texture_changes(0),
		render_state_changes(0),
		texture_stage_state_changes(0),
		dx8_calls(0),
		draw_calls(0)
	{
	}

	unsigned matrix_changes;
	unsigned material_changes;
	unsigned vertex_buffer_changes;
	unsigned index_buffer_changes;
	unsigned light_changes;
	unsigned texture_changes;
	unsigned render_state_changes;
	unsigned texture_stage_state_changes;
	unsigned dx8_calls;
	unsigned draw_calls;
};

#define DX8_RECORD_MATRIX_CHANGE()				FrameStatistics.matrix_changes++
#define DX8_RECORD_MATERIAL_CHANGE()			FrameStatistics.material_changes++
#define DX8_RECORD_VERTEX_BUFFER_CHANGE()		FrameStatistics.vertex_buffer_changes++
#define DX8_RECORD_INDEX_BUFFER_CHANGE()		FrameStatistics.index_buffer_changes++
#define DX8_RECORD_LIGHT_CHANGE()				FrameStatistics.light_changes++
#define DX8_RECORD_TEXTURE_CHANGE()				FrameStatistics.texture_changes++
#define DX8_RECORD_RENDER_STATE_CHANGE()		FrameStatistics.render_state_changes++
#define DX8_RECORD_TEXTURE_STAGE_STATE_CHANGE() FrameStatistics.texture_stage_state_changes++
#define DX8_RECORD_DX8_CALLS()					FrameStatistics.dx8_calls++
#define DX8_RECORD_DRAW_CALLS()					FrameStatistics.draw_calls++

extern bool _DX8SingleThreaded;

#if defined(BUILD_WITH_D3D9)
// Converts a D3D8 ZBIAS level to a D3D9 depth bias. There is no correct formula,
// because ZBIAS was driver defined, so this is tuned against the D3D8 build.
// Only levels 7 and 8 are ever set; see the decal and water track passes.
extern float DX8_DEPTH_BIAS_SCALE;
#endif

void DX8_Assert();
void Log_DX8_ErrorCode(unsigned res,const char * file,int line);
void Non_Fatal_Log_DX8_ErrorCode(unsigned res,const char * file,int line);

WWINLINE void DX8_ErrorCode_Impl(unsigned res, const char* file, int line)
{
	if (res==D3D_OK) return;
	Log_DX8_ErrorCode(res, file, line);
}

// Reports where the failure happened, which a bare error code does not
#define DX8_ErrorCode(res) DX8_ErrorCode_Impl((res), __FILE__, __LINE__)

// Converts a FLOAT to a DWORD for use in SetRenderState() calls
inline DWORD F2DW(FLOAT f) { return *((DWORD*)&f); }

#ifdef WWDEBUG
#define DX8CALL_HRES(x,res) DX8_Assert(); res = DX8Wrapper::_Get_D3D_Device8()->x; DX8_ErrorCode(res); DX8Wrapper::Increment_DX8_CallCount();
#define DX8CALL(x) DX8_Assert(); DX8_ErrorCode(DX8Wrapper::_Get_D3D_Device8()->x); DX8Wrapper::Increment_DX8_CallCount();
#define DX8CALL_D3D(x) DX8_Assert(); DX8_ErrorCode(DX8Wrapper::_Get_D3D8()->x); DX8Wrapper::Increment_DX8_CallCount();
#define DX8_THREAD_ASSERT() if (_DX8SingleThreaded) { WWASSERT_PRINT(DX8Wrapper::_Get_Main_Thread_ID()==ThreadClass::_Get_Current_Thread_ID(),"DX8Wrapper::DX8 calls must be called from the main thread!"); }
#else
#define DX8CALL_HRES(x,res) res = DX8Wrapper::_Get_D3D_Device8()->x; DX8Wrapper::Increment_DX8_CallCount();
#define DX8CALL(x) DX8Wrapper::_Get_D3D_Device8()->x; DX8Wrapper::Increment_DX8_CallCount();
#define DX8CALL_D3D(x) DX8Wrapper::_Get_D3D8()->x; DX8Wrapper::Increment_DX8_CallCount();
#define DX8_THREAD_ASSERT() ;
#endif


#define no_EXTENDED_STATS
// EXTENDED_STATS collects additional timing statistics by turning off parts
// of the 3D drawing system (terrain, objects, etc.)
#ifdef EXTENDED_STATS
class DX8_Stats
{
public:
	bool m_showingStats;
	bool m_disableTerrain;
	bool m_disableWater;
	bool m_disableObjects;
	bool m_disableOverhead;
	bool m_disableConsole;
	int  m_debugLinesToShow;
	int	 m_sleepTime;
public:
	DX8_Stats::DX8_Stats() {
		m_disableConsole = m_showingStats = m_disableTerrain = m_disableWater = m_disableOverhead = m_disableObjects = false;
		m_sleepTime = 0;
		m_debugLinesToShow = -1; // -1 means show all expected lines of output
	}
};
#endif


// This virtual interface was added for the Generals RTS.
// It is called before resetting the dx8 device to ensure
// that all dx8 resources are released.  Otherwise reset fails. jba.
class DX8_CleanupHook
{
public:
	virtual void ReleaseResources()=0;
	virtual void ReAcquireResources()=0;
};


struct RenderStateStruct
{
	ShaderClass shader;
	VertexMaterialClass* material;
	TextureBaseClass * Textures[MAX_TEXTURE_STAGES];
	D3DLIGHT8 Lights[4];
	bool LightEnable[4];
	D3DMATRIX world;
	D3DMATRIX view;
	unsigned vertex_buffer_types[MAX_VERTEX_STREAMS];
	unsigned index_buffer_type;
	unsigned short vba_offset;
	unsigned short vba_count;
	unsigned short iba_offset;
	VertexBufferClass* vertex_buffers[MAX_VERTEX_STREAMS];
	IndexBufferClass* index_buffer;
	unsigned short index_base_offset;

	RenderStateStruct();
	~RenderStateStruct();

	RenderStateStruct& operator= (const RenderStateStruct& src);
};

/**
** DX8Wrapper
**
** DX8 interface wrapper class.  This encapsulates the DX8 interface; adding redundant state
** detection, stat tracking, etc etc.  In general, we will wrap all DX8 calls with at least
** an WWINLINE function so that we can add stat tracking, etc if needed.  Direct access to the
** D3D device will require "friend" status and should be granted only in extreme circumstances :-)
*/
class DX8Wrapper
{
	enum ChangedStates {
		WORLD_CHANGED	=	1<<0,
		VIEW_CHANGED	=	1<<1,
		LIGHT0_CHANGED	=	1<<2,
		LIGHT1_CHANGED	=	1<<3,
		LIGHT2_CHANGED	=	1<<4,
		LIGHT3_CHANGED	=	1<<5,
		TEXTURE0_CHANGED=	1<<6,
		TEXTURE1_CHANGED=	1<<7,
		TEXTURE2_CHANGED=	1<<8,
		TEXTURE3_CHANGED=	1<<9,
		MATERIAL_CHANGED=	1<<14,
		SHADER_CHANGED	=	1<<15,
		VERTEX_BUFFER_CHANGED = 1<<16,
		INDEX_BUFFER_CHANGED = 1 << 17,
		WORLD_IDENTITY=	1<<18,
		VIEW_IDENTITY=		1<<19,

		TEXTURES_CHANGED=
			TEXTURE0_CHANGED|TEXTURE1_CHANGED|TEXTURE2_CHANGED|TEXTURE3_CHANGED,
		LIGHTS_CHANGED=
			LIGHT0_CHANGED|LIGHT1_CHANGED|LIGHT2_CHANGED|LIGHT3_CHANGED,
	};

	static void Draw_Sorting_IB_VB(
		unsigned primitive_type,
		unsigned short start_index,
		unsigned short polygon_count,
		unsigned short min_vertex_index,
		unsigned short vertex_count);

	static void Draw(
		unsigned primitive_type,
		unsigned short start_index,
		unsigned short polygon_count,
		unsigned short min_vertex_index=0,
		unsigned short vertex_count=0);

public:
#ifdef EXTENDED_STATS
	static DX8_Stats stats;
#endif

	static bool Init(void * hwnd, bool lite = false);
	static void Shutdown();

#if defined(GENONLINE)
	// GenOnline @feature arcticdolphin 17/12/2026 The options menu lists only the antialiasing and anisotropy levels the device takes.
	static unsigned int Get_GenOnline_Max_MSAA(bool windowed);
	static unsigned int Get_GenOnline_Max_Anisotropy();

#endif
	static void SetCleanupHook(DX8_CleanupHook *pCleanupHook) {m_pCleanupHook = pCleanupHook;};
	/*
	** Some WW3D sub-systems need to be initialized after the device is created and shutdown
	** before the device is released.
	*/
	static void	Do_Onetime_Device_Dependent_Inits();
	static void Do_Onetime_Device_Dependent_Shutdowns();

	static bool Is_Device_Lost() { return IsDeviceLost; }
	static bool Is_Device_Removed() { return IsDeviceRemoved; }
	static bool Is_Initted() { return IsInitted; }

	static bool Has_Stencil ();
	static void Get_Format_Name(unsigned int format, StringClass *tex_format);

	/*
	** Rendering
	*/
	static void Begin_Scene();
	static void End_Scene(bool flip_frame = true);

	// Flip until the primary buffer is visible.
	static void Flip_To_Primary();

	static void Clear(bool clear_color, bool clear_z_stencil, const Vector3 &color, float dest_alpha=0.0f, float z=1.0f, unsigned int stencil=0);

	static void	Set_Viewport(CONST D3DVIEWPORT8* pViewport);
	static void	Get_Viewport(D3DVIEWPORT8& viewport);

	static void Set_Vertex_Buffer(const VertexBufferClass* vb, unsigned stream=0);
	static void Set_Vertex_Buffer(const DynamicVBAccessClass& vba);
	static void Set_Index_Buffer(const IndexBufferClass* ib,unsigned short index_base_offset);
	static void Set_Index_Buffer(const DynamicIBAccessClass& iba,unsigned short index_base_offset);
	static void Set_Index_Buffer_Index_Offset(unsigned offset);

	static void Get_Render_State(RenderStateStruct& state);
	static void Set_Render_State(const RenderStateStruct& state);
	static void Release_Render_State();

	static void Set_DX8_Material(const D3DMATERIAL8* mat);

	static void Set_Gamma(float gamma,float bright,float contrast,bool calibrate=true,bool uselimit=true);

	// Set_ and Get_Transform() functions take the matrix in Westwood convention format.

	static void Set_Projection_Transform_With_Z_Bias(const Matrix4x4& matrix,float znear, float zfar);	// pointer to 16 matrices

	static void Set_Transform(D3DTRANSFORMSTATETYPE transform,const Matrix4x4& m);
	static void Set_Transform(D3DTRANSFORMSTATETYPE transform,const Matrix3D& m);
	static void Get_Transform(D3DTRANSFORMSTATETYPE transform, Matrix4x4& m);
	static void Set_World_Identity();
	static void Set_View_Identity();
	static bool Is_World_Identity();
	static bool Is_View_Identity();

	// Note that *_DX8_Transform() functions take the matrix in DX8 format - transposed from Westwood convention.

	static void _Set_DX8_Transform(D3DTRANSFORMSTATETYPE transform, const D3DMATRIX& m);
	static void _Get_DX8_Transform(D3DTRANSFORMSTATETYPE transform, D3DMATRIX& m);

	static void Set_DX8_Light(int index,D3DLIGHT8* light);
	static void Set_DX8_Render_State(D3DRENDERSTATETYPE state, unsigned value);
	static void Set_DX8_Clip_Plane(DWORD Index, CONST float* pPlane);
	static void Set_DX8_Texture_Stage_State(unsigned stage, D3DTEXTURESTAGESTATETYPE state, unsigned value);
#if defined(BUILD_WITH_D3D9)
	// The moved sampler states have their own type, so only the wrapper accepts them
	static void Set_DX8_Texture_Stage_State(unsigned stage, D3D8SamplerStageState state, unsigned value)
	{
		Set_DX8_Texture_Stage_State(stage, (D3DTEXTURESTAGESTATETYPE)state, value);
	}
	// Forces the next shader set to reach the device when a released handle was cached
	static void Forget_Shader_Handle(DWORD handle);
#endif
#if defined(BUILD_WITH_D3D9)
	// Remaps the states D3D9 renamed, moved to the sampler, or dropped, so the
	// call sites keep using the D3D8 names.
	static void Set_D3D9_Render_State(D3DRENDERSTATETYPE state, unsigned value);
	static void Set_D3D9_Texture_Stage_State(unsigned stage, D3DTEXTURESTAGESTATETYPE state, unsigned value);
	static unsigned Filter_To_D3D9(unsigned value);
#endif
	static void Set_DX8_Texture(unsigned int stage, IDirect3DBaseTexture8* texture);

	// Single funnels for the binding calls whose signatures differ between D3D8 and D3D9
	static void Set_DX8_Stream_Source(UINT stream, IDirect3DVertexBuffer8* vertex_buffer, UINT offset, UINT stride);
	static void Set_DX8_Indices(IDirect3DIndexBuffer8* index_buffer, UINT base_vertex_index);
	static HRESULT Set_DX8_Render_Target_Surfaces(IDirect3DSurface8* render_target, IDirect3DSurface8* depth_stencil);
	static void Draw_DX8_Indexed_Primitive(D3DPRIMITIVETYPE type, UINT min_index, UINT vertex_count, UINT start_index, UINT primitive_count);
#if defined(BUILD_WITH_D3D9)
	static void Set_Additional_Pass_Callback(bool (*callback)(unsigned pass));
#endif

	static void Set_Light_Environment(LightEnvironmentClass* light_env);
	static LightEnvironmentClass* Get_Light_Environment() { return Light_Environment; }
#if defined(GENONLINE)
	static float Get_Emissive_Scale() { return Emissive_Scale; }
#endif
	static void Set_Fog(bool enable, const Vector3 &color, float start, float end);

	// Deferred

	static void Set_Shader(const ShaderClass& shader);
	static void Get_Shader(ShaderClass& shader);
	static void Set_Texture(unsigned stage,TextureBaseClass* texture);
	static void Set_Material(const VertexMaterialClass* material);
	static void Set_Light(unsigned index,const D3DLIGHT8* light);
	static void Set_Light(unsigned index,const LightClass &light);

	static void Apply_Render_State_Changes();	// Apply deferred render state changes (will be called automatically by Draw...)

	// Runs at the end of every Apply_Render_State_Changes while set, after the object's own
	// shader has applied, so a whole pass can override what each shader asks for.
	typedef void (*ApplyHookType)(const ShaderClass& shader);
	static void Set_Apply_Hook(ApplyHookType hook) { ApplyHook = hook; }

	static void Draw_Triangles(
		unsigned buffer_type,
		unsigned short start_index,
		unsigned short polygon_count,
		unsigned short min_vertex_index,
		unsigned short vertex_count);
	static void Draw_Triangles(
		unsigned short start_index,
		unsigned short polygon_count,
		unsigned short min_vertex_index,
		unsigned short vertex_count);
	static void Draw_Strip(
		unsigned short start_index,
		unsigned short index_count,
		unsigned short min_vertex_index,
		unsigned short vertex_count);
#if defined(BUILD_WITH_D3D9)
	// Instanced draws go between Begin and End, with no other state changes in between.
	static void Begin_Instanced_Drawing(IDirect3DVertexDeclaration9* declaration, IDirect3DVertexShader9* shader);
	// Binds a flex per vertex for the draws until End_Instanced_Drawing. first_vertex is where the mesh starts in the shared vertex buffer.
	static void Set_Instanced_Flex(DX8VertexBufferClass* flex, unsigned first_vertex);
	static void Draw_Instanced_Triangles(
		unsigned short start_index,
		unsigned short polygon_count,
		unsigned short min_vertex_index,
		unsigned short vertex_count,
		IDirect3DVertexBuffer9* instance_buffer,
		unsigned instance_offset,
		unsigned instance_stride,
		unsigned instance_count);
	static void End_Instanced_Drawing();
	static bool Is_Instanced_Drawing();

	// While set, every indexed draw replaces the FVF with this declaration and shader, and runs the hook
	// once the device holds the draw's state so it can set constants from it. End puts the FVF back.
	typedef void (*DrawHookType)();
	static void Begin_Vertex_Shader_Override(IDirect3DVertexDeclaration9* declaration, IDirect3DVertexShader9* shader, DrawHookType hook);
	static void End_Vertex_Shader_Override();
#endif

	/*
	** Resources
	*/

	static IDirect3DVolumeTexture8* _Create_DX8_Volume_Texture
	(
		unsigned int width,
		unsigned int height,
		unsigned int depth,
		WW3DFormat format,
		MipCountType mip_level_count,
		D3DPOOL pool=D3DPOOL_MANAGED
	);

	static IDirect3DCubeTexture8* _Create_DX8_Cube_Texture
	(
		unsigned int width,
		unsigned int height,
		WW3DFormat format,
		MipCountType mip_level_count,
		D3DPOOL pool=D3DPOOL_MANAGED,
		bool rendertarget=false
	);


	static IDirect3DTexture8* _Create_DX8_ZTexture
	(
		unsigned int width,
		unsigned int height,
		WW3DZFormat zformat,
		MipCountType mip_level_count,
		D3DPOOL pool=D3DPOOL_MANAGED
	);


	static IDirect3DTexture8 * _Create_DX8_Texture
	(
		unsigned int width,
		unsigned int height,
		WW3DFormat format,
		MipCountType mip_level_count,
		D3DPOOL pool=D3DPOOL_MANAGED,
		bool rendertarget=false
	);
	static IDirect3DTexture8 * _Create_DX8_Texture(IDirect3DSurface8 *surface, MipCountType mip_level_count);

	// On D3D9Ex a managed texture has a system memory copy to lock, then upload; others are their own
	static IDirect3DBaseTexture8* _Peek_Lockable_Texture(IDirect3DBaseTexture8* texture);
	static IDirect3DTexture8* _Peek_Lockable_Texture(IDirect3DTexture8* texture) { return (IDirect3DTexture8*)_Peek_Lockable_Texture((IDirect3DBaseTexture8*)texture); }
	static IDirect3DCubeTexture8* _Peek_Lockable_Texture(IDirect3DCubeTexture8* texture) { return (IDirect3DCubeTexture8*)_Peek_Lockable_Texture((IDirect3DBaseTexture8*)texture); }
	static IDirect3DVolumeTexture8* _Peek_Lockable_Texture(IDirect3DVolumeTexture8* texture) { return (IDirect3DVolumeTexture8*)_Peek_Lockable_Texture((IDirect3DBaseTexture8*)texture); }
	static void _Upload_Lockable_Texture(IDirect3DBaseTexture8* texture, bool whole_texture=true);

	static bool Is_Ex() { return IsEx; }

	// The scene's depth as a readable INTZ texture, and its surface, or null when the scene has none
	static IDirect3DTexture8 * Peek_Scene_Depth_Texture() { return SceneDepthTexture; }
	static unsigned Get_Scene_Depth_Width() { return SceneDepthWidth; }
	static unsigned Get_Scene_Depth_Height() { return SceneDepthHeight; }
	static IDirect3DSurface8 * Peek_Scene_Depth_Surface() { return SceneDepthTexture != nullptr ? SceneDepthBuffer : nullptr; }

	/// Filters the supersampled scene down to the back buffer and binds the back buffer, so what follows draws at the screen's size.
	static void Resolve_Scene_Target();

	// Supersampling renders the scene this many times the back buffer's size each way, 1 to 2, and takes MSAA's place.
	static void Set_Super_Sampling(float scale) { SuperSampleWidth = 0; SuperSampleScale = (scale < 1.0f) ? 1.0f : (scale > 2.0f) ? 2.0f : scale; }
	static float Get_Super_Sampling() { return SuperSampleScale; }

	// A scene width in pixels sets the scale from the back buffer's width, past the usual limit of 2. 0 is for none.
	static void Set_Super_Sample_Width(unsigned width) { SuperSampleWidth = width; }
	static unsigned Get_Super_Sample_Width() { return SuperSampleWidth; }

	// The supersampled scene at its own size, which holds the last frame's world between frames, or null without supersampling
	static IDirect3DSurface8 * _Peek_Scene_Target() { return (SuperSampleScale > 1.0f) ? SceneRenderTarget : nullptr; }

	static IDirect3DSurface8 * _Create_DX8_Surface(unsigned int width, unsigned int height, WW3DFormat format);
	static IDirect3DSurface8 * _Create_DX8_Surface(const char *filename);
	static IDirect3DSurface8 * _Get_DX8_Front_Buffer();
	static SurfaceClass * _Get_DX8_Back_Buffer(unsigned int num=0);

	static HRESULT _Copy_DX8_Rects(
			IDirect3DSurface8* pSourceSurface,
			CONST RECT* pSourceRectsArray,
			UINT cRects,
			IDirect3DSurface8* pDestinationSurface,
			CONST POINT* pDestPointsArray
	);

	static void _Update_Texture(TextureClass *system, TextureClass *video);
	static void Flush_DX8_Resource_Manager(unsigned int bytes=0);
	static unsigned int Get_Free_Texture_RAM();

	static unsigned _Get_Main_Thread_ID() { return _MainThreadID; }
	static const D3DADAPTER_IDENTIFIER8& Get_Current_Adapter_Identifier() { return CurrentAdapterIdentifier; }

	/*
	** Statistics
	*/
	static void Begin_Statistics();
	static void End_Statistics();
	static const DX8FrameStatistics& Get_Last_Frame_Statistics();
	static unsigned long Get_FrameCount();
	static void Increment_DX8_CallCount() { DX8_RECORD_DX8_CALLS(); }

	// Needed by shader class
	static bool						Get_Fog_Enable() { return FogEnable; }
	static D3DCOLOR				Get_Fog_Color() { return FogColor; }

	// Utilities
	static Vector4 Convert_Color(unsigned color);
	static unsigned int Convert_Color(const Vector4& color);
	static unsigned int Convert_Color(const Vector3& color, const float alpha);
	static void Clamp_Color(Vector4& color);
	static unsigned int Convert_Color_Clamp(const Vector4& color);

	static void			  Set_Alpha (const float alpha, unsigned int &color);

	static void _Enable_Triangle_Draw(bool enable) { _EnableTriangleDraw=enable; }
	static bool _Is_Triangle_Draw_Enabled() { return _EnableTriangleDraw; }

	/*
	** Additional swap chain interface
	**
	**		Use this interface to render to multiple windows (in windowed mode).
	**	To render to an additional window, the sequence of calls should look
	**	something like this:
	**
	**	DX8Wrapper::Set_Render_Target (swap_chain_ptr);
	**
	**	WW3D::Begin_Render (true, true, Vector3 (0, 0, 0));
	**	WW3D::Render (scene, camera, FALSE, FALSE);
	**	WW3D::End_Render ();
	**
	**	swap_chain_ptr->Present (nullptr, nullptr, nullptr, nullptr);
	**
	**	DX8Wrapper::Set_Render_Target ((IDirect3DSurface8 *)nullptr);
	**
	*/
	static IDirect3DSwapChain8 *	Create_Additional_Swap_Chain (HWND render_window);

	/*
	** Render target interface. If render target format is WW3D_FORMAT_UNKNOWN, current display format is used.
	*/
	static TextureClass *	Create_Render_Target (int width, int height, WW3DFormat format = WW3D_FORMAT_UNKNOWN);

	static void					Set_Render_Target (IDirect3DSurface8 *render_target, bool use_default_depth_buffer = false);
	static void					Set_Render_Target (IDirect3DSurface8* render_target, IDirect3DSurface8* dpeth_buffer);

	static void					Set_Render_Target (IDirect3DSwapChain8 *swap_chain);
	static bool					Is_Render_To_Texture() { return IsRenderToTexture; }

	static void					Set_Face_Culling_Disabled(bool disabled) { FaceCullingDisabled = disabled; }
	static bool					Is_Face_Culling_Disabled() { return FaceCullingDisabled; }

	// for depth map support KJM V
	static void Create_Render_Target
	(
		int width,
		int height,
		WW3DFormat format,
		WW3DZFormat zformat,
		TextureClass** target,
		ZTextureClass** depth_buffer
	);
	static void					Set_Render_Target_With_Z (TextureClass * texture, ZTextureClass* ztexture=nullptr);

	static void Set_Shadow_Map(int idx, ZTextureClass* ztex) { Shadow_Map[idx]=ztex; }
	static ZTextureClass* Get_Shadow_Map(int idx) { return Shadow_Map[idx]; }
	// for depth map support KJM ^

	// shader system updates KJM v
	static void Apply_Default_State();

	static void Set_Vertex_Shader(DWORD vertex_shader);
	static void Set_Pixel_Shader(DWORD pixel_shader);

	static void Set_Vertex_Shader_Constant(int reg, const void* data, int count);
	static void Set_Pixel_Shader_Constant(int reg, const void* data, int count);

#if defined(BUILD_WITH_D3D9)
	// Binds that skip what the device already has. Code that binds these any other way must call Forget_Bindings after.
	static void Bind_Vertex_Shader(IDirect3DVertexShader9* shader);
	static void Bind_Vertex_Declaration(IDirect3DVertexDeclaration9* declaration);
	static void Bind_FVF(DWORD fvf);
	static void Bind_Stream_Frequency(UINT stream, UINT setting);
	static void Forget_Bindings();
#endif

	// What the wrapper last bound, for passes that write the device directly and put it back.
	static DWORD Get_Pixel_Shader() { return Pixel_Shader; }
	static const Vector4* Peek_Pixel_Shader_Constants(int reg) { return &Pixel_Shader_Constants[reg]; }

	static DWORD Get_Vertex_Processing_Behavior() { return Vertex_Processing_Behavior; }

	// A device created hardware or software keeps that mode for its lifetime. A mixed one can switch, so it reports false.
	static bool Is_Hardware_Vertex_Processing() { return !(Vertex_Processing_Behavior & (D3DCREATE_SOFTWARE_VERTEXPROCESSING|D3DCREATE_MIXED_VERTEXPROCESSING)); }

	// Needed by scene lighting class
	static void						Set_Ambient(const Vector3& color);
	static const Vector3&		Get_Ambient() { return Ambient_Color; }
	// shader system updates KJM ^




	static IDirect3DDevice8* _Get_D3D_Device8() { return D3DDevice; }
	static IDirect3D8* _Get_D3D8() { return D3DInterface; }
	/// Returns the display format - added by TR for video playback - not part of W3D
	static WW3DFormat	getBackBufferFormat();
	static bool Reset_Device(bool reload_assets=true);

	static const DX8Caps*	Get_Current_Caps() { WWASSERT(CurrentCaps); return CurrentCaps; }

	static bool Registry_Save_Render_Device( const char * sub_key );
	static bool Registry_Load_Render_Device( const char * sub_key, bool resize_window );

	static const char* Get_DX8_Render_State_Name(D3DRENDERSTATETYPE state);
	static const char* Get_DX8_Texture_Stage_State_Name(D3DTEXTURESTAGESTATETYPE state);
	static unsigned Get_DX8_Render_State(D3DRENDERSTATETYPE state) { return RenderStates[state]; }

	// The device's value, from the cache unless an invalidation dropped it. Not for states D3D9 takes translated.
	static unsigned Get_Device_Render_State(D3DRENDERSTATETYPE state);
	static unsigned Get_Device_Texture_Stage_State(unsigned stage, D3DTEXTURESTAGESTATETYPE state);

	// Names of the specific values of render states and texture stage states
	static void Get_DX8_Texture_Stage_State_Value_Name(StringClass& name, D3DTEXTURESTAGESTATETYPE state, unsigned value);
	static void Get_DX8_Render_State_Value_Name(StringClass& name, D3DRENDERSTATETYPE state, unsigned value);

	static const char* Get_DX8_Texture_Address_Name(unsigned value);
	static const char* Get_DX8_Texture_Filter_Name(unsigned value);
	static const char* Get_DX8_Texture_Arg_Name(unsigned value);
	static const char* Get_DX8_Texture_Op_Name(unsigned value);
	static const char* Get_DX8_Texture_Transform_Flag_Name(unsigned value);
	static const char* Get_DX8_ZBuffer_Type_Name(unsigned value);
	static const char* Get_DX8_Fill_Mode_Name(unsigned value);
	static const char* Get_DX8_Shade_Mode_Name(unsigned value);
	static const char* Get_DX8_Blend_Name(unsigned value);
	static const char* Get_DX8_Cull_Mode_Name(unsigned value);
	static const char* Get_DX8_Cmp_Func_Name(unsigned value);
	static const char* Get_DX8_Fog_Mode_Name(unsigned value);
	static const char* Get_DX8_Stencil_Op_Name(unsigned value);
	static const char* Get_DX8_Material_Source_Name(unsigned value);
	static const char* Get_DX8_Vertex_Blend_Flag_Name(unsigned value);
	static const char* Get_DX8_Patch_Edge_Style_Name(unsigned value);
	static const char* Get_DX8_Debug_Monitor_Token_Name(unsigned value);
	static const char* Get_DX8_Blend_Op_Name(unsigned value);

	static void Invalidate_Cached_Render_States();

	static void Set_Draw_Polygon_Low_Bound_Limit(unsigned n) { DrawPolygonLowBoundLimit=n; }

protected:

	static bool	Create_Device();
	static void Release_Device();
#if defined(GENONLINE)
	static void Unbind_Device_Buffers();
#endif

	static void Reset_Statistics();
	static void Enumerate_Devices();
	static void Set_Default_Global_Render_States();

	/*
	** Device Selection Code.
	** For backward compatibility, the public interface for these functions is in the ww3d.
	** header file.  These functions are protected so that we aren't exposing two interfaces.
	*/
	static bool Set_Any_Render_Device();
	static bool	Set_Render_Device(const char * dev_name,int width=-1,int height=-1,int bits=-1,int windowed=-1,bool resize_window=false);
	static bool	Set_Render_Device(int dev=-1,int resx=-1,int resy=-1,int bits=-1,int windowed=-1,bool resize_window = false, bool reset_device = false, bool restore_assets=true);
	static bool Set_Next_Render_Device();
	static bool Toggle_Windowed();

	static int	Get_Render_Device_Count();
	static int	Get_Render_Device();
	static const RenderDeviceDescClass & Get_Render_Device_Desc(int deviceidx);
	static const char * Get_Render_Device_Name(int device_index);
	static bool Set_Device_Resolution(int width=-1,int height=-1,int bits=-1,int windowed=-1, bool resize_window=false);
	static void Get_Device_Resolution(int & set_w,int & set_h,int & set_bits,bool & set_windowed);
	static void Get_Render_Target_Resolution(int & set_w,int & set_h,int & set_bits,bool & set_windowed);
	static int	Get_Device_Resolution_Width() { return ResolutionWidth; }
	static int	Get_Device_Resolution_Height() { return ResolutionHeight; }

	static bool Registry_Save_Render_Device( const char *sub_key, int device, int width, int height, int depth, bool windowed, int texture_depth);
	static bool Registry_Load_Render_Device( const char * sub_key, char *device, int device_len, int &width, int &height, int &depth, int &windowed, int &texture_depth);
	static bool Is_Windowed() { return IsWindowed; }

	static void	Set_Texture_Bitdepth(int depth)	{ WWASSERT(depth==16 || depth==32); TextureBitDepth = depth; }
	static int	Get_Texture_Bitdepth()			{ return TextureBitDepth; }

	static void Set_MSAA_Mode(D3DMULTISAMPLE_TYPE mode) { MultiSampleAntiAliasing = mode; }
	static D3DMULTISAMPLE_TYPE Get_MSAA_Mode() { return MultiSampleAntiAliasing; }

	static void	Set_Swap_Interval(int swap);
	static int	Get_Swap_Interval();
	// -1 keeps vsync on in fullscreen and off in a window, 0 turns it off, 1 on. A change resets a live device.
	static void	Set_VSync_Mode(int mode);
	static bool	Is_VSync_On() { return Choose_Present_Interval() != D3DPRESENT_INTERVAL_IMMEDIATE; }
	// Rate in Hz at which Present paces frames, 0 while it does not wait for the display.
	static unsigned	Get_VSync_Refresh_Rate() { return D3DDevice != nullptr ? VSyncRefreshRate : 0; }
	// On keeps at most one frame queued ahead of the GPU; off leaves the driver's default. Direct3D 9 only.
	static void	Set_Low_Latency(bool on);
	static void Set_Polygon_Mode(int mode);

	/*
	** Internal functions
	*/
	static void Resize_And_Position_Window();
	static bool Find_Color_And_Z_Mode(int resx,int resy,int bitdepth,D3DFORMAT * set_colorbuffer,D3DFORMAT * set_backbuffer, D3DFORMAT * set_zmode);
	static bool Find_Color_Mode(D3DFORMAT colorbuffer, int resx, int resy, UINT *mode);
	static bool Find_Z_Mode(D3DFORMAT colorbuffer,D3DFORMAT backbuffer, D3DFORMAT *zmode);
	static bool Test_Z_Mode(D3DFORMAT colorbuffer,D3DFORMAT backbuffer, D3DFORMAT zmode);
	static void Compute_Caps(WW3DFormat display_format);

	/*
	** Protected Member Variables
	*/

	static DX8_CleanupHook *m_pCleanupHook;

	static RenderStateStruct			render_state;
	static unsigned						render_state_changed;
	static D3DMATRIX						DX8Transforms[D3DTS_WORLD+1];

	static bool								IsInitted;
	static bool								IsDeviceLost;
	static bool								IsDeviceRemoved;	///< The adapter is gone, so no reset brings the device back
#if defined(GENONLINE)
	static bool								DeviceResetFailed;	///< Until a Reset() succeeds the device only takes TestCooperativeLevel, Reset and Release
#endif
	static void *							Hwnd;
	static unsigned						_MainThreadID;

	static bool								_EnableTriangleDraw;

	static int								CurRenderDevice;
	static int								ResolutionWidth;
	static int								ResolutionHeight;
	static int								BitDepth;
	static int								TextureBitDepth;
	static bool								IsWindowed;
	static int								VSyncMode;
	static UINT Choose_Present_Interval();
	static unsigned						VSyncRefreshRate;
	static void Update_VSync_Refresh_Rate();
	static bool								LowLatency;
	static void Apply_Frame_Latency();
	static void Release_Frame_Query();
	static D3DFORMAT					DisplayFormat;
	static D3DMULTISAMPLE_TYPE	MultiSampleAntiAliasing;
	static float						SuperSampleScale;
	static unsigned						SuperSampleWidth;


	// shader system updates KJM v
	static DWORD							Vertex_Shader;
	static DWORD							Pixel_Shader;

	static Vector4							Vertex_Shader_Constants[MAX_VERTEX_SHADER_CONSTANTS];
	static Vector4							Pixel_Shader_Constants[MAX_PIXEL_SHADER_CONSTANTS];

	static LightEnvironmentClass*		Light_Environment;
#if defined(GENONLINE)
	static float						Emissive_Scale;
#endif

	static DWORD							Vertex_Processing_Behavior;

	static ZTextureClass*				Shadow_Map[MAX_SHADOW_MAPS];

	static Vector3							Ambient_Color;
	// shader system updates KJM ^

	static bool								world_identity;
	static unsigned						RenderStates[256];
#if defined(BUILD_WITH_D3D9)
	// D3D9 takes the base vertex index at the draw call rather than at SetIndices
	static UINT							CurrentBaseVertexIndex;
	static bool (*AdditionalPassCallback)(unsigned pass);

	// What the device has bound, so binding it again is skipped. Stream 0 and the indices are left out
	// because a DrawPrimitiveUP unbinds them behind the wrapper.
	static IDirect3DVertexShader9*		BoundVertexShader;
	static IDirect3DVertexDeclaration9*	BoundDeclaration;
	static DWORD							BoundFVF;
	static bool								BoundVertexShaderValid;
	static bool								BoundInputValid;
	static IDirect3DVertexBuffer8*		BoundStreamBuffer[MAX_VERTEX_STREAMS];
	static UINT							BoundStreamOffset[MAX_VERTEX_STREAMS];
	static UINT							BoundStreamStride[MAX_VERTEX_STREAMS];
	static bool								BoundStreamValid[MAX_VERTEX_STREAMS];
	static UINT							BoundStreamFrequency[MAX_VERTEX_STREAMS];
	static bool								BoundStreamFrequencyValid[MAX_VERTEX_STREAMS];

	// CONTRA_BINDCACHE=0 sends every bind, to rule the cache in or out of a rendering fault.
	static bool								BindFilter;
#endif
	static unsigned						TextureStageStates[MAX_TEXTURE_STAGES][32];
	static void Set_Cached_Texture(unsigned int stage, IDirect3DBaseTexture8* texture);
	static IDirect3DBaseTexture8 *	Textures[MAX_TEXTURE_STAGES];

	// Setting a render target or resetting the device resets the viewport, so both invalidate this.
	static D3DVIEWPORT8					CurrentViewport;
	static bool								CurrentViewportValid;

	// These fog settings are constant for all objects in a given scene,
	// unlike the matching renderstates which vary based on shader settings.
	static bool								FogEnable;
	static D3DCOLOR						FogColor;

	static DX8FrameStatistics			FrameStatistics;
	static bool								CurrentDX8LightEnables[4];
	static D3DLIGHT8							CurrentDX8Lights[4];

	static unsigned long FrameCount;

	static DX8Caps*						CurrentCaps;

	static D3DADAPTER_IDENTIFIER8		CurrentAdapterIdentifier;

	static IDirect3D8 *					D3DInterface;			//d3d8;
	static IDirect3DDevice8 *			D3DDevice;				//d3ddevice8;
	static bool								IsEx;

	// A flip model swap chain cannot be multisampled, so MSAA renders here and resolves at Present. Supersampling renders here too, larger.
	static IDirect3DSurface8 *			SceneRenderTarget;
	static IDirect3DSurface8 *			SceneDepthBuffer;
	// Without MSAA the scene's depth is an INTZ texture where the driver offers one, so shaders can read it
	static IDirect3DTexture8 *			SceneDepthTexture;
	static unsigned						SceneDepthWidth;
	static unsigned						SceneDepthHeight;
	// The device's own depth buffer, which the UI draws with once a supersampled scene is resolved
	static IDirect3DSurface8 *			DeviceDepthBuffer;
	// True from the resolve to the next frame's start, while the back buffer is the target
	static bool							SceneResolved;
	// Each halves the one before it, so a scene far larger than the screen reaches it with every pixel counted
	enum { MAX_SCENE_RESOLVE_STEPS = 4 };
	static IDirect3DSurface8 *			SceneResolveSteps[MAX_SCENE_RESOLVE_STEPS];
	static void Create_Scene_Target();
	static void Create_Scene_Depth_Texture(unsigned width, unsigned height);
	static void Release_Scene_Target();
	static void Bind_Scene_Target();

#if defined(BUILD_WITH_D3D9)
	// Without D3D9Ex, waiting on the last frame's event query holds the CPU to one frame ahead
	static IDirect3DQuery9 *				FrameQuery;
	static bool								FrameQueryIssued;
#endif

	static IDirect3DSurface8 *			CurrentRenderTarget;
	static IDirect3DSurface8 *			CurrentDepthBuffer;
	static IDirect3DSurface8 *			DefaultRenderTarget;
	static IDirect3DSurface8 *			DefaultDepthBuffer;

	static unsigned							DrawPolygonLowBoundLimit;

	static bool								IsRenderToTexture;
	static bool								FaceCullingDisabled;
	static ApplyHookType					ApplyHook;

	static int								ZBias;
	static float							ZNear;
	static float							ZFar;
	static D3DMATRIX					ProjectionMatrix;

	friend void DX8_Assert();
	friend class WW3D;
	friend class Renderer;
	friend class DX8IndexBufferClass;
	friend class DX8VertexBufferClass;
};

// shader system updates KJM v
WWINLINE void DX8Wrapper::Set_Vertex_Shader(DWORD vertex_shader)
{
#if 0 //(gth) some code is bypassing this accessor function so we can't count on this variable...
	// may be incorrect if shaders are created and destroyed dynamically
	if (Vertex_Shader==vertex_shader) return;
#endif

	Vertex_Shader=vertex_shader;
#if defined(BUILD_WITH_D3D9)
	// D3D8 overloaded this with either an FVF code or a shader handle; D3D9 splits them.
	if (Vertex_Shader & DX8_SHADER_HANDLE_TAG)
	{
		Bind_Vertex_Declaration(Peek_D3D9_Vertex_Declaration(Vertex_Shader));
		Bind_Vertex_Shader(Peek_D3D9_Vertex_Shader(Vertex_Shader));
	}
	else
	{
		Bind_Vertex_Shader(nullptr);
		Bind_FVF(Vertex_Shader);
	}
#else
	DX8CALL(SetVertexShader(Vertex_Shader));
#endif
}

#if defined(BUILD_WITH_D3D9)
WWINLINE void DX8Wrapper::Bind_Vertex_Shader(IDirect3DVertexShader9* shader)
{
	if (BoundVertexShaderValid && BoundVertexShader == shader) return;
	BoundVertexShader = shader;
	BoundVertexShaderValid = BindFilter;
	DX8CALL(SetVertexShader(shader));
}

// A declaration and an FVF replace each other on the device.
WWINLINE void DX8Wrapper::Bind_Vertex_Declaration(IDirect3DVertexDeclaration9* declaration)
{
	if (BoundInputValid && BoundDeclaration == declaration && declaration != nullptr) return;
	BoundDeclaration = declaration;
	BoundFVF = 0;
	BoundInputValid = BindFilter;
	DX8CALL(SetVertexDeclaration(declaration));
}

WWINLINE void DX8Wrapper::Bind_FVF(DWORD fvf)
{
	if (BoundInputValid && BoundDeclaration == nullptr && BoundFVF == fvf) return;
	BoundDeclaration = nullptr;
	BoundFVF = fvf;
	BoundInputValid = BindFilter;
	DX8CALL(SetFVF(fvf));
}

WWINLINE void DX8Wrapper::Bind_Stream_Frequency(UINT stream, UINT setting)
{
	if (stream < MAX_VERTEX_STREAMS)
	{
		if (BoundStreamFrequencyValid[stream] && BoundStreamFrequency[stream] == setting) return;
		BoundStreamFrequency[stream] = setting;
		BoundStreamFrequencyValid[stream] = BindFilter;
	}
	DX8CALL(SetStreamSourceFreq(stream, setting));
}
#endif

WWINLINE void DX8Wrapper::Set_Pixel_Shader(DWORD pixel_shader)
{
	// may be incorrect if shaders are created and destroyed dynamically
	if (Pixel_Shader==pixel_shader) return;

	Pixel_Shader=pixel_shader;
#if defined(BUILD_WITH_D3D9)
	DX8CALL(SetPixelShader(Peek_D3D9_Pixel_Shader(Pixel_Shader)));
#else
	DX8CALL(SetPixelShader(Pixel_Shader));
#endif
}

WWINLINE void DX8Wrapper::Set_Vertex_Shader_Constant(int reg, const void* data, int count)
{
	WWASSERT(reg>=0 && reg+count<=(int)MAX_VERTEX_SHADER_CONSTANTS);
	int memsize=sizeof(Vector4)*count;

	// may be incorrect if shaders are created and destroyed dynamically
	if (memcmp(data, &Vertex_Shader_Constants[reg],memsize)==0) return;

	memcpy(&Vertex_Shader_Constants[reg],data,memsize);
#if defined(BUILD_WITH_D3D9)
	// D3D9 splits the untyped setter by constant type; the engine only uses floats
	DX8CALL(SetVertexShaderConstantF(reg,static_cast<const float*>(data),count));
#else
	DX8CALL(SetVertexShaderConstant(reg,data,count));
#endif
}

WWINLINE void DX8Wrapper::Set_Pixel_Shader_Constant(int reg, const void* data, int count)
{
	WWASSERT(reg>=0 && reg+count<=(int)MAX_PIXEL_SHADER_CONSTANTS);
	if (reg<0 || reg+count>(int)MAX_PIXEL_SHADER_CONSTANTS)
	{
		return;
	}
	int memsize=sizeof(Vector4)*count;

	// may be incorrect if shaders are created and destroyed dynamically
	if (memcmp(data, &Pixel_Shader_Constants[reg],memsize)==0) return;

	memcpy(&Pixel_Shader_Constants[reg],data,memsize);
#if defined(BUILD_WITH_D3D9)
	DX8CALL(SetPixelShaderConstantF(reg,static_cast<const float*>(data),count));
#else
	DX8CALL(SetPixelShaderConstant(reg,data,count));
#endif
}
// shader system updates KJM ^

WWINLINE void DX8Wrapper::_Set_DX8_Transform(D3DTRANSFORMSTATETYPE transform, const D3DMATRIX& m)
{
	WWASSERT(transform<=D3DTS_WORLD);
#if 0 // (gth) this optimization is breaking generals because they set the transform behind our backs.
	if (mtx!=DX8Transforms[transform])
#endif
	{
		DX8Transforms[transform]=m;
		SNAPSHOT_SAY(("DX8 - SetTransform %d [%f,%f,%f,%f][%f,%f,%f,%f][%f,%f,%f,%f]",
			transform,
			m.m[0][0],m.m[0][1],m.m[0][2],m.m[0][3],
			m.m[1][0],m.m[1][1],m.m[1][2],m.m[1][3],
			m.m[2][0],m.m[2][1],m.m[2][2],m.m[2][3]));
		DX8_RECORD_MATRIX_CHANGE();
		DX8CALL(SetTransform(transform,&m));
	}
}

WWINLINE void DX8Wrapper::_Get_DX8_Transform(D3DTRANSFORMSTATETYPE transform, D3DMATRIX& m)
{
	// The world matrix is also written straight to the device, so its record cannot be trusted.
	const bool recorded=transform==D3DTS_VIEW || transform==D3DTS_PROJECTION ||
		(transform>=D3DTS_TEXTURE0 && transform<=D3DTS_TEXTURE7);
	if (!recorded)
	{
		DX8CALL(GetTransform(transform,&m));
		return;
	}

	// An invalidation zeroes the record, which no matrix in use is.
	D3DMATRIX& known=DX8Transforms[transform];
	const float* values=&known.m[0][0];
	bool dropped=true;
	for (int i=0;i<16;++i)
	{
		if (values[i]!=0.0f)
		{
			dropped=false;
			break;
		}
	}
	if (dropped)
	{
		DX8CALL(GetTransform(transform,&known));
	}
	m=known;
}

WWINLINE unsigned DX8Wrapper::Get_Device_Texture_Stage_State(unsigned stage, D3DTEXTURESTAGESTATETYPE state)
{
	DWORD value=0;
	if (stage>=MAX_TEXTURE_STAGES)
	{
		DX8CALL(GetTextureStageState(stage,state,&value));
		return value;
	}

	// Invalidate_Cached_Render_States leaves this marker in every entry.
	if (TextureStageStates[stage][(unsigned int)state]==0x12345678)
	{
		DX8CALL(GetTextureStageState(stage,state,&value));
		TextureStageStates[stage][(unsigned int)state]=value;
	}
	return TextureStageStates[stage][(unsigned int)state];
}

WWINLINE unsigned DX8Wrapper::Get_Device_Render_State(D3DRENDERSTATETYPE state)
{
	// Invalidate_Cached_Render_States leaves this marker in every entry.
	if (RenderStates[state]==0x12345678)
	{
		DWORD value=0;
		DX8CALL(GetRenderState(state,&value));
		RenderStates[state]=value;
	}
	return RenderStates[state];
}

// ----------------------------------------------------------------------------
//
// Set the index offset for the current index buffer
//
// ----------------------------------------------------------------------------

WWINLINE void DX8Wrapper::Set_Index_Buffer_Index_Offset(unsigned offset)
{
	if (render_state.index_base_offset==offset) return;
	render_state.index_base_offset=offset;
	render_state_changed|=INDEX_BUFFER_CHANGED;
}

// ----------------------------------------------------------------------------
// Set the fog settings. This function should be used, rather than setting the
// appropriate renderstates directly, because the shader sets some of the
// renderstates on a per-mesh / per-pass basis depending on global fog states
// (stored in the wrapper) as well as the shader settings.
// This function should be called rarely - once per scene would be appropriate.
// ----------------------------------------------------------------------------

WWINLINE void DX8Wrapper::Set_Fog(bool enable, const Vector3 &color, float start, float end)
{
	// Set global states
	FogEnable = enable;
	FogColor = Convert_Color(color,0.0f);

	// Invalidate the current shader (since the renderstates set by the shader
	// depend on the global fog settings as well as the actual shader settings)
	ShaderClass::Invalidate();

	// Set renderstates which are not affected by the shader
	Set_DX8_Render_State(D3DRS_FOGSTART, std::bit_cast<DWORD>(start));
	Set_DX8_Render_State(D3DRS_FOGEND,   std::bit_cast<DWORD>(end));
}


WWINLINE void DX8Wrapper::Set_Ambient(const Vector3& color)
{
	Ambient_Color=color;
	Set_DX8_Render_State(D3DRS_AMBIENT, DX8Wrapper::Convert_Color(color,0.0f));
}

// ----------------------------------------------------------------------------
//
// Set vertex buffer to be used in the subsequent render calls. If there was
// a vertex buffer being used earlier, release the reference to it. Passing
// nullptr just will release the vertex buffer.
//
// ----------------------------------------------------------------------------

WWINLINE void DX8Wrapper::Set_DX8_Material(const D3DMATERIAL8* mat)
{
	DX8_RECORD_MATERIAL_CHANGE();
	WWASSERT(mat);
	SNAPSHOT_SAY(("DX8 - SetMaterial"));
	DX8CALL(SetMaterial(mat));
}

WWINLINE void DX8Wrapper::Set_DX8_Light(int index, D3DLIGHT8* light)
{
	if (light) {
		// Most meshes share the scene's lights, so the device usually holds this one already
		if (CurrentDX8LightEnables[index] && memcmp(&CurrentDX8Lights[index], light, sizeof(D3DLIGHT8)) == 0) {
			return;
		}
		DX8_RECORD_LIGHT_CHANGE();
		DX8CALL(SetLight(index,light));
		DX8CALL(LightEnable(index,TRUE));
		CurrentDX8LightEnables[index]=true;
		CurrentDX8Lights[index]=*light;
		SNAPSHOT_SAY(("DX8 - SetLight %d",index));
	}
	else if (CurrentDX8LightEnables[index]) {
		DX8_RECORD_LIGHT_CHANGE();
		CurrentDX8LightEnables[index]=false;
		DX8CALL(LightEnable(index,FALSE));
		SNAPSHOT_SAY(("DX8 - DisableLight %d",index));
	}
}

WWINLINE void DX8Wrapper::Set_DX8_Render_State(D3DRENDERSTATETYPE state, unsigned value)
{
	if (state == D3DRS_CULLMODE && FaceCullingDisabled)
	{
		value = D3DCULL_NONE;
	}

	// Can't monitor state changes because setShader call to GERD may change the states!
	if (RenderStates[state]==value) return;

#ifdef DEBUG_LOGGING
	if (WW3D::Is_Snapshot_Activated()) {
		StringClass value_name(0,true);
		Get_DX8_Render_State_Value_Name(value_name,state,value);
		SNAPSHOT_SAY(("DX8 - SetRenderState(state: %s, value: %s)",
			Get_DX8_Render_State_Name(state),
			value_name.str()));
	}
#endif

	RenderStates[state]=value;
#if defined(BUILD_WITH_D3D9)
	Set_D3D9_Render_State(state, value);
#else
	DX8CALL(SetRenderState( state, value ));
#endif
	DX8_RECORD_RENDER_STATE_CHANGE();
}

#if defined(BUILD_WITH_D3D9)
WWINLINE void DX8Wrapper::Set_D3D9_Render_State(D3DRENDERSTATETYPE state, unsigned value)
{
	switch (state)
	{
	case D3DRS_ZBIAS:
		{
			// D3D8 took a 0..16 integer biased toward the viewer; D3D9 takes a float
			// bias added to the depth value, so the sign flips.
			const float bias = -static_cast<float>(value) * DX8_DEPTH_BIAS_SCALE;
			DX8CALL(SetRenderState( D3DRS_DEPTHBIAS, *reinterpret_cast<const DWORD*>(&bias) ));
		}
		return;

	case D3DRS_SOFTWAREVERTEXPROCESSING:
		// Only a mixed-mode device can switch
		if (Vertex_Processing_Behavior & D3DCREATE_MIXED_VERTEXPROCESSING)
		{
			DX8CALL(SetSoftwareVertexProcessing( value ));
		}
		return;

	// No D3D9 equivalent. N-patches are gated on Support_NPatches(), which no
	// modern driver reports, so that path is already dead.
	case D3DRS_EDGEANTIALIAS:
	case D3DRS_LINEPATTERN:
	case D3DRS_ZVISIBLE:
	case D3DRS_PATCHSEGMENTS:
		return;

	default:
		DX8CALL(SetRenderState( state, value ));
		return;
	}
}
#endif

WWINLINE void DX8Wrapper::Set_DX8_Clip_Plane(DWORD Index, CONST float* pPlane)
{
	DX8CALL(SetClipPlane( Index, pPlane ));
}

WWINLINE void DX8Wrapper::Set_DX8_Texture_Stage_State(unsigned stage, D3DTEXTURESTAGESTATETYPE state, unsigned value)
{
  	if (stage >= MAX_TEXTURE_STAGES)
  	{	DX8CALL(SetTextureStageState( stage, state, value ));
  		return;
  	}

	// Can't monitor state changes because setShader call to GERD may change the states!
	if (TextureStageStates[stage][(unsigned int)state]==value) return;

#ifdef DEBUG_LOGGING
	if (WW3D::Is_Snapshot_Activated()) {
		StringClass value_name(0,true);
		Get_DX8_Texture_Stage_State_Value_Name(value_name,state,value);
		SNAPSHOT_SAY(("DX8 - SetTextureStageState(stage: %d, state: %s, value: %s)",
			stage,
			Get_DX8_Texture_Stage_State_Name(state),
			value_name.str()));
	}
#endif

	TextureStageStates[stage][(unsigned int)state]=value;
#if defined(BUILD_WITH_D3D9)
	Set_D3D9_Texture_Stage_State(stage, state, value);
#else
	DX8CALL(SetTextureStageState( stage, state, value ));
#endif
	DX8_RECORD_TEXTURE_STAGE_STATE_CHANGE();
}

#if defined(BUILD_WITH_D3D9)
WWINLINE void DX8Wrapper::Set_D3D9_Texture_Stage_State(unsigned stage, D3DTEXTURESTAGESTATETYPE state, unsigned value)
{
	switch (state)
	{
	case D3DTSS_ADDRESSU:  DX8CALL(SetSamplerState( stage, D3DSAMP_ADDRESSU, value ));  return;
	case D3DTSS_ADDRESSV:  DX8CALL(SetSamplerState( stage, D3DSAMP_ADDRESSV, value ));  return;
	case D3DTSS_ADDRESSW:  DX8CALL(SetSamplerState( stage, D3DSAMP_ADDRESSW, value ));  return;
	case D3DTSS_BORDERCOLOR:   DX8CALL(SetSamplerState( stage, D3DSAMP_BORDERCOLOR, value ));   return;
	case D3DTSS_MIPMAPLODBIAS: DX8CALL(SetSamplerState( stage, D3DSAMP_MIPMAPLODBIAS, value )); return;
	case D3DTSS_MAXMIPLEVEL:   DX8CALL(SetSamplerState( stage, D3DSAMP_MAXMIPLEVEL, value ));   return;
	case D3DTSS_MAXANISOTROPY: DX8CALL(SetSamplerState( stage, D3DSAMP_MAXANISOTROPY, value )); return;

	// D3D9 dropped the cubic filter modes
	case D3DTSS_MAGFILTER:
		DX8CALL(SetSamplerState( stage, D3DSAMP_MAGFILTER, Filter_To_D3D9(value) ));
		return;
	case D3DTSS_MINFILTER:
		DX8CALL(SetSamplerState( stage, D3DSAMP_MINFILTER, Filter_To_D3D9(value) ));
		return;
	case D3DTSS_MIPFILTER:
		DX8CALL(SetSamplerState( stage, D3DSAMP_MIPFILTER, Filter_To_D3D9(value) ));
		return;

	default:
		DX8CALL(SetTextureStageState( stage, state, value ));
		return;
	}
}

WWINLINE unsigned DX8Wrapper::Filter_To_D3D9(unsigned value)
{
	if (value == D3DTEXF_FLATCUBIC_D3D8 || value == D3DTEXF_GAUSSIANCUBIC_D3D8)
	{
		return D3DTEXF_LINEAR;
	}
	return value;
}
#endif

WWINLINE void DX8Wrapper::Set_Cached_Texture(unsigned int stage, IDirect3DBaseTexture8* texture)
{
#if defined(BUILD_WITH_D3D9)
	if (RenderThreadClass::Hold_Cached_Texture(stage, texture))
	{
		Textures[stage] = texture;
		return;
	}
#endif
	if (Textures[stage]) Textures[stage]->Release();
	Textures[stage] = texture;
	if (Textures[stage]) Textures[stage]->AddRef();
}

WWINLINE void DX8Wrapper::Set_DX8_Texture(unsigned int stage, IDirect3DBaseTexture8* texture)
{
  	if (stage >= MAX_TEXTURE_STAGES)
  	{	DX8CALL(SetTexture(stage, texture));
  		return;
  	}

	if (Textures[stage]==texture) return;

	SNAPSHOT_SAY(("DX8 - SetTexture(%x) ",texture));

	Set_Cached_Texture(stage, texture);
	DX8CALL(SetTexture(stage, texture));
	DX8_RECORD_TEXTURE_CHANGE();
}

WWINLINE void DX8Wrapper::Set_DX8_Stream_Source(UINT stream, IDirect3DVertexBuffer8* vertex_buffer, UINT offset, UINT stride)
{
#if defined(BUILD_WITH_D3D9)
	if (stream > 0 && stream < MAX_VERTEX_STREAMS)
	{
		if (BoundStreamValid[stream] && BoundStreamBuffer[stream] == vertex_buffer &&
			BoundStreamOffset[stream] == offset && BoundStreamStride[stream] == stride)
		{
			return;
		}
		BoundStreamBuffer[stream] = vertex_buffer;
		BoundStreamOffset[stream] = offset;
		BoundStreamStride[stream] = stride;
		BoundStreamValid[stream] = BindFilter;
	}
	DX8CALL(SetStreamSource(stream, vertex_buffer, offset, stride));
#else
	// D3D8 has no stream offset; callers must rebase the buffer pointer instead
	WWASSERT(offset == 0);
	DX8CALL(SetStreamSource(stream, vertex_buffer, stride));
#endif
}

WWINLINE void DX8Wrapper::Set_DX8_Indices(IDirect3DIndexBuffer8* index_buffer, UINT base_vertex_index)
{
#if defined(BUILD_WITH_D3D9)
	// D3D9 takes the base vertex index at the draw call instead, so hold it until then.
	CurrentBaseVertexIndex = base_vertex_index;
	DX8CALL(SetIndices(index_buffer));
#else
	DX8CALL(SetIndices(index_buffer, base_vertex_index));
#endif
}

WWINLINE void DX8Wrapper::Draw_DX8_Indexed_Primitive(D3DPRIMITIVETYPE type, UINT min_index, UINT vertex_count, UINT start_index, UINT primitive_count)
{
#if defined(BUILD_WITH_D3D9)
	// D3D9 takes the base vertex index here rather than at SetIndices, so it comes
	// from whichever caller bound the index buffer last.
	DX8CALL(DrawIndexedPrimitive(type, (INT)CurrentBaseVertexIndex, min_index, vertex_count, start_index, primitive_count));
	for (unsigned pass = 1; AdditionalPassCallback != nullptr && AdditionalPassCallback(pass); pass++)
	{
		DX8CALL(DrawIndexedPrimitive(type, (INT)CurrentBaseVertexIndex, min_index, vertex_count, start_index, primitive_count));
		DX8_RECORD_DRAW_CALLS();
	}
#else
	DX8CALL(DrawIndexedPrimitive(type, min_index, vertex_count, start_index, primitive_count));
#endif
}

WWINLINE HRESULT DX8Wrapper::Set_DX8_Render_Target_Surfaces(IDirect3DSurface8* render_target, IDirect3DSurface8* depth_stencil)
{
	HRESULT hr;
	CurrentViewportValid = false;
#if defined(BUILD_WITH_D3D9)
	DX8CALL_HRES(SetRenderTarget(0, render_target), hr);
	if (SUCCEEDED(hr))
	{
		// D3D8 passed the depth stencil alongside the target; D3D9 sets it separately
		DX8CALL_HRES(SetDepthStencilSurface(depth_stencil), hr);
	}
#else
	DX8CALL_HRES(SetRenderTarget(render_target, depth_stencil), hr);
#endif
	return hr;
}

#if !defined(BUILD_WITH_D3D9)
WWINLINE HRESULT DX8Wrapper::_Copy_DX8_Rects(
  IDirect3DSurface8* pSourceSurface,
  CONST RECT* pSourceRectsArray,
  UINT cRects,
  IDirect3DSurface8* pDestinationSurface,
  CONST POINT* pDestPointsArray
)
{
	HRESULT hr;
	DX8CALL_HRES(CopyRects(
  pSourceSurface,
  pSourceRectsArray,
  cRects,
  pDestinationSurface,
  pDestPointsArray), hr);
	return hr;
}
#endif

WWINLINE Vector4 DX8Wrapper::Convert_Color(unsigned color)
{
	Vector4 col;
	col[3]=((color&0xff000000)>>24)/255.0f;
	col[0]=((color&0xff0000)>>16)/255.0f;
	col[1]=((color&0xff00)>>8)/255.0f;
	col[2]=((color&0xff)>>0)/255.0f;
//	col=Vector4(1.0f,1.0f,1.0f,1.0f);
	return col;
}

#if 0
WWINLINE unsigned int DX8Wrapper::Convert_Color(const Vector3& color, const float alpha)
{
	WWASSERT(color.X<=1.0f);
	WWASSERT(color.Y<=1.0f);
	WWASSERT(color.Z<=1.0f);
	WWASSERT(alpha<=1.0f);
	WWASSERT(color.X>=0.0f);
	WWASSERT(color.Y>=0.0f);
	WWASSERT(color.Z>=0.0f);
	WWASSERT(alpha>=0.0f);

	return D3DCOLOR_COLORVALUE(color.X,color.Y,color.Z,alpha);
}
WWINLINE unsigned int DX8Wrapper::Convert_Color(const Vector4& color)
{
	WWASSERT(color.X<=1.0f);
	WWASSERT(color.Y<=1.0f);
	WWASSERT(color.Z<=1.0f);
	WWASSERT(color.W<=1.0f);
	WWASSERT(color.X>=0.0f);
	WWASSERT(color.Y>=0.0f);
	WWASSERT(color.Z>=0.0f);
	WWASSERT(color.W>=0.0f);

	return D3DCOLOR_COLORVALUE(color.X,color.Y,color.Z,color.W);
}
#else

// ----------------------------------------------------------------------------
//
// Convert RGBA color from float vector to 32 bit integer
// Note: Color vector needs to be clamped to [0...1] range!
//
// ----------------------------------------------------------------------------

WWINLINE unsigned int DX8Wrapper::Convert_Color(const Vector3& color,float alpha)
{
#if defined(_MSC_VER) && _MSC_VER < 1300
	const float scale = 255.0;
	unsigned int col;

	// Multiply r, g, b and a components (0.0,...,1.0) by 255 and convert to integer. Or the integer values togerher
	// such that 32 bit integer has AAAAAAAARRRRRRRRGGGGGGGGBBBBBBBB.
	__asm
	{
		sub	esp,20					// space for a, r, g and b float plus fpu rounding mode

		// Store the fpu rounding mode

		fwait
		fstcw		[esp+16]				// store control word to stack
		mov		eax,[esp+16]		// load it to eax
		mov		edi,eax				// take copy
		and		eax,~(1024|2048)	// mask out certain bits
		or			eax,(1024|2048)	// or with precision control value "truncate"
		sub		edi,eax				// did it change?
		jz			skip					// .. if not, skip
		mov		[esp],eax			// .. change control word
		fldcw		[esp]
skip:

		// Convert the color

		mov	esi,dword ptr color
		fld	dword ptr[scale]

		fld	dword ptr[esi]			// r
		fld	dword ptr[esi+4]		// g
		fld	dword ptr[esi+8]		// b
		fld	dword ptr[alpha]		// a
		fld	st(4)
		fmul	st(4),st
		fmul	st(3),st
		fmul	st(2),st
		fmulp	st(1),st
		fistp	dword ptr[esp+0]		// a
		fistp	dword ptr[esp+4]		// b
		fistp	dword ptr[esp+8]		// g
		fistp	dword ptr[esp+12]		// r
		mov	ecx,[esp]				// a
		mov	eax,[esp+4]				// b
		mov	edx,[esp+8]				// g
		mov	ebx,[esp+12]			// r
		shl	ecx,24					// a << 24
		shl	ebx,16					// r << 16
		shl	edx,8						//	g << 8
		or		eax,ecx					// (a << 24) | b
		or		eax,ebx					// (a << 24) | (r << 16) | b
		or		eax,edx					// (a << 24) | (r << 16) | (g << 8) | b

		fstp	st(0)

		// Restore fpu rounding mode

		cmp	edi,0					// did we change the value?
		je		not_changed			// nope... skip now...
		fwait
		fldcw	[esp+16];
not_changed:
		add	esp,20

		mov	col,eax
	}
	return col;
#else
	return color.Convert_To_ARGB(alpha);
#endif // defined(_MSC_VER) && _MSC_VER < 1300
}

// ----------------------------------------------------------------------------
//
// Clamp color vector to [0...1] range
//
// ----------------------------------------------------------------------------

WWINLINE void DX8Wrapper::Clamp_Color(Vector4& color)
{
#if defined(_MSC_VER) && _MSC_VER < 1300
	if (CPUDetectClass::Has_CMOV_Instruction()) {
	__asm
	{
		mov	esi,dword ptr color

		mov edx,0x3f800000

		mov edi,dword ptr[esi]
		mov ebx,edi
		sar edi,31
		not edi			// mask is now zero if negative value
		and edi,ebx
		cmp edi,edx		// if no less than 1.0 set to 1.0
		cmovnb edi,edx
		mov dword ptr[esi],edi

		mov edi,dword ptr[esi+4]
		mov ebx,edi
		sar edi,31
		not edi			// mask is now zero if negative value
		and edi,ebx
		cmp edi,edx		// if no less than 1.0 set to 1.0
		cmovnb edi,edx
		mov dword ptr[esi+4],edi

		mov edi,dword ptr[esi+8]
		mov ebx,edi
		sar edi,31
		not edi			// mask is now zero if negative value
		and edi,ebx
		cmp edi,edx		// if no less than 1.0 set to 1.0
		cmovnb edi,edx
		mov dword ptr[esi+8],edi

		mov edi,dword ptr[esi+12]
		mov ebx,edi
		sar edi,31
		not edi			// mask is now zero if negative value
		and edi,ebx
		cmp edi,edx		// if no less than 1.0 set to 1.0
		cmovnb edi,edx
		mov dword ptr[esi+12],edi
	}
	return;
	}
#endif // defined(_MSC_VER) && _MSC_VER < 1300

	for (int i=0;i<4;++i) {
		float f=(color[i]<0.0f) ? 0.0f : color[i];
		color[i]=(f>1.0f) ? 1.0f : f;
	}
}

// ----------------------------------------------------------------------------
//
// Convert RGBA color from float vector to 32 bit integer
//
// ----------------------------------------------------------------------------

WWINLINE unsigned int DX8Wrapper::Convert_Color(const Vector4& color)
{
	return Convert_Color(Vector3(color.X,color.Y,color.Z),color.W);
}

WWINLINE unsigned int DX8Wrapper::Convert_Color_Clamp(const Vector4& color)
{
	Vector4 clamped_color=color;
	DX8Wrapper::Clamp_Color(clamped_color);
	return Convert_Color(clamped_color);
}

#endif


WWINLINE void DX8Wrapper::Set_Alpha (const float alpha, unsigned int &color)
{
	unsigned char *component = (unsigned char*) &color;

	component [3] = 255.0f * alpha;
}

WWINLINE void DX8Wrapper::Get_Render_State(RenderStateStruct& state)
{
	state=render_state;
}

WWINLINE void DX8Wrapper::Get_Shader(ShaderClass& shader)
{
	shader=render_state.shader;
}

WWINLINE void DX8Wrapper::Set_Texture(unsigned stage,TextureBaseClass* texture)
{
	WWASSERT(stage<(unsigned int)CurrentCaps->Get_Max_Textures_Per_Pass());
	if (texture==render_state.Textures[stage]) return;
	REF_PTR_SET(render_state.Textures[stage],texture);
	render_state_changed|=(TEXTURE0_CHANGED<<stage);
}

WWINLINE void DX8Wrapper::Set_Material(const VertexMaterialClass* material)
{
/*	if (material && render_state.material &&
		// !stricmp(material->Get_Name(),render_state.material->Get_Name())) {
		material->Get_CRC()!=render_state.material->Get_CRC()) {
		return;
	}
*/
//	if (material==render_state.material) {
//		return;
//	}
	REF_PTR_SET(render_state.material,const_cast<VertexMaterialClass*>(material));
	render_state_changed|=MATERIAL_CHANGED;
	SNAPSHOT_SAY(("DX8Wrapper::Set_Material(%s)",material ? material->Get_Name() : "null"));
}

WWINLINE void DX8Wrapper::Set_Shader(const ShaderClass& shader)
{
	if (!ShaderClass::ShaderDirty && ((unsigned&)shader==(unsigned&)render_state.shader)) {
		return;
	}
	render_state.shader=shader;
	render_state_changed|=SHADER_CHANGED;

	SNAPSHOT_SAY(("DX8Wrapper::Set_Shader(%s)",shader.Get_Description().str()));
}

WWINLINE void DX8Wrapper::Set_Projection_Transform_With_Z_Bias(const Matrix4x4& matrix, float znear, float zfar)
{
	ZFar=zfar;
	ZNear=znear;
	ProjectionMatrix=To_D3DMATRIX(matrix);

	if (!Get_Current_Caps()->Support_ZBias() && ZNear!=ZFar) {
		D3DMATRIX tmp=ProjectionMatrix;
		float tmp_zbias=ZBias;
		tmp_zbias*=(1.0f/16.0f);
		tmp_zbias*=1.0f / (ZFar - ZNear);
		tmp.m[2][2]-=tmp_zbias*tmp.m[3][2];
		DX8Transforms[D3DTS_PROJECTION]=tmp;
		DX8CALL(SetTransform(D3DTS_PROJECTION,&tmp));
	}
	else {
		DX8Transforms[D3DTS_PROJECTION]=ProjectionMatrix;
		DX8CALL(SetTransform(D3DTS_PROJECTION,&ProjectionMatrix));
	}
}

WWINLINE void DX8Wrapper::Set_Transform(D3DTRANSFORMSTATETYPE transform,const Matrix4x4& m)
{
	switch ((int)transform) {
	case D3DTS_WORLD:
		render_state.world=To_D3DMATRIX(m);
		render_state_changed|=(unsigned)WORLD_CHANGED;
		render_state_changed&=~(unsigned)WORLD_IDENTITY;
		break;
	case D3DTS_VIEW:
		render_state.view=To_D3DMATRIX(m);
		render_state_changed|=(unsigned)VIEW_CHANGED;
		render_state_changed&=~(unsigned)VIEW_IDENTITY;
		break;
	case D3DTS_PROJECTION:
		{
			D3DMATRIX ProjectionMatrix=To_D3DMATRIX(m);
			ZFar=0.0f;
			ZNear=0.0f;
			DX8Transforms[D3DTS_PROJECTION]=ProjectionMatrix;
			DX8CALL(SetTransform(D3DTS_PROJECTION,&ProjectionMatrix));
		}
		break;
	default:
		DX8_RECORD_MATRIX_CHANGE();
		D3DMATRIX dxm=To_D3DMATRIX(m);
		if ((unsigned)transform<=D3DTS_WORLD)
		{
			DX8Transforms[transform]=dxm;
		}
		DX8CALL(SetTransform(transform,&dxm));
		break;
	}
}

WWINLINE void DX8Wrapper::Set_Transform(D3DTRANSFORMSTATETYPE transform,const Matrix3D& m)
{
	switch ((int)transform) {
	case D3DTS_WORLD:
		render_state.world=To_D3DMATRIX(m);
		render_state_changed|=(unsigned)WORLD_CHANGED;
		render_state_changed&=~(unsigned)WORLD_IDENTITY;
		break;
	case D3DTS_VIEW:
		render_state.view=To_D3DMATRIX(m);
		render_state_changed|=(unsigned)VIEW_CHANGED;
		render_state_changed&=~(unsigned)VIEW_IDENTITY;
		break;
	default:
		DX8_RECORD_MATRIX_CHANGE();
		D3DMATRIX dxm=To_D3DMATRIX(m);
		if ((unsigned)transform<=D3DTS_WORLD)
		{
			DX8Transforms[transform]=dxm;
		}
		DX8CALL(SetTransform(transform,&dxm));
		break;
	}
}

WWINLINE bool DX8Wrapper::Is_World_Identity()
{
	return !!(render_state_changed&(unsigned)WORLD_IDENTITY);
}

WWINLINE bool DX8Wrapper::Is_View_Identity()
{
	return !!(render_state_changed&(unsigned)VIEW_IDENTITY);
}

WWINLINE void DX8Wrapper::Get_Transform(D3DTRANSFORMSTATETYPE transform, Matrix4x4& m)
{
	switch ((int)transform) {
	case D3DTS_WORLD:
		if (render_state_changed&WORLD_IDENTITY) m.Make_Identity();
		else m=To_Matrix4x4(render_state.world);
		break;
	case D3DTS_VIEW:
		if (render_state_changed&VIEW_IDENTITY) m.Make_Identity();
		else m=To_Matrix4x4(render_state.view);
		break;
	default:
		D3DMATRIX dxm;
		_Get_DX8_Transform(transform,dxm);
		m=To_Matrix4x4(dxm);
		break;
	}
}

WWINLINE void DX8Wrapper::Set_Render_State(const RenderStateStruct& state)
{
	int i;

	if (render_state.index_buffer) {
		render_state.index_buffer->Release_Engine_Ref();
	}

	for (i=0;i<MAX_VERTEX_STREAMS;++i)
	{
		if (render_state.vertex_buffers[i])
		{
			render_state.vertex_buffers[i]->Release_Engine_Ref();
		}
	}

	render_state=state;
	render_state_changed=0xffffffff;

	if (render_state.index_buffer) {
		render_state.index_buffer->Add_Engine_Ref();
	}

	for (i=0;i<MAX_VERTEX_STREAMS;++i)
	{
		if (render_state.vertex_buffers[i])
		{
			render_state.vertex_buffers[i]->Add_Engine_Ref();
		}
	}
}

WWINLINE void DX8Wrapper::Release_Render_State()
{
	int i;

	if (render_state.index_buffer) {
		render_state.index_buffer->Release_Engine_Ref();
	}

	for (i=0;i<MAX_VERTEX_STREAMS;++i) {
		if (render_state.vertex_buffers[i]) {
			render_state.vertex_buffers[i]->Release_Engine_Ref();
		}
	}

	for (i=0;i<MAX_VERTEX_STREAMS;++i) {
		REF_PTR_RELEASE(render_state.vertex_buffers[i]);
	}
	REF_PTR_RELEASE(render_state.index_buffer);
	REF_PTR_RELEASE(render_state.material);


	for (i=0;i<MAX_TEXTURE_STAGES;++i)
	{
		REF_PTR_RELEASE(render_state.Textures[i]);
	}
}


WWINLINE RenderStateStruct::RenderStateStruct()
	:
	material(0),
	index_buffer(0)
{
	unsigned i;
	for (i=0;i<MAX_VERTEX_STREAMS;++i) vertex_buffers[i]=0;
	for (i=0;i<MAX_TEXTURE_STAGES;++i) Textures[i]=0;
}

WWINLINE RenderStateStruct::~RenderStateStruct()
{
	unsigned i;
	REF_PTR_RELEASE(material);
	for (i=0;i<MAX_VERTEX_STREAMS;++i) {
		REF_PTR_RELEASE(vertex_buffers[i]);
	}
	REF_PTR_RELEASE(index_buffer);

	for (i=0;i<MAX_TEXTURE_STAGES;++i)
	{
		REF_PTR_RELEASE(Textures[i]);
	}
}


WWINLINE RenderStateStruct& RenderStateStruct::operator= (const RenderStateStruct& src)
{
	unsigned i;
	REF_PTR_SET(material,src.material);
	for (i=0;i<MAX_VERTEX_STREAMS;++i) {
		REF_PTR_SET(vertex_buffers[i],src.vertex_buffers[i]);
	}
	REF_PTR_SET(index_buffer,src.index_buffer);

	for (i=0;i<MAX_TEXTURE_STAGES;++i)
	{
		REF_PTR_SET(Textures[i],src.Textures[i]);
	}

	LightEnable[0]=src.LightEnable[0];
	LightEnable[1]=src.LightEnable[1];
	LightEnable[2]=src.LightEnable[2];
	LightEnable[3]=src.LightEnable[3];
	if (LightEnable[0]) {
		Lights[0]=src.Lights[0];
		if (LightEnable[1]) {
			Lights[1]=src.Lights[1];
			if (LightEnable[2]) {
				Lights[2]=src.Lights[2];
				if (LightEnable[3]) {
					Lights[3]=src.Lights[3];
				}
			}
		}
	}

	shader=src.shader;
	world=src.world;
	view=src.view;
	for (i=0;i<MAX_VERTEX_STREAMS;++i) {
		vertex_buffer_types[i]=src.vertex_buffer_types[i];
	}
	index_buffer_type=src.index_buffer_type;
	vba_offset=src.vba_offset;
	vba_count=src.vba_count;
	iba_offset=src.iba_offset;
	index_base_offset=src.index_base_offset;

	return *this;
}
