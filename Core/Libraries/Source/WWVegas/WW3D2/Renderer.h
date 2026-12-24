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

// TheSuperHackers @refactor bobtista 08/10/2026 Static rendering interface so WW3D2
// rendering can be re-targeted to other backends. The build links exactly one
// backend, and that backend defines the methods below. The DX8 backend is the
// reference implementation.

#pragma once

#include "WW3D2/ww3dformat.h"

// Forward declarations keep this header includable without pulling in the full
// WW3D2 header graph. All W3D classes below are passed by pointer or reference.

class CubeTextureClass;
class DX8IndexBufferClass;
class DX8VertexBufferClass;
class DynamicIBAccessClass;
class DynamicVBAccessClass;
class IndexBufferClass;
class LightClass;
class LightEnvironmentClass;
class Matrix3D;
class Matrix4x4;
class ShaderClass;
class SurfaceClass;
class TextureBaseClass;
class TextureClass;
class TextureLoadTaskClass;
class Vector3;
class VertexBufferClass;
class VertexMaterialClass;
class VolumeTextureClass;
class ZTextureClass;

struct IDirect3DBaseTexture9;
struct _D3DLIGHT9;
struct _D3DMATERIAL9;
struct _D3DVERTEXELEMENT9;
struct _D3DVIEWPORT9;
struct IDirect3DIndexBuffer9;
struct IDirect3DSurface9;
struct IDirect3DTexture9;
struct IDirect3DVertexBuffer9;
struct IDirect3DVertexDeclaration9;
struct tagPOINT;
struct IDirect3DPixelShader9;
struct IDirect3DVertexShader9;
struct tagRECT;
struct _D3DMATRIX;

struct RenderViewport
{
    unsigned int x;
    unsigned int y;
    unsigned int width;
    unsigned int height;
    float min_z;
    float max_z;
};

enum RenderTransform
{
    RenderTransform_World,
    RenderTransform_View,
    RenderTransform_Projection
};

enum RenderFillMode
{
    RenderFillMode_Point,
    RenderFillMode_Wireframe,
    RenderFillMode_Solid
};

typedef unsigned int RenderColorWriteMask;
enum RenderColorWriteMask_ CPP_11(: RenderColorWriteMask)
{
    RenderColorWrite_None = 0,
    RenderColorWrite_Red = 1 << 0,
    RenderColorWrite_Green = 1 << 1,
    RenderColorWrite_Blue = 1 << 2,
    RenderColorWrite_Alpha = 1 << 3,
    RenderColorWrite_RGB = RenderColorWrite_Red | RenderColorWrite_Green | RenderColorWrite_Blue
};

enum RenderTexcoordSource
{
    RenderTexcoordSource_MeshUV,
    RenderTexcoordSource_CameraSpaceNormal,
    RenderTexcoordSource_CameraSpacePosition,
    RenderTexcoordSource_CameraSpaceReflection
};

enum RenderCompare
{
    RenderCompare_Never,
    RenderCompare_Less,
    RenderCompare_Equal,
    RenderCompare_LessEqual,
    RenderCompare_Greater,
    RenderCompare_NotEqual,
    RenderCompare_GreaterEqual,
    RenderCompare_Always
};

enum RenderBlend
{
    RenderBlend_Zero,
    RenderBlend_One,
    RenderBlend_SrcColor,
    RenderBlend_InvSrcColor,
    RenderBlend_SrcAlpha,
    RenderBlend_InvSrcAlpha,
    RenderBlend_DestAlpha,
    RenderBlend_InvDestAlpha,
    RenderBlend_DestColor,
    RenderBlend_InvDestColor,
    RenderBlend_SrcAlphaSat
};

enum RenderBlendOp
{
    RenderBlendOp_Add,
    RenderBlendOp_Subtract,
    RenderBlendOp_RevSubtract,
    RenderBlendOp_Min,
    RenderBlendOp_Max
};

enum RenderStencilOp
{
    RenderStencilOp_Keep,
    RenderStencilOp_Zero,
    RenderStencilOp_Replace,
    RenderStencilOp_IncrementSaturate,
    RenderStencilOp_DecrementSaturate,
    RenderStencilOp_Invert,
    RenderStencilOp_Increment,
    RenderStencilOp_Decrement
};

enum RenderCull
{
    RenderCull_None = 1,
    RenderCull_CW = 2,
    RenderCull_CCW = 3
};

enum RenderShade
{
    RenderShade_Flat,
    RenderShade_Gouraud,
    RenderShade_Phong
};

enum RenderTextureFilterCapability
{
    RenderTextureFilterCapability_MinLinear,
    RenderTextureFilterCapability_MagLinear,
    RenderTextureFilterCapability_MipLinear,
    RenderTextureFilterCapability_MinAnisotropic,
    RenderTextureFilterCapability_MagAnisotropic
};

enum RenderTextureOpCapability
{
    RenderTextureOpCapability_Disable,
    RenderTextureOpCapability_SelectArg1,
    RenderTextureOpCapability_SelectArg2,
    RenderTextureOpCapability_Modulate,
    RenderTextureOpCapability_Modulate2X,
    RenderTextureOpCapability_Add,
    RenderTextureOpCapability_AddSigned,
    RenderTextureOpCapability_AddSigned2X,
    RenderTextureOpCapability_Subtract,
    RenderTextureOpCapability_AddSmooth,
    RenderTextureOpCapability_BlendTextureAlpha,
    RenderTextureOpCapability_BlendCurrentAlpha,
    RenderTextureOpCapability_ModulateAlphaAddColor,
    RenderTextureOpCapability_BumpEnvMap,
    RenderTextureOpCapability_BumpEnvMapLuminance
};

struct RenderTextureLimits
{
    unsigned int max_width;
    unsigned int max_height;
    unsigned int max_volume_extent;
    unsigned int max_aspect_ratio;
};

enum RenderShadowRing
{
    RenderShadowRing_Volume,
    RenderShadowRing_Decal,
    RenderShadowRing_Count
};

enum RenderTextureOp
{
    RenderTextureOp_Disable,
    RenderTextureOp_SelectArg1,
    RenderTextureOp_SelectArg2,
    RenderTextureOp_Modulate,
    RenderTextureOp_Modulate2X,
    RenderTextureOp_Add,
    RenderTextureOp_AddSigned,
    RenderTextureOp_AddSigned2X,
    RenderTextureOp_Subtract,
    RenderTextureOp_AddSmooth,
    RenderTextureOp_BlendTextureAlpha,
    RenderTextureOp_BlendCurrentAlpha,
    RenderTextureOp_ModulateAlphaAddColor,
    RenderTextureOp_BumpEnvMap,
    RenderTextureOp_BumpEnvMapLuminance,
    RenderTextureOp_DotProduct3,
    RenderTextureOp_MultiplyAdd
};

enum RenderTextureArg
{
    RenderTextureArg_Diffuse,
    RenderTextureArg_Current,
    RenderTextureArg_Texture,
    RenderTextureArg_TextureFactor,
    RenderTextureArg_Complement = 1 << 4,
    RenderTextureArg_AlphaReplicate = 1 << 5
};

enum RenderTextureAddress
{
    RenderTextureAddress_Wrap,
    RenderTextureAddress_Clamp,
    RenderTextureAddress_Border
};

enum RenderTextureFilter
{
    RenderTextureFilter_None,
    RenderTextureFilter_Point,
    RenderTextureFilter_Linear,
    RenderTextureFilter_Anisotropic
};

enum RenderMaterialColorSource
{
    RenderMaterialColorSource_Material,
    RenderMaterialColorSource_Color1,
    RenderMaterialColorSource_Color2
};

// The interface holds only the methods that callers route through. The rest of
// the DX8Wrapper API is called directly.

class Renderer
{
public:
    // Initialized in WW3D::Init and shut down in WW3D::Shutdown.
    static bool Init(void * window, bool lite);
    static void Shutdown();

    static int Get_Render_Device_Count();
    static int Get_Render_Device();
    static const char * Get_Render_Device_Name(int device_index);
    static void Get_Device_Resolution(int & width, int & height, int & bits, bool & windowed);
    static void Get_Render_Target_Resolution(int & width, int & height, int & bits, bool & windowed);
    static int Get_Device_Resolution_Width();
    static int Get_Device_Resolution_Height();
    static bool Is_Windowed();
    static int Get_Texture_Bitdepth();
    static int Get_Swap_Interval();
    static bool Has_Device();
    static bool Has_Stencil();
    static WW3DFormat Get_Back_Buffer_Format();

    static bool Supports_Texture_Format(WW3DFormat format);
    static bool Supports_DXTC();
    static bool Supports_Dot3();
    static bool Supports_Point_Sprites();
    static bool Supports_NPatches();
    static bool Supports_Bump_Envmap();
    static bool Supports_Bump_Envmap_Luminance();
    static bool Supports_ZBias();
    static int Get_Max_Textures_Per_Pass();
    static int Get_Max_Simultaneous_Textures();
    static bool Supports_Texture_Filter(RenderTextureFilterCapability capability);
    static bool Supports_Texture_Op(RenderTextureOpCapability capability);
    static bool Supports_Color_Write_Mask();
    static bool Supports_Hardware_Transform_And_Lighting();
    static bool Supports_Render_Target_Format(WW3DFormat format);
    static bool Supports_Depth_Stencil_Format(WW3DZFormat format);
    static int Get_Max_Texture_Size();
    static int Get_Max_Anisotropy();
    static RenderTextureLimits Get_Texture_Limits();

    // Shader queries return false while there is no device.
    static bool Supports_Vertex_Shader_Model(int major_version);
    static bool Supports_Pixel_Shader_Model(int major_version);
    // The ps_2_a profile adds the derivative instructions, more registers and longer shaders.
    static bool Supports_Pixel_Shader_2a();
    static void Get_Pixel_Shader_Version(int & major_version, int & minor_version);
    static unsigned Get_Max_Vertex_Shader_Constants();
    static unsigned Get_Max_Vertex_Streams();
    static unsigned Get_Max_Vertex_Stream_Stride();
    static bool Supports_Vertex_Stream_Offset();
    // Asks the adapter whether textures of a D3D9 format support a D3D9 usage.
    static bool Supports_Texture_Usage_Raw(unsigned format, unsigned usage);

    static void Set_Gamma(float gamma, float bright, float contrast, bool calibrate = true, bool uselimit = true);

    static void Begin_Scene();
    static void End_Scene(bool flip_frame = true);
    static void Flip_To_Primary();
    static void Clear(bool clear_color, bool clear_z_stencil,
                      const Vector3 & color,
                      float dest_alpha = 0.0f, float z = 1.0f, unsigned int stencil = 0);
    static void Set_Viewport(const RenderViewport & viewport);
    static void Invalidate_Cached_Render_States();

    static void Set_Render_Target_With_Z(TextureClass * texture, ZTextureClass * ztexture = nullptr);
    static void Set_Default_Render_Target();
    static bool Is_Render_To_Texture();
    static TextureClass * Create_Render_Target(int width, int height, WW3DFormat format = WW3D_FORMAT_UNKNOWN);
    static void Create_Render_Target_With_Z(int width, int height, WW3DFormat format, WW3DZFormat zformat, TextureClass ** target, ZTextureClass ** depth_buffer);
    static SurfaceClass * Get_Back_Buffer(unsigned int num = 0);

    static void Create_Vertex_Buffer(DX8VertexBufferClass * vb, unsigned int usage);
    static void Release_Vertex_Buffer(DX8VertexBufferClass * vb);
    static void Create_Index_Buffer(DX8IndexBufferClass * ib, unsigned int usage);
    static void Release_Index_Buffer(DX8IndexBufferClass * ib);
    static void * Lock_Vertex_Buffer(VertexBufferClass * vb, unsigned int flags);
    static void * Lock_Vertex_Buffer_Range(VertexBufferClass * vb, unsigned int start_vertex, unsigned int vertex_count, unsigned int flags);
    // Returns null when the lock fails.
    static void * Try_Lock_Vertex_Buffer_Range(VertexBufferClass * vb, unsigned int start_vertex, unsigned int vertex_count, unsigned int flags);
    static void Unlock_Vertex_Buffer(VertexBufferClass * vb, void * vertices);
    static void Unlock_Vertex_Buffer_Range(VertexBufferClass * vb, void * vertices, unsigned int start_vertex, unsigned int vertex_count);
    static void * Lock_Index_Buffer(IndexBufferClass * ib, unsigned int flags);
    static void * Lock_Index_Buffer_Range(IndexBufferClass * ib, unsigned int start_index, unsigned int index_count, unsigned int flags);
    static void Unlock_Index_Buffer(IndexBufferClass * ib, void * indices);
    static void Unlock_Index_Buffer_Range(IndexBufferClass * ib, void * indices, unsigned int start_index, unsigned int index_count);
    static void * Lock_Dynamic_Vertex_Buffer(const DynamicVBAccessClass * vba);
    static void Unlock_Dynamic_Vertex_Buffer(const DynamicVBAccessClass * vba, void * vertices);
    static void * Lock_Dynamic_Index_Buffer(const DynamicIBAccessClass * iba);
    static void Unlock_Dynamic_Index_Buffer(const DynamicIBAccessClass * iba, void * indices);

    static bool Create_Shadow_Ring(RenderShadowRing ring, unsigned vertex_size, unsigned vertex_count, unsigned index_count);
    static void Release_Shadow_Ring(RenderShadowRing ring);
    static bool Has_Shadow_Ring(RenderShadowRing ring);
    static bool Lock_Shadow_Ring_Vertices(RenderShadowRing ring, unsigned first, unsigned count, unsigned vertex_size, bool discard, void ** vertices);
    static void Unlock_Shadow_Ring_Vertices(RenderShadowRing ring);
    static bool Lock_Shadow_Ring_Indices(RenderShadowRing ring, unsigned first, unsigned count, bool discard, unsigned short ** indices);
    static void Unlock_Shadow_Ring_Indices(RenderShadowRing ring);
    static void Set_Shadow_Ring_Indices(RenderShadowRing ring, unsigned base_vertex);
    static void Set_Shadow_Ring_Stream(RenderShadowRing ring, unsigned vertex_size);
    // The shadow volume calls below skip the bind when the stream already holds the buffer.
    static void Set_Shadow_Ring_Stream_Cached(RenderShadowRing ring, unsigned vertex_size);
    static void Set_Shadow_Volume_Stream(DX8VertexBufferClass * vb);
    static void Reset_Shadow_Volume_Stream();

    static void Create_Procedural_Texture(TextureClass * texture, bool render_target);
    static void Create_Texture_From_Surface(TextureClass * texture, SurfaceClass * surface);
    static void Create_Depth_Texture(ZTextureClass * texture);
    static void Create_Cube_Texture(CubeTextureClass * texture, bool render_target);
    static void Create_Volume_Texture(VolumeTextureClass * texture, unsigned int depth, bool render_target);
    static SurfaceClass * Get_Texture_Surface_Level(const TextureClass * texture, unsigned int level);
    static bool Begin_Texture_Load(TextureLoadTaskClass * task, unsigned int mip_level_count);
    static void Lock_Texture_Load(TextureLoadTaskClass * task);
    static void Unlock_Texture_Load(TextureLoadTaskClass * task);
    static void Apply_Texture_Load(TextureLoadTaskClass * task, bool initialize);

    static void Set_Shader(const ShaderClass & shader);
    static void Set_Material(const VertexMaterialClass * material);
    static void Set_Material_Color_Source(RenderMaterialColorSource ambient_source, RenderMaterialColorSource diffuse_source, RenderMaterialColorSource emissive_source);
    static void Set_Texture(unsigned stage, TextureBaseClass * texture);
    // Binds a device texture past the deferred texture state but through the texture cache.
    static void Bind_Texture_Immediate(unsigned int stage, IDirect3DBaseTexture9 * texture);
    static void Apply_Render_State_Changes();
    // Overrides the depth test of the applied shader. The shader state cache does not
    // track the override, so the caller restores the previous depth test.
    static void Set_Depth_Test_Enable(bool enable);
    static void Set_Depth_Write_Enable(bool enable);
    static void Set_Depth_Compare(RenderCompare compare);
    static void Set_Z_Bias(int bias);
    static void Set_Depth_Bias(float constant, float slope_scale);
    static void Set_Stencil_Enable(bool enable);
    static void Set_Stencil_Compare(RenderCompare compare);
    static void Set_Stencil_Ref(unsigned ref);
    static void Set_Stencil_Mask(unsigned mask);
    static void Set_Stencil_Write_Mask(unsigned mask);
    static void Set_Stencil_Fail_Op(RenderStencilOp op);
    static void Set_Stencil_ZFail_Op(RenderStencilOp op);
    static void Set_Stencil_Pass_Op(RenderStencilOp op);
    static void Set_Alpha_Test_Enable(bool enable);
    static void Set_Alpha_Test_Compare(RenderCompare compare);
    static void Set_Alpha_Test_Reference(unsigned ref);

    static void Set_Fill_Mode(RenderFillMode mode);
    static void Set_Shade_Mode(RenderShade mode);
    static void Set_Cull_Mode(RenderCull mode);
    static RenderCull Get_Cull_Mode();
    static void Set_Color_Write_Mask(RenderColorWriteMask mask);
    static RenderColorWriteMask Get_Color_Write_Mask();
    static void Set_Alpha_Blend_Enable(bool enable);
    static void Set_Blend_Factors(RenderBlend src, RenderBlend dest);
    static void Set_Blend_Op(RenderBlendOp op);
    static void Set_Normalize_Normals(bool enable);
    static void Set_Lighting_Enable(bool enable);
    static void Set_Specular_Enable(bool enable);
    static void Set_Patch_Segments(float level);
    static void Set_Texture_Factor(unsigned argb);

    static void Set_Vertex_Buffer(const VertexBufferClass * vb, unsigned stream = 0);
    static void Set_Vertex_Buffer(const DynamicVBAccessClass & vba);
    static void Set_Index_Buffer(const IndexBufferClass * ib, unsigned int index_base_offset);
    static void Set_Index_Buffer(const DynamicIBAccessClass & iba, unsigned int index_base_offset);
    static void Set_Index_Buffer_Index_Offset(unsigned offset);
    static void Set_Index_Buffer_Raw(DX8IndexBufferClass * ib, unsigned base_vertex);

    static void Draw_Triangles(unsigned int buffer_type, unsigned int start_index, unsigned int polygon_count,
                               unsigned int min_vertex_index, unsigned int vertex_count);
    static void Draw_Triangles(unsigned int start_index, unsigned int polygon_count,
                               unsigned int min_vertex_index, unsigned int vertex_count);
    static void Draw_Strip(unsigned int start_index, unsigned int polygon_count,
                           unsigned int min_vertex_index, unsigned int vertex_count);

    static void Set_Transform(RenderTransform transform, const Matrix4x4 & m);
    static void Set_Transform(RenderTransform transform, const Matrix3D & m);
    static void Get_Transform(RenderTransform transform, Matrix4x4 & m);
    static void Set_Texture_Transform(unsigned stage, const Matrix4x4 & m);
    static void Set_Texture_Coord_Source(unsigned stage, RenderTexcoordSource source, unsigned uv_array_index = 0);
    // A coord_count of 0 disables the texture transform of the stage.
    static void Set_Texture_Transform_Count(unsigned stage, unsigned coord_count);
    static void Set_Projected_Texture_Transform_Count(unsigned stage, unsigned coord_count);
    static void Set_Texture_Bump_Env_Matrix(unsigned stage, float m00, float m01, float m10, float m11);
    static void Set_Texture_Color_Operation(unsigned stage, RenderTextureOp op);
    static void Set_Texture_Alpha_Operation(unsigned stage, RenderTextureOp op);
    static void Set_Texture_Color_Argument(unsigned stage, unsigned argument_index, RenderTextureArg arg);
    static void Set_Texture_Alpha_Argument(unsigned stage, unsigned argument_index, RenderTextureArg arg);
    static void Set_Texture_Address_U(unsigned stage, RenderTextureAddress u);
    static void Set_Texture_Address_V(unsigned stage, RenderTextureAddress v);
    static void Set_Texture_Address_Mode(unsigned stage, RenderTextureAddress u, RenderTextureAddress v);
    static void Set_Texture_Address_Mode(unsigned stage, RenderTextureAddress u, RenderTextureAddress v, RenderTextureAddress w);
    static void Set_Texture_Border_Color(unsigned stage, unsigned argb);
    static void Set_Texture_Sample_Filter(unsigned stage, RenderTextureFilter min_filter, RenderTextureFilter mag_filter, RenderTextureFilter mip_filter);
    static void Set_Texture_Min_Mag_Filter(unsigned stage, RenderTextureFilter min_filter, RenderTextureFilter mag_filter);
    static void Set_Texture_Mip_Filter(unsigned stage, RenderTextureFilter mip_filter);
    static void Set_Texture_Max_Anisotropy(unsigned stage, unsigned max_anisotropy);
    static void Set_World_Identity();
    static void Set_View_Identity();
    static void Set_Projection_Transform_With_Z_Bias(const Matrix4x4 & matrix, float znear, float zfar);

    static void Set_Ambient(const Vector3 & color);
    static void Set_Ambient_Render_State(const Vector3 & color);
    static void Set_Light_Environment(LightEnvironmentClass * light_env);
    static void Set_Light(unsigned index, const LightClass & light);
    static void Clear_Light(unsigned index);
    static void Set_Fog(bool enable, const Vector3 & color, float start, float end);
    static void Set_Point_Sprite_Enable(bool enable);
    static void Set_Point_Scale_Enable(bool enable);
    static void Set_Point_Size(float size, float min_size, float max_size);
    static void Set_Point_Scale(float a, float b, float c);
    static void Set_Fog_Enable(bool enable);
    static void Set_Fog_Color(unsigned argb);

    static void Set_Vertex_Shader(unsigned long vertex_shader);
    static void Set_Pixel_Shader(unsigned long pixel_shader);
    static void Set_Vertex_Shader_Constant(int reg, const void * data, int count);
    static void Set_Pixel_Shader_Constant(int reg, const void * data, int count);

    // The legacy methods take D3D8 render state, texture stage state and transform values.
    static void Set_Legacy_Render_State(unsigned state, unsigned value);
    static void Set_Legacy_Texture_Stage_State(unsigned stage, unsigned state, unsigned value);
    static void Set_Legacy_Transform(unsigned transform, const _D3DMATRIX & m);
    static void Get_Legacy_Transform(unsigned transform, _D3DMATRIX & m);

    // The raw methods skip the state cache like the device calls they replace.
    static void Set_Render_State_Raw(unsigned state, unsigned value);
    static unsigned Get_Render_State_Raw(unsigned state);
    static void Set_Texture_Stage_State_Raw(unsigned stage, unsigned state, unsigned value);
    static unsigned Get_Texture_Stage_State_Raw(unsigned stage, unsigned state);
    static void Set_Sampler_State_Raw(unsigned sampler, unsigned state, unsigned value);
    static void Bind_Texture_Raw(unsigned stage, IDirect3DBaseTexture9 * texture);
    // The getters add a reference that the caller releases.
    static IDirect3DBaseTexture9 * Get_Texture_Raw(unsigned stage);
    static IDirect3DVertexShader9 * Get_Vertex_Shader_Raw();
    static IDirect3DPixelShader9 * Get_Pixel_Shader_Raw();
    static void Set_Vertex_Shader_Raw(IDirect3DVertexShader9 * vertex_shader);
    static void Set_Pixel_Shader_Raw(IDirect3DPixelShader9 * pixel_shader);
    static void Set_Pixel_Shader_Constant_Raw(int reg, const void * data, int count);
    static bool Set_Scissor_Rect_Raw(const tagRECT & rect);
    static void Set_Transform_Raw(RenderTransform transform, const _D3DMATRIX & m);
    static void Get_Transform_Raw(RenderTransform transform, _D3DMATRIX & m);
    static unsigned Get_Sampler_State_Raw(unsigned sampler, unsigned state);
    static void Set_Stream_Source_Raw(unsigned stream, IDirect3DVertexBuffer9 * vertex_buffer, unsigned offset, unsigned stride);
    static void Set_Indices_Raw(IDirect3DIndexBuffer9 * index_buffer, unsigned base_vertex);
    static void Set_Vertex_Format_Raw(unsigned fvf);
    static void Bind_Vertex_Shader_Raw(IDirect3DVertexShader9 * vertex_shader);
    static void Set_Light_Raw(unsigned index, _D3DLIGHT9 * light);
    static void Set_Material_Raw(const _D3DMATERIAL9 * material);
    static void Get_Viewport_Raw(_D3DVIEWPORT9 & viewport);
    static void Set_Viewport_Raw(const _D3DVIEWPORT9 & viewport);
    // What the wrapper last sent to the device, without asking the device.
    static unsigned Get_Sent_Render_State(unsigned state);
    static unsigned Get_Sent_Texture_Stage_State(unsigned stage, unsigned state);

    // The methods returning long give the HRESULT of the device call. Formats, usages and pools are the D3D9 values.
    static long Get_Render_Target_Raw(IDirect3DSurface9 ** target);
    static long Get_Depth_Surface_Raw(IDirect3DSurface9 ** depth);
    static long Set_Depth_Surface_Raw(IDirect3DSurface9 * depth);
    static long Bind_Render_Surface_Raw(IDirect3DSurface9 * target);
    static long Set_Render_Surfaces_Raw(IDirect3DSurface9 * target, IDirect3DSurface9 * depth);
    static void Set_Render_Target_Raw(IDirect3DSurface9 * target, IDirect3DSurface9 * depth);
    static long Create_Texture_Raw(unsigned width, unsigned height, unsigned levels, unsigned usage, unsigned format, unsigned pool, IDirect3DTexture9 ** texture);
    static long Create_Render_Surface_Raw(unsigned width, unsigned height, unsigned format, unsigned multisample_type, unsigned multisample_quality, bool lockable, IDirect3DSurface9 ** surface);
    static long Create_Depth_Surface_Raw(unsigned width, unsigned height, unsigned format, unsigned multisample_type, unsigned multisample_quality, bool discard, IDirect3DSurface9 ** surface);
    static long Create_System_Surface_Raw(unsigned width, unsigned height, unsigned format, IDirect3DSurface9 ** surface);
    static long Create_Vertex_Buffer_Raw(unsigned size, unsigned usage, unsigned fvf, unsigned pool, IDirect3DVertexBuffer9 ** vertex_buffer);
    static long Create_Index_Buffer_Raw(unsigned size, unsigned usage, unsigned format, unsigned pool, IDirect3DIndexBuffer9 ** index_buffer);
    static long Create_Vertex_Declaration_Raw(const _D3DVERTEXELEMENT9 * elements, IDirect3DVertexDeclaration9 ** declaration);
    static long Create_Vertex_Shader_Raw(const unsigned long * code, IDirect3DVertexShader9 ** vertex_shader);
    static long Create_Pixel_Shader_Raw(const unsigned long * code, IDirect3DPixelShader9 ** pixel_shader);
    static long Copy_Surface_Raw(IDirect3DSurface9 * source, const tagRECT * source_rects, unsigned rect_count, IDirect3DSurface9 * destination, const tagPOINT * destination_points);

    // Locks go to the lockable copy, and the upload sends that copy to the texture that is drawn.
    static IDirect3DTexture9 * Create_Managed_Texture(unsigned width, unsigned height, WW3DFormat format, unsigned mip_level_count);
    static IDirect3DTexture9 * Get_Lockable_Texture(IDirect3DTexture9 * texture);
    static void Upload_Lockable_Texture(IDirect3DBaseTexture9 * texture, bool whole_texture = true);
};
