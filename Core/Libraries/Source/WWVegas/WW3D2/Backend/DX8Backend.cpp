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

// TheSuperHackers @refactor bobtista 08/10/2026 DX8 definition of the Renderer
// methods. Init and Shutdown own the DX8Wrapper lifecycle. The rendering methods
// are one-line trampolines to the existing DX8Wrapper static API.

#include "WW3D2/Renderer.h"

#include "WW3D2/dx8caps.h"
#include "WW3D2/dx8fvf.h"
#include "WW3D2/dx8indexbuffer.h"
#include "WW3D2/dx8texman.h"
#include "WW3D2/dx8vertexbuffer.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/formconv.h"
#include "WWMath/vector3.h"
#include "WW3D2/lightenvironment.h"
#include "WW3D2/renderthread.h"
#include "WW3D2/surfaceclass.h"
#include "WW3D2/texture.h"
#include "WW3D2/textureloader.h"
#include "WWLib/thread.h"
#include "WWDebug/wwdebug.h"
#include "Lib/BaseType.h"

static unsigned To_D3D_Texcoord_Index(RenderTexcoordSource source)
{
    switch (source)
    {
    case RenderTexcoordSource_MeshUV:
        return D3DTSS_TCI_PASSTHRU;
    case RenderTexcoordSource_CameraSpaceNormal:
        return D3DTSS_TCI_CAMERASPACENORMAL;
    case RenderTexcoordSource_CameraSpacePosition:
        return D3DTSS_TCI_CAMERASPACEPOSITION;
    case RenderTexcoordSource_CameraSpaceReflection:
        return D3DTSS_TCI_CAMERASPACEREFLECTIONVECTOR;
    }
    WWASSERT(0);
    return D3DTSS_TCI_PASSTHRU;
}

static unsigned To_D3D_Texture_Transform_Flags(unsigned coord_count)
{
    switch (coord_count)
    {
    case 0:
        return D3DTTFF_DISABLE;
    case 1:
        return D3DTTFF_COUNT1;
    case 2:
        return D3DTTFF_COUNT2;
    case 3:
        return D3DTTFF_COUNT3;
    case 4:
        return D3DTTFF_COUNT4;
    }
    WWASSERT(0);
    return D3DTTFF_DISABLE;
}

static D3DCMPFUNC To_D3D_Compare(RenderCompare compare)
{
    switch (compare)
    {
    case RenderCompare_Never:
        return D3DCMP_NEVER;
    case RenderCompare_Less:
        return D3DCMP_LESS;
    case RenderCompare_Equal:
        return D3DCMP_EQUAL;
    case RenderCompare_LessEqual:
        return D3DCMP_LESSEQUAL;
    case RenderCompare_Greater:
        return D3DCMP_GREATER;
    case RenderCompare_NotEqual:
        return D3DCMP_NOTEQUAL;
    case RenderCompare_GreaterEqual:
        return D3DCMP_GREATEREQUAL;
    case RenderCompare_Always:
        return D3DCMP_ALWAYS;
    }
    WWASSERT(0);
    return D3DCMP_LESSEQUAL;
}

static D3DTRANSFORMSTATETYPE To_D3D_Transform(RenderTransform transform)
{
    switch (transform)
    {
    case RenderTransform_World:
        return D3DTS_WORLD;
    case RenderTransform_View:
        return D3DTS_VIEW;
    case RenderTransform_Projection:
        return D3DTS_PROJECTION;
    }
    WWASSERT(0);
    return D3DTS_WORLD;
}

static D3DFILLMODE To_D3D_Fill_Mode(RenderFillMode mode)
{
    switch (mode)
    {
    case RenderFillMode_Point:
        return D3DFILL_POINT;
    case RenderFillMode_Wireframe:
        return D3DFILL_WIREFRAME;
    case RenderFillMode_Solid:
        return D3DFILL_SOLID;
    }
    WWASSERT(0);
    return D3DFILL_SOLID;
}

static unsigned int To_D3D_Color_Write_Mask(RenderColorWriteMask mask)
{
    WWASSERT((mask & ~(RenderColorWrite_RGB | RenderColorWrite_Alpha)) == 0);
    unsigned int d3dMask = 0;
    if (mask & RenderColorWrite_Red)
    {
        d3dMask |= D3DCOLORWRITEENABLE_RED;
    }
    if (mask & RenderColorWrite_Green)
    {
        d3dMask |= D3DCOLORWRITEENABLE_GREEN;
    }
    if (mask & RenderColorWrite_Blue)
    {
        d3dMask |= D3DCOLORWRITEENABLE_BLUE;
    }
    if (mask & RenderColorWrite_Alpha)
    {
        d3dMask |= D3DCOLORWRITEENABLE_ALPHA;
    }
    return d3dMask;
}

static D3DBLEND To_D3D_Blend(RenderBlend blend)
{
    switch (blend)
    {
    case RenderBlend_Zero:
        return D3DBLEND_ZERO;
    case RenderBlend_One:
        return D3DBLEND_ONE;
    case RenderBlend_SrcColor:
        return D3DBLEND_SRCCOLOR;
    case RenderBlend_InvSrcColor:
        return D3DBLEND_INVSRCCOLOR;
    case RenderBlend_SrcAlpha:
        return D3DBLEND_SRCALPHA;
    case RenderBlend_InvSrcAlpha:
        return D3DBLEND_INVSRCALPHA;
    case RenderBlend_DestAlpha:
        return D3DBLEND_DESTALPHA;
    case RenderBlend_InvDestAlpha:
        return D3DBLEND_INVDESTALPHA;
    case RenderBlend_DestColor:
        return D3DBLEND_DESTCOLOR;
    case RenderBlend_InvDestColor:
        return D3DBLEND_INVDESTCOLOR;
    case RenderBlend_SrcAlphaSat:
        return D3DBLEND_SRCALPHASAT;
    }
    WWASSERT(0);
    return D3DBLEND_ONE;
}

static D3DBLENDOP To_D3D_Blend_Op(RenderBlendOp op)
{
    switch (op)
    {
    case RenderBlendOp_Add:
        return D3DBLENDOP_ADD;
    case RenderBlendOp_Subtract:
        return D3DBLENDOP_SUBTRACT;
    case RenderBlendOp_RevSubtract:
        return D3DBLENDOP_REVSUBTRACT;
    case RenderBlendOp_Min:
        return D3DBLENDOP_MIN;
    case RenderBlendOp_Max:
        return D3DBLENDOP_MAX;
    }
    WWASSERT(0);
    return D3DBLENDOP_ADD;
}

static D3DSTENCILOP To_D3D_Stencil_Op(RenderStencilOp op)
{
    switch (op)
    {
    case RenderStencilOp_Keep:
        return D3DSTENCILOP_KEEP;
    case RenderStencilOp_Zero:
        return D3DSTENCILOP_ZERO;
    case RenderStencilOp_Replace:
        return D3DSTENCILOP_REPLACE;
    case RenderStencilOp_IncrementSaturate:
        return D3DSTENCILOP_INCRSAT;
    case RenderStencilOp_DecrementSaturate:
        return D3DSTENCILOP_DECRSAT;
    case RenderStencilOp_Invert:
        return D3DSTENCILOP_INVERT;
    case RenderStencilOp_Increment:
        return D3DSTENCILOP_INCR;
    case RenderStencilOp_Decrement:
        return D3DSTENCILOP_DECR;
    }
    WWASSERT(0);
    return D3DSTENCILOP_KEEP;
}

static D3DSHADEMODE To_D3D_Shade_Mode(RenderShade mode)
{
    switch (mode)
    {
    case RenderShade_Flat:
        return D3DSHADE_FLAT;
    case RenderShade_Gouraud:
        return D3DSHADE_GOURAUD;
    case RenderShade_Phong:
        return D3DSHADE_PHONG;
    }
    WWASSERT(0);
    return D3DSHADE_GOURAUD;
}

static D3DMATERIALCOLORSOURCE To_D3D_Material_Color_Source(RenderMaterialColorSource source)
{
    switch (source)
    {
    case RenderMaterialColorSource_Material:
        return D3DMCS_MATERIAL;
    case RenderMaterialColorSource_Color1:
        return D3DMCS_COLOR1;
    case RenderMaterialColorSource_Color2:
        return D3DMCS_COLOR2;
    }
    WWASSERT(0);
    return D3DMCS_MATERIAL;
}

static D3DTEXTUREOP To_D3D_Texture_Op(RenderTextureOp op)
{
    switch (op)
    {
    case RenderTextureOp_Disable:
        return D3DTOP_DISABLE;
    case RenderTextureOp_SelectArg1:
        return D3DTOP_SELECTARG1;
    case RenderTextureOp_SelectArg2:
        return D3DTOP_SELECTARG2;
    case RenderTextureOp_Modulate:
        return D3DTOP_MODULATE;
    case RenderTextureOp_Modulate2X:
        return D3DTOP_MODULATE2X;
    case RenderTextureOp_Add:
        return D3DTOP_ADD;
    case RenderTextureOp_AddSigned:
        return D3DTOP_ADDSIGNED;
    case RenderTextureOp_AddSigned2X:
        return D3DTOP_ADDSIGNED2X;
    case RenderTextureOp_Subtract:
        return D3DTOP_SUBTRACT;
    case RenderTextureOp_AddSmooth:
        return D3DTOP_ADDSMOOTH;
    case RenderTextureOp_BlendTextureAlpha:
        return D3DTOP_BLENDTEXTUREALPHA;
    case RenderTextureOp_BlendCurrentAlpha:
        return D3DTOP_BLENDCURRENTALPHA;
    case RenderTextureOp_ModulateAlphaAddColor:
        return D3DTOP_MODULATEALPHA_ADDCOLOR;
    case RenderTextureOp_BumpEnvMap:
        return D3DTOP_BUMPENVMAP;
    case RenderTextureOp_BumpEnvMapLuminance:
        return D3DTOP_BUMPENVMAPLUMINANCE;
    case RenderTextureOp_DotProduct3:
        return D3DTOP_DOTPRODUCT3;
    case RenderTextureOp_MultiplyAdd:
        return D3DTOP_MULTIPLYADD;
    }
    WWASSERT(0);
    return D3DTOP_DISABLE;
}

static unsigned int To_D3D_Texture_Arg(RenderTextureArg arg)
{
    const unsigned int modifiers = RenderTextureArg_Complement | RenderTextureArg_AlphaReplicate;
    WWASSERT((arg & ~(modifiers | RenderTextureArg_TextureFactor)) == 0);
    unsigned int d3dArg = D3DTA_DIFFUSE;
    switch (arg & ~modifiers)
    {
    case RenderTextureArg_Diffuse:
        d3dArg = D3DTA_DIFFUSE;
        break;
    case RenderTextureArg_Current:
        d3dArg = D3DTA_CURRENT;
        break;
    case RenderTextureArg_Texture:
        d3dArg = D3DTA_TEXTURE;
        break;
    case RenderTextureArg_TextureFactor:
        d3dArg = D3DTA_TFACTOR;
        break;
    default:
        WWASSERT(0);
        break;
    }
    if (arg & RenderTextureArg_Complement)
    {
        d3dArg |= D3DTA_COMPLEMENT;
    }
    if (arg & RenderTextureArg_AlphaReplicate)
    {
        d3dArg |= D3DTA_ALPHAREPLICATE;
    }
    return d3dArg;
}

static D3DTEXTUREADDRESS To_D3D_Texture_Address(RenderTextureAddress address)
{
    switch (address)
    {
    case RenderTextureAddress_Wrap:
        return D3DTADDRESS_WRAP;
    case RenderTextureAddress_Clamp:
        return D3DTADDRESS_CLAMP;
    case RenderTextureAddress_Border:
        return D3DTADDRESS_BORDER;
    }
    WWASSERT(0);
    return D3DTADDRESS_WRAP;
}

static D3DTEXTUREFILTERTYPE To_D3D_Texture_Filter(RenderTextureFilter filter)
{
    switch (filter)
    {
    case RenderTextureFilter_None:
        return D3DTEXF_NONE;
    case RenderTextureFilter_Point:
        return D3DTEXF_POINT;
    case RenderTextureFilter_Linear:
        return D3DTEXF_LINEAR;
    case RenderTextureFilter_Anisotropic:
        return D3DTEXF_ANISOTROPIC;
    }
    WWASSERT(0);
    return D3DTEXF_LINEAR;
}

static bool Initialized = false;
static bool Lite = false;

bool Renderer::Init(void * window, bool lite)
{
    WWASSERT(!Initialized);
    if (Initialized)
    {
        return true;
    }

    Init_D3D_To_WW3_Conversion();
    RENDER_LOG(("Init DX8Wrapper"));
    if (!DX8Wrapper::Init(window, lite))
    {
        return false;
    }

    Initialized = true;
    Lite = lite;
    return true;
}

void Renderer::Shutdown()
{
    if (Initialized && !Lite)
    {
        DX8Wrapper::Shutdown();
    }
    Initialized = false;
}

int Renderer::Get_Render_Device_Count()
{
    return DX8Wrapper::Get_Render_Device_Count();
}

int Renderer::Get_Render_Device()
{
    return DX8Wrapper::Get_Render_Device();
}

const char * Renderer::Get_Render_Device_Name(int device_index)
{
    return DX8Wrapper::Get_Render_Device_Name(device_index);
}

void Renderer::Get_Device_Resolution(int & width, int & height, int & bits, bool & windowed)
{
    DX8Wrapper::Get_Device_Resolution(width, height, bits, windowed);
}

void Renderer::Get_Render_Target_Resolution(int & width, int & height, int & bits, bool & windowed)
{
    DX8Wrapper::Get_Render_Target_Resolution(width, height, bits, windowed);
}

int Renderer::Get_Device_Resolution_Width()
{
    return DX8Wrapper::Get_Device_Resolution_Width();
}

int Renderer::Get_Device_Resolution_Height()
{
    return DX8Wrapper::Get_Device_Resolution_Height();
}

bool Renderer::Is_Windowed()
{
    return DX8Wrapper::Is_Windowed();
}

int Renderer::Get_Texture_Bitdepth()
{
    return DX8Wrapper::Get_Texture_Bitdepth();
}

int Renderer::Get_Swap_Interval()
{
    return DX8Wrapper::Get_Swap_Interval();
}

bool Renderer::Has_Stencil()
{
    return DX8Wrapper::Has_Stencil();
}

WW3DFormat Renderer::Get_Back_Buffer_Format()
{
    return DX8Wrapper::getBackBufferFormat();
}

bool Renderer::Supports_Texture_Format(WW3DFormat format)
{
    return DX8Wrapper::Get_Current_Caps()->Support_Texture_Format(format);
}

bool Renderer::Supports_DXTC()
{
    return DX8Wrapper::Get_Current_Caps()->Support_DXTC();
}

bool Renderer::Supports_Dot3()
{
    return DX8Wrapper::Get_Current_Caps()->Support_Dot3();
}

bool Renderer::Supports_Point_Sprites()
{
    return DX8Wrapper::Get_Current_Caps()->Support_PointSprites();
}

bool Renderer::Supports_NPatches()
{
    return DX8Wrapper::Get_Current_Caps()->Support_NPatches();
}

bool Renderer::Supports_Bump_Envmap()
{
    return DX8Wrapper::Get_Current_Caps()->Support_Bump_Envmap();
}

bool Renderer::Supports_Bump_Envmap_Luminance()
{
    return DX8Wrapper::Get_Current_Caps()->Support_Bump_Envmap_Luminance();
}

bool Renderer::Supports_ZBias()
{
    return DX8Wrapper::Get_Current_Caps()->Support_ZBias();
}

int Renderer::Get_Max_Textures_Per_Pass()
{
    return DX8Wrapper::Get_Current_Caps()->Get_Max_Textures_Per_Pass();
}

void Renderer::Set_Gamma(float gamma, float bright, float contrast, bool calibrate, bool uselimit)
{
    DX8Wrapper::Set_Gamma(gamma, bright, contrast, calibrate, uselimit);
}

void Renderer::Begin_Scene()
{
    DX8Wrapper::Begin_Scene();
}

void Renderer::End_Scene(bool flip_frame)
{
    DX8Wrapper::End_Scene(flip_frame);
}

void Renderer::Flip_To_Primary()
{
    DX8Wrapper::Flip_To_Primary();
}

void Renderer::Clear(bool clear_color, bool clear_z_stencil,
                     const Vector3 & color,
                     float dest_alpha, float z, unsigned int stencil)
{
    DX8Wrapper::Clear(clear_color, clear_z_stencil, color, dest_alpha, z, stencil);
}

void Renderer::Set_Viewport(const RenderViewport & viewport)
{
    D3DVIEWPORT8 vp;
    vp.X      = viewport.x;
    vp.Y      = viewport.y;
    vp.Width  = viewport.width;
    vp.Height = viewport.height;
    vp.MinZ   = viewport.min_z;
    vp.MaxZ   = viewport.max_z;
    DX8Wrapper::Set_Viewport(&vp);
}

void Renderer::Invalidate_Cached_Render_States()
{
    DX8Wrapper::Invalidate_Cached_Render_States();
}

void Renderer::Set_Render_Target_With_Z(TextureClass * texture, ZTextureClass * ztexture)
{
    DX8Wrapper::Set_Render_Target_With_Z(texture, ztexture);
}

void Renderer::Set_Default_Render_Target()
{
    DX8Wrapper::Set_Render_Target(static_cast<IDirect3DSurface8 *>(nullptr));
}

bool Renderer::Is_Render_To_Texture()
{
    return DX8Wrapper::Is_Render_To_Texture();
}

void Renderer::Set_Shader(const ShaderClass & shader)
{
    DX8Wrapper::Set_Shader(shader);
}

void Renderer::Set_Material(const VertexMaterialClass * material)
{
    DX8Wrapper::Set_Material(material);
}

void Renderer::Set_Material_Color_Source(RenderMaterialColorSource ambient_source,
                                           RenderMaterialColorSource diffuse_source,
                                           RenderMaterialColorSource emissive_source)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_AMBIENTMATERIALSOURCE, To_D3D_Material_Color_Source(ambient_source));
    DX8Wrapper::Set_DX8_Render_State(D3DRS_DIFFUSEMATERIALSOURCE, To_D3D_Material_Color_Source(diffuse_source));
    DX8Wrapper::Set_DX8_Render_State(D3DRS_EMISSIVEMATERIALSOURCE, To_D3D_Material_Color_Source(emissive_source));
}

void Renderer::Set_Texture(unsigned stage, TextureBaseClass * texture)
{
    DX8Wrapper::Set_Texture(stage, texture);
}

void Renderer::Bind_Texture_Immediate(unsigned int stage, IDirect3DBaseTexture9 * texture)
{
    DX8Wrapper::Set_DX8_Texture(stage, texture);
}

void Renderer::Apply_Render_State_Changes()
{
    DX8Wrapper::Apply_Render_State_Changes();
}

void Renderer::Set_Depth_Test_Enable(bool enable)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_ZENABLE, enable ? TRUE : FALSE);
}

void Renderer::Set_Depth_Write_Enable(bool enable)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_ZWRITEENABLE, enable ? TRUE : FALSE);
}

void Renderer::Set_Depth_Compare(RenderCompare compare)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_ZFUNC, To_D3D_Compare(compare));
}

void Renderer::Set_Z_Bias(int bias)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_ZBIAS, static_cast<unsigned>(bias));
}

void Renderer::Set_Depth_Bias(float constant, float slope_scale)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_DEPTHBIAS, std::bit_cast<DWORD>(constant));
    DX8Wrapper::Set_DX8_Render_State(D3DRS_SLOPESCALEDEPTHBIAS, std::bit_cast<DWORD>(slope_scale));
}

void Renderer::Set_Stencil_Enable(bool enable)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILENABLE, enable ? TRUE : FALSE);
}

void Renderer::Set_Stencil_Compare(RenderCompare compare)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILFUNC, To_D3D_Compare(compare));
}

void Renderer::Set_Stencil_Ref(unsigned ref)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILREF, ref);
}

void Renderer::Set_Stencil_Mask(unsigned mask)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILMASK, mask);
}

void Renderer::Set_Stencil_Write_Mask(unsigned mask)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILWRITEMASK, mask);
}

void Renderer::Set_Stencil_Fail_Op(RenderStencilOp op)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILFAIL, To_D3D_Stencil_Op(op));
}

void Renderer::Set_Stencil_ZFail_Op(RenderStencilOp op)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILZFAIL, To_D3D_Stencil_Op(op));
}

void Renderer::Set_Stencil_Pass_Op(RenderStencilOp op)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILPASS, To_D3D_Stencil_Op(op));
}

void Renderer::Set_Alpha_Test_Enable(bool enable)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_ALPHATESTENABLE, enable ? TRUE : FALSE);
}

void Renderer::Set_Alpha_Test_Compare(RenderCompare compare)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_ALPHAFUNC, To_D3D_Compare(compare));
}

void Renderer::Set_Alpha_Test_Reference(unsigned ref)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_ALPHAREF, ref);
}

void Renderer::Set_Fill_Mode(RenderFillMode mode)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_FILLMODE, To_D3D_Fill_Mode(mode));
}

void Renderer::Set_Shade_Mode(RenderShade mode)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_SHADEMODE, To_D3D_Shade_Mode(mode));
}

void Renderer::Set_Cull_Mode(RenderCull mode)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_CULLMODE, static_cast<unsigned>(mode));
}

RenderCull Renderer::Get_Cull_Mode()
{
    return static_cast<RenderCull>(DX8Wrapper::Get_Device_Render_State(D3DRS_CULLMODE));
}

void Renderer::Set_Color_Write_Mask(RenderColorWriteMask mask)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_COLORWRITEENABLE, To_D3D_Color_Write_Mask(mask));
}

RenderColorWriteMask Renderer::Get_Color_Write_Mask()
{
    // The mask bits match D3D9's.
    return Get_Render_State_Raw(D3DRS_COLORWRITEENABLE);
}

void Renderer::Set_Alpha_Blend_Enable(bool enable)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_ALPHABLENDENABLE, enable ? TRUE : FALSE);
}

void Renderer::Set_Blend_Factors(RenderBlend src, RenderBlend dest)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_SRCBLEND, To_D3D_Blend(src));
    DX8Wrapper::Set_DX8_Render_State(D3DRS_DESTBLEND, To_D3D_Blend(dest));
}

void Renderer::Set_Blend_Op(RenderBlendOp op)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_BLENDOP, To_D3D_Blend_Op(op));
}

void Renderer::Set_Normalize_Normals(bool enable)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_NORMALIZENORMALS, enable ? TRUE : FALSE);
}

void Renderer::Set_Lighting_Enable(bool enable)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_LIGHTING, enable ? TRUE : FALSE);
}

void Renderer::Set_Specular_Enable(bool enable)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_SPECULARENABLE, enable ? TRUE : FALSE);
}

void Renderer::Set_Patch_Segments(float level)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_PATCHSEGMENTS, std::bit_cast<DWORD>(level));
}

void Renderer::Set_Texture_Factor(unsigned argb)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_TEXTUREFACTOR, argb);
}

void Renderer::Set_Vertex_Buffer(const VertexBufferClass * vb, unsigned stream)
{
    DX8Wrapper::Set_Vertex_Buffer(vb, stream);
}

void Renderer::Set_Vertex_Buffer(const DynamicVBAccessClass & vba)
{
    DX8Wrapper::Set_Vertex_Buffer(vba);
}

void Renderer::Set_Index_Buffer(const IndexBufferClass * ib, unsigned int index_base_offset)
{
    DX8Wrapper::Set_Index_Buffer(ib, check_cast<unsigned short>(index_base_offset));
}

void Renderer::Set_Index_Buffer(const DynamicIBAccessClass & iba, unsigned int index_base_offset)
{
    DX8Wrapper::Set_Index_Buffer(iba, check_cast<unsigned short>(index_base_offset));
}

void Renderer::Set_Index_Buffer_Index_Offset(unsigned offset)
{
    DX8Wrapper::Set_Index_Buffer_Index_Offset(offset);
}

void Renderer::Draw_Triangles(unsigned int buffer_type, unsigned int start_index, unsigned int polygon_count,
                              unsigned int min_vertex_index, unsigned int vertex_count)
{
    DX8Wrapper::Draw_Triangles(buffer_type, check_cast<unsigned short>(start_index), check_cast<unsigned short>(polygon_count),
                               check_cast<unsigned short>(min_vertex_index), check_cast<unsigned short>(vertex_count));
}

void Renderer::Draw_Triangles(unsigned int start_index, unsigned int polygon_count,
                              unsigned int min_vertex_index, unsigned int vertex_count)
{
    DX8Wrapper::Draw_Triangles(check_cast<unsigned short>(start_index), check_cast<unsigned short>(polygon_count),
                               check_cast<unsigned short>(min_vertex_index), check_cast<unsigned short>(vertex_count));
}

void Renderer::Draw_Strip(unsigned int start_index, unsigned int polygon_count,
                          unsigned int min_vertex_index, unsigned int vertex_count)
{
    DX8Wrapper::Draw_Strip(check_cast<unsigned short>(start_index), check_cast<unsigned short>(polygon_count),
                           check_cast<unsigned short>(min_vertex_index), check_cast<unsigned short>(vertex_count));
}

void Renderer::Set_Transform(RenderTransform transform, const Matrix4x4 & m)
{
    DX8Wrapper::Set_Transform(To_D3D_Transform(transform), m);
}

void Renderer::Set_Transform(RenderTransform transform, const Matrix3D & m)
{
    DX8Wrapper::Set_Transform(To_D3D_Transform(transform), m);
}

void Renderer::Set_Texture_Transform(unsigned stage, const Matrix4x4 & m)
{
    WWASSERT(stage < MAX_TEXTURE_STAGES);
    DX8Wrapper::Set_Transform(static_cast<D3DTRANSFORMSTATETYPE>(D3DTS_TEXTURE0 + stage), m);
}

void Renderer::Set_Texture_Coord_Source(unsigned stage, RenderTexcoordSource source, unsigned uv_array_index)
{
    WWASSERT(stage < MAX_TEXTURE_STAGES);
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_TEXCOORDINDEX, To_D3D_Texcoord_Index(source) | uv_array_index);
}

void Renderer::Set_Texture_Transform_Count(unsigned stage, unsigned coord_count)
{
    WWASSERT(stage < MAX_TEXTURE_STAGES);
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_TEXTURETRANSFORMFLAGS, To_D3D_Texture_Transform_Flags(coord_count));
}

void Renderer::Set_Projected_Texture_Transform_Count(unsigned stage, unsigned coord_count)
{
    const unsigned flags = coord_count == 0 ? D3DTTFF_DISABLE : coord_count;
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_TEXTURETRANSFORMFLAGS, flags | D3DTTFF_PROJECTED);
}

void Renderer::Set_Texture_Bump_Env_Matrix(unsigned stage,
                                             float m00,
                                             float m01,
                                             float m10,
                                             float m11)
{
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_BUMPENVMAT00, std::bit_cast<DWORD>(m00));
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_BUMPENVMAT01, std::bit_cast<DWORD>(m01));
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_BUMPENVMAT10, std::bit_cast<DWORD>(m10));
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_BUMPENVMAT11, std::bit_cast<DWORD>(m11));
}

void Renderer::Set_Texture_Color_Operation(unsigned stage, RenderTextureOp op)
{
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_COLOROP, To_D3D_Texture_Op(op));
}

void Renderer::Set_Texture_Alpha_Operation(unsigned stage, RenderTextureOp op)
{
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_ALPHAOP, To_D3D_Texture_Op(op));
}

void Renderer::Set_Texture_Color_Argument(unsigned stage,
                                            unsigned argument_index,
                                            RenderTextureArg arg)
{
    static const D3DTEXTURESTAGESTATETYPE states[] = {
        D3DTSS_COLORARG0,
        D3DTSS_COLORARG1,
        D3DTSS_COLORARG2,
    };
    if (argument_index >= sizeof(states) / sizeof(states[0]))
    {
        return;
    }

    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, states[argument_index], To_D3D_Texture_Arg(arg));
}

void Renderer::Set_Texture_Alpha_Argument(unsigned stage,
                                            unsigned argument_index,
                                            RenderTextureArg arg)
{
    static const D3DTEXTURESTAGESTATETYPE states[] = {
        D3DTSS_ALPHAARG0,
        D3DTSS_ALPHAARG1,
        D3DTSS_ALPHAARG2,
    };
    if (argument_index >= sizeof(states) / sizeof(states[0]))
    {
        return;
    }

    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, states[argument_index], To_D3D_Texture_Arg(arg));
}

void Renderer::Set_Texture_Address_U(unsigned stage, RenderTextureAddress u)
{
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_ADDRESSU, To_D3D_Texture_Address(u));
}

void Renderer::Set_Texture_Address_V(unsigned stage, RenderTextureAddress v)
{
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_ADDRESSV, To_D3D_Texture_Address(v));
}

void Renderer::Set_Texture_Address_Mode(unsigned stage, RenderTextureAddress u, RenderTextureAddress v)
{
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_ADDRESSU, To_D3D_Texture_Address(u));
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_ADDRESSV, To_D3D_Texture_Address(v));
}

void Renderer::Set_Texture_Address_Mode(unsigned stage, RenderTextureAddress u, RenderTextureAddress v, RenderTextureAddress w)
{
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_ADDRESSU, To_D3D_Texture_Address(u));
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_ADDRESSV, To_D3D_Texture_Address(v));
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_ADDRESSW, To_D3D_Texture_Address(w));
}

void Renderer::Set_Texture_Border_Color(unsigned stage, unsigned argb)
{
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_BORDERCOLOR, argb);
}

void Renderer::Set_Texture_Sample_Filter(unsigned stage,
                                           RenderTextureFilter min_filter,
                                           RenderTextureFilter mag_filter,
                                           RenderTextureFilter mip_filter)
{
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_MINFILTER, To_D3D_Texture_Filter(min_filter));
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_MAGFILTER, To_D3D_Texture_Filter(mag_filter));
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_MIPFILTER, To_D3D_Texture_Filter(mip_filter));
}

void Renderer::Set_Texture_Min_Mag_Filter(unsigned stage,
                                            RenderTextureFilter min_filter,
                                            RenderTextureFilter mag_filter)
{
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_MINFILTER, To_D3D_Texture_Filter(min_filter));
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_MAGFILTER, To_D3D_Texture_Filter(mag_filter));
}

void Renderer::Set_Texture_Mip_Filter(unsigned stage, RenderTextureFilter mip_filter)
{
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_MIPFILTER, To_D3D_Texture_Filter(mip_filter));
}

void Renderer::Set_Texture_Max_Anisotropy(unsigned stage, unsigned max_anisotropy)
{
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_MAXANISOTROPY, max_anisotropy);
}

void Renderer::Get_Transform(RenderTransform transform, Matrix4x4 & m)
{
    DX8Wrapper::Get_Transform(To_D3D_Transform(transform), m);
}

void Renderer::Set_World_Identity()
{
    DX8Wrapper::Set_World_Identity();
}

void Renderer::Set_View_Identity()
{
    DX8Wrapper::Set_View_Identity();
}

void Renderer::Set_Projection_Transform_With_Z_Bias(const Matrix4x4 & matrix, float znear, float zfar)
{
    DX8Wrapper::Set_Projection_Transform_With_Z_Bias(matrix, znear, zfar);
}

void Renderer::Set_Ambient(const Vector3 & color)
{
    DX8Wrapper::Set_Ambient(color);
}

void Renderer::Set_Ambient_Render_State(const Vector3 & color)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_AMBIENT, DX8Wrapper::Convert_Color(color, 0.0f));
}

void Renderer::Set_Light_Environment(LightEnvironmentClass * light_env)
{
    DX8Wrapper::Set_Light_Environment(light_env);
}

void Renderer::Set_Light(unsigned index, const LightClass & light)
{
    DX8Wrapper::Set_Light(index, light);
}

void Renderer::Clear_Light(unsigned index)
{
    DX8Wrapper::Set_Light(index, nullptr);
}

void Renderer::Set_Fog(bool enable, const Vector3 & color, float start, float end)
{
    DX8Wrapper::Set_Fog(enable, color, start, end);
}

void Renderer::Set_Point_Sprite_Enable(bool enable)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_POINTSPRITEENABLE, enable ? TRUE : FALSE);
}

void Renderer::Set_Point_Scale_Enable(bool enable)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_POINTSCALEENABLE, enable ? TRUE : FALSE);
}

void Renderer::Set_Point_Size(float size, float min_size, float max_size)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_POINTSIZE, std::bit_cast<DWORD>(size));
    DX8Wrapper::Set_DX8_Render_State(D3DRS_POINTSIZE_MIN, std::bit_cast<DWORD>(min_size));
    DX8Wrapper::Set_DX8_Render_State(D3DRS_POINTSIZE_MAX, std::bit_cast<DWORD>(max_size));
}

void Renderer::Set_Point_Scale(float a, float b, float c)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_POINTSCALE_A, std::bit_cast<DWORD>(a));
    DX8Wrapper::Set_DX8_Render_State(D3DRS_POINTSCALE_B, std::bit_cast<DWORD>(b));
    DX8Wrapper::Set_DX8_Render_State(D3DRS_POINTSCALE_C, std::bit_cast<DWORD>(c));
}

void Renderer::Set_Fog_Enable(bool enable)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_FOGENABLE, enable ? TRUE : FALSE);
}

void Renderer::Set_Fog_Color(unsigned argb)
{
    DX8Wrapper::Set_DX8_Render_State(D3DRS_FOGCOLOR, argb);
}

void Renderer::Set_Vertex_Shader(unsigned long vertex_shader)
{
    DX8Wrapper::Set_Vertex_Shader(vertex_shader);
}

void Renderer::Set_Pixel_Shader(unsigned long pixel_shader)
{
    DX8Wrapper::Set_Pixel_Shader(pixel_shader);
}

void Renderer::Set_Vertex_Shader_Constant(int reg, const void * data, int count)
{
    DX8Wrapper::Set_Vertex_Shader_Constant(reg, data, count);
}

void Renderer::Set_Pixel_Shader_Constant(int reg, const void * data, int count)
{
    DX8Wrapper::Set_Pixel_Shader_Constant(reg, data, count);
}

void Renderer::Set_Legacy_Render_State(unsigned state, unsigned value)
{
    DX8Wrapper::Set_DX8_Render_State(static_cast<D3DRENDERSTATETYPE>(state), value);
}

void Renderer::Set_Legacy_Texture_Stage_State(unsigned stage, unsigned state, unsigned value)
{
    DX8Wrapper::Set_DX8_Texture_Stage_State(stage, static_cast<D3DTEXTURESTAGESTATETYPE>(state), value);
}

void Renderer::Set_Legacy_Transform(unsigned transform, const _D3DMATRIX & m)
{
    DX8Wrapper::_Set_DX8_Transform(static_cast<D3DTRANSFORMSTATETYPE>(transform), m);
}

void Renderer::Get_Legacy_Transform(unsigned transform, _D3DMATRIX & m)
{
    DX8Wrapper::_Get_DX8_Transform(static_cast<D3DTRANSFORMSTATETYPE>(transform), m);
}

void Renderer::Set_Render_State_Raw(unsigned state, unsigned value)
{
    DX8Wrapper::_Get_D3D_Device8()->SetRenderState(static_cast<D3DRENDERSTATETYPE>(state), value);
}

unsigned Renderer::Get_Render_State_Raw(unsigned state)
{
    DWORD value = 0;
    DX8Wrapper::_Get_D3D_Device8()->GetRenderState(static_cast<D3DRENDERSTATETYPE>(state), &value);
    return value;
}

void Renderer::Set_Texture_Stage_State_Raw(unsigned stage, unsigned state, unsigned value)
{
    DX8Wrapper::_Get_D3D_Device8()->SetTextureStageState(stage, static_cast<D3DTEXTURESTAGESTATETYPE>(state), value);
}

unsigned Renderer::Get_Texture_Stage_State_Raw(unsigned stage, unsigned state)
{
    DWORD value = 0;
    DX8Wrapper::_Get_D3D_Device8()->GetTextureStageState(stage, static_cast<D3DTEXTURESTAGESTATETYPE>(state), &value);
    return value;
}

void Renderer::Set_Sampler_State_Raw(unsigned sampler, unsigned state, unsigned value)
{
    DX8Wrapper::_Get_D3D_Device8()->SetSamplerState(sampler, static_cast<D3DSAMPLERSTATETYPE>(state), value);
}

void Renderer::Bind_Texture_Raw(unsigned stage, IDirect3DBaseTexture9 * texture)
{
    DX8Wrapper::_Get_D3D_Device8()->SetTexture(stage, texture);
}

IDirect3DBaseTexture9 * Renderer::Get_Texture_Raw(unsigned stage)
{
    IDirect3DBaseTexture9 * texture = nullptr;
    DX8Wrapper::_Get_D3D_Device8()->GetTexture(stage, &texture);
    return texture;
}

IDirect3DVertexShader9 * Renderer::Get_Vertex_Shader_Raw()
{
    IDirect3DVertexShader9 * vertex_shader = nullptr;
    DX8Wrapper::_Get_D3D_Device8()->GetVertexShader(&vertex_shader);
    return vertex_shader;
}

IDirect3DPixelShader9 * Renderer::Get_Pixel_Shader_Raw()
{
    IDirect3DPixelShader9 * pixel_shader = nullptr;
    DX8Wrapper::_Get_D3D_Device8()->GetPixelShader(&pixel_shader);
    return pixel_shader;
}

void Renderer::Set_Vertex_Shader_Raw(IDirect3DVertexShader9 * vertex_shader)
{
    DX8Wrapper::_Get_D3D_Device8()->SetVertexShader(vertex_shader);
}

void Renderer::Set_Pixel_Shader_Raw(IDirect3DPixelShader9 * pixel_shader)
{
    DX8Wrapper::_Get_D3D_Device8()->SetPixelShader(pixel_shader);
}

void Renderer::Set_Pixel_Shader_Constant_Raw(int reg, const void * data, int count)
{
    DX8Wrapper::_Get_D3D_Device8()->SetPixelShaderConstantF(reg, static_cast<const float *>(data), count);
}

bool Renderer::Set_Scissor_Rect_Raw(const tagRECT & rect)
{
    return SUCCEEDED(DX8Wrapper::_Get_D3D_Device8()->SetScissorRect(&rect));
}

void Renderer::Set_Transform_Raw(RenderTransform transform, const _D3DMATRIX & m)
{
    DX8Wrapper::_Get_D3D_Device8()->SetTransform(To_D3D_Transform(transform), &m);
}

void Renderer::Get_Transform_Raw(RenderTransform transform, _D3DMATRIX & m)
{
    DX8Wrapper::_Get_D3D_Device8()->GetTransform(To_D3D_Transform(transform), &m);
}

bool Renderer::Has_Device()
{
    return DX8Wrapper::_Get_D3D_Device8() != nullptr;
}

int Renderer::Get_Max_Simultaneous_Textures()
{
    return DX8Wrapper::Get_Current_Caps()->Get_Max_Simultaneous_Textures();
}

bool Renderer::Supports_Texture_Filter(RenderTextureFilterCapability capability)
{
    const auto * caps = DX8Wrapper::Get_Current_Caps();
    if (caps == nullptr)
    {
        return false;
    }

    const DWORD filter_caps = caps->Get_DX8_Caps().TextureFilterCaps;
    switch (capability)
    {
        case RenderTextureFilterCapability_MinLinear:
            return (filter_caps & D3DPTFILTERCAPS_MINFLINEAR) != 0;
        case RenderTextureFilterCapability_MagLinear:
            return (filter_caps & D3DPTFILTERCAPS_MAGFLINEAR) != 0;
        case RenderTextureFilterCapability_MipLinear:
            return (filter_caps & D3DPTFILTERCAPS_MIPFLINEAR) != 0;
        case RenderTextureFilterCapability_MinAnisotropic:
            return (filter_caps & D3DPTFILTERCAPS_MINFANISOTROPIC) != 0;
        case RenderTextureFilterCapability_MagAnisotropic:
            return (filter_caps & D3DPTFILTERCAPS_MAGFANISOTROPIC) != 0;
        default:
            return false;
    }
}

bool Renderer::Supports_Texture_Op(RenderTextureOpCapability capability)
{
    const auto * caps = DX8Wrapper::Get_Current_Caps();
    if (caps == nullptr)
    {
        return false;
    }

    const DWORD texture_op_caps = caps->Get_DX8_Caps().TextureOpCaps;
    switch (capability)
    {
        case RenderTextureOpCapability_Disable:
            return (texture_op_caps & D3DTEXOPCAPS_DISABLE) != 0;
        case RenderTextureOpCapability_SelectArg1:
            return (texture_op_caps & D3DTEXOPCAPS_SELECTARG1) != 0;
        case RenderTextureOpCapability_SelectArg2:
            return (texture_op_caps & D3DTEXOPCAPS_SELECTARG2) != 0;
        case RenderTextureOpCapability_Modulate:
            return (texture_op_caps & D3DTEXOPCAPS_MODULATE) != 0;
        case RenderTextureOpCapability_Modulate2X:
            return (texture_op_caps & D3DTEXOPCAPS_MODULATE2X) != 0;
        case RenderTextureOpCapability_Add:
            return (texture_op_caps & D3DTEXOPCAPS_ADD) != 0;
        case RenderTextureOpCapability_AddSigned:
            return (texture_op_caps & D3DTEXOPCAPS_ADDSIGNED) != 0;
        case RenderTextureOpCapability_AddSigned2X:
            return (texture_op_caps & D3DTEXOPCAPS_ADDSIGNED2X) != 0;
        case RenderTextureOpCapability_Subtract:
            return (texture_op_caps & D3DTEXOPCAPS_SUBTRACT) != 0;
        case RenderTextureOpCapability_AddSmooth:
            return (texture_op_caps & D3DTEXOPCAPS_ADDSMOOTH) != 0;
        case RenderTextureOpCapability_BlendTextureAlpha:
            return (texture_op_caps & D3DTEXOPCAPS_BLENDTEXTUREALPHA) != 0;
        case RenderTextureOpCapability_BlendCurrentAlpha:
            return (texture_op_caps & D3DTEXOPCAPS_BLENDCURRENTALPHA) != 0;
        case RenderTextureOpCapability_ModulateAlphaAddColor:
            return caps->Support_ModAlphaAddClr();
        case RenderTextureOpCapability_BumpEnvMap:
            return (texture_op_caps & D3DTEXOPCAPS_BUMPENVMAP) != 0;
        case RenderTextureOpCapability_BumpEnvMapLuminance:
            return (texture_op_caps & D3DTEXOPCAPS_BUMPENVMAPLUMINANCE) != 0;
        default:
            return false;
    }
}

bool Renderer::Supports_Color_Write_Mask()
{
    if (!DX8Wrapper::Get_Current_Caps()) {
        return false;
    }
    return (DX8Wrapper::Get_Current_Caps()->Get_DX8_Caps().PrimitiveMiscCaps & D3DPMISCCAPS_COLORWRITEENABLE) != 0;
}

bool Renderer::Supports_Hardware_Transform_And_Lighting()
{
    return DX8Wrapper::Get_Current_Caps()->Support_TnL();
}

bool Renderer::Supports_Render_Target_Format(WW3DFormat format)
{
    return DX8Wrapper::Get_Current_Caps()->Support_Render_To_Texture_Format(format);
}

bool Renderer::Supports_Depth_Stencil_Format(WW3DZFormat format)
{
    return DX8Wrapper::Get_Current_Caps()->Support_Depth_Stencil_Format(format);
}

int Renderer::Get_Max_Texture_Size()
{
    const D3DCAPS8 & caps = DX8Wrapper::Get_Current_Caps()->Get_DX8_Caps();
    return (int)std::min(caps.MaxTextureWidth, caps.MaxTextureHeight);
}

int Renderer::Get_Max_Anisotropy()
{
    return (int)DX8Wrapper::Get_Current_Caps()->Get_DX8_Caps().MaxAnisotropy;
}

RenderTextureLimits Renderer::Get_Texture_Limits()
{
    const D3DCAPS8 & caps = DX8Wrapper::Get_Current_Caps()->Get_DX8_Caps();
    RenderTextureLimits limits;
    limits.max_width = caps.MaxTextureWidth;
    limits.max_height = caps.MaxTextureHeight;
    limits.max_volume_extent = caps.MaxVolumeExtent;
    limits.max_aspect_ratio = caps.MaxTextureAspectRatio;
    return limits;
}

bool Renderer::Supports_Vertex_Shader_Model(int major_version)
{
    const DX8Caps * caps = DX8Wrapper::Get_Current_Caps();
    return caps != nullptr && caps->Get_Vertex_Shader_Major_Version() >= major_version;
}

bool Renderer::Supports_Pixel_Shader_Model(int major_version)
{
    const DX8Caps * caps = DX8Wrapper::Get_Current_Caps();
    return caps != nullptr && caps->Get_Pixel_Shader_Major_Version() >= major_version;
}

bool Renderer::Supports_Pixel_Shader_2a()
{
    if (!Supports_Pixel_Shader_Model(2))
    {
        return false;
    }
    const D3DPSHADERCAPS2_0 & caps = DX8Wrapper::Get_Current_Caps()->Get_DX8_Caps().PS20Caps;
    return (caps.Caps & D3DPS20CAPS_GRADIENTINSTRUCTIONS) != 0 && caps.NumTemps >= 22 && caps.NumInstructionSlots >= 512;
}

void Renderer::Get_Pixel_Shader_Version(int & major_version, int & minor_version)
{
    major_version = DX8Wrapper::Get_Current_Caps()->Get_Pixel_Shader_Major_Version();
    minor_version = DX8Wrapper::Get_Current_Caps()->Get_Pixel_Shader_Minor_Version();
}

unsigned Renderer::Get_Max_Vertex_Shader_Constants()
{
    return DX8Wrapper::Get_Current_Caps()->Get_DX8_Caps().MaxVertexShaderConst;
}

unsigned Renderer::Get_Max_Vertex_Streams()
{
    return DX8Wrapper::Get_Current_Caps()->Get_DX8_Caps().MaxStreams;
}

unsigned Renderer::Get_Max_Vertex_Stream_Stride()
{
    return DX8Wrapper::Get_Current_Caps()->Get_DX8_Caps().MaxStreamStride;
}

bool Renderer::Supports_Vertex_Stream_Offset()
{
    return (DX8Wrapper::Get_Current_Caps()->Get_DX8_Caps().DevCaps2 & D3DDEVCAPS2_STREAMOFFSET) != 0;
}

// D3D9Ex puts static buffers in the default pool, where a lock need not keep the bytes it is not given.
static bool Needs_Buffer_Shadow(bool dynamic)
{
    return DX8Wrapper::Is_Ex() && !dynamic;
}

static void Free_Unused_Resources()
{
    // Free all textures that haven't been used in the last 5 seconds
    TextureClass::Invalidate_Old_Unused_Textures(5000);

    // Invalidate the mesh cache
    WW3D::_Invalidate_Mesh_Cache();
}

void Renderer::Create_Vertex_Buffer(DX8VertexBufferClass * vb, unsigned int usage)
{
    const bool dynamic = (usage&DX8VertexBufferClass::USAGE_DYNAMIC) != 0;
    const unsigned size = vb->FVF_Info().Get_FVF_Size()*vb->Get_Vertex_Count();
    if (Needs_Buffer_Shadow(dynamic))
    {
        unsigned char * shadow = W3DNEWARRAY unsigned char[size];
        memset(shadow, 0, size);
        vb->Set_Shadow(shadow);
    }

    unsigned usage_flags=
        D3DUSAGE_WRITEONLY|
        ((usage&DX8VertexBufferClass::USAGE_DYNAMIC) ? D3DUSAGE_DYNAMIC : 0)|
        ((usage&DX8VertexBufferClass::USAGE_NPATCHES) ? D3DUSAGE_NPATCHES : 0)|
        ((usage&DX8VertexBufferClass::USAGE_SOFTWAREPROCESSING) ? D3DUSAGE_SOFTWAREPROCESSING : 0);
    if (!Supports_Hardware_Transform_And_Lighting())
    {
        usage_flags|=D3DUSAGE_SOFTWAREPROCESSING;
    }

    const D3DPOOL pool = dynamic ? D3DPOOL_DEFAULT : D3DPOOL_MANAGED;
    IDirect3DDevice8 * device = DX8Wrapper::_Get_D3D_Device8();
    IDirect3DVertexBuffer8 * vertex_buffer = nullptr;
    HRESULT ret=DX8_CREATE_VERTEX_BUFFER(device, size, usage_flags, vb->FVF_Info().Get_FVF(), pool, &vertex_buffer);
    if (FAILED(ret))
    {
        RENDER_LOG(("Vertex buffer creation failed, trying to release assets..."));
        Free_Unused_Resources();
        device->EvictManagedResources();

        ret=DX8_CREATE_VERTEX_BUFFER(device, size, usage_flags, vb->FVF_Info().Get_FVF(), pool, &vertex_buffer);
        if (SUCCEEDED(ret))
        {
            RENDER_LOG(("...Vertex buffer creation successful"));
        }

        // If it still fails it is fatal
        DX8_ErrorCode(ret);
    }
    vb->Set_DX8_Vertex_Buffer(vertex_buffer);
}

void Renderer::Release_Vertex_Buffer(DX8VertexBufferClass * vb)
{
    vb->Get_DX8_Vertex_Buffer()->Release();
    delete[] vb->Peek_Shadow();
    vb->Set_Shadow(nullptr);
}

void Renderer::Create_Index_Buffer(DX8IndexBufferClass * ib, unsigned int usage)
{
    const bool dynamic = (usage&DX8IndexBufferClass::USAGE_DYNAMIC) != 0;
    const unsigned size = sizeof(WORD)*ib->Get_Index_Count();
    if (Needs_Buffer_Shadow(dynamic))
    {
        unsigned short * shadow = W3DNEWARRAY unsigned short[ib->Get_Index_Count()];
        memset(shadow, 0, size);
        ib->Set_Shadow(shadow);
    }

    unsigned usage_flags=
        D3DUSAGE_WRITEONLY|
        ((usage&DX8IndexBufferClass::USAGE_DYNAMIC) ? D3DUSAGE_DYNAMIC : 0)|
        ((usage&DX8IndexBufferClass::USAGE_NPATCHES) ? D3DUSAGE_NPATCHES : 0)|
        ((usage&DX8IndexBufferClass::USAGE_SOFTWAREPROCESSING) ? D3DUSAGE_SOFTWAREPROCESSING : 0);
    if (!Supports_Hardware_Transform_And_Lighting())
    {
        usage_flags|=D3DUSAGE_SOFTWAREPROCESSING;
    }

    const D3DPOOL pool = dynamic ? D3DPOOL_DEFAULT : D3DPOOL_MANAGED;
    IDirect3DDevice8 * device = DX8Wrapper::_Get_D3D_Device8();
    IDirect3DIndexBuffer8 * index_buffer = nullptr;
    HRESULT ret=DX8_CREATE_INDEX_BUFFER(device, size, usage_flags, D3DFMT_INDEX16, pool, &index_buffer);
    if (FAILED(ret))
    {
        RENDER_LOG(("Index buffer creation failed, trying to release assets..."));
        Free_Unused_Resources();

        ret=DX8_CREATE_INDEX_BUFFER(device, size, usage_flags, D3DFMT_INDEX16, pool, &index_buffer);
        if (SUCCEEDED(ret))
        {
            RENDER_LOG(("...Index buffer creation successful"));
        }

        // If it still fails it is fatal
        DX8_ErrorCode(ret);
    }
    ib->Set_DX8_Index_Buffer(index_buffer);
}

void Renderer::Release_Index_Buffer(DX8IndexBufferClass * ib)
{
    ib->Get_DX8_Index_Buffer()->Release();
    delete[] ib->Peek_Shadow();
    ib->Set_Shadow(nullptr);
}

static void Upload_Vertex_Shadow(DX8VertexBufferClass * vb, unsigned first_byte, unsigned byte_count)
{
    // A zero size would lock the whole buffer.
    if (byte_count == 0)
    {
        return;
    }
    DX8_Assert();
    IDirect3DVertexBuffer8 * vertex_buffer = vb->Get_DX8_Vertex_Buffer();
    const unsigned char * source = vb->Peek_Shadow() + first_byte;
    if (RenderThreadClass::Upload_Buffer(vertex_buffer, first_byte, source, byte_count))
    {
        return;
    }
    void * data = nullptr;
    DX8_ErrorCode(vertex_buffer->Lock(first_byte, byte_count, (DX8LockPointer)&data, 0));
    memcpy(data, source, byte_count);
    DX8_ErrorCode(vertex_buffer->Unlock());
}

static void Upload_Index_Shadow(DX8IndexBufferClass * ib, unsigned first_index, unsigned index_count)
{
    // A zero size would lock the whole buffer.
    if (index_count == 0)
    {
        return;
    }
    DX8_Assert();
    IDirect3DIndexBuffer8 * index_buffer = ib->Get_DX8_Index_Buffer();
    const unsigned byte_count = index_count*sizeof(unsigned short);
    void * data = nullptr;
    DX8_ErrorCode(index_buffer->Lock(first_index*sizeof(unsigned short), byte_count, (DX8LockPointer)&data, 0));
    memcpy(data, ib->Peek_Shadow() + first_index, byte_count);
    DX8_ErrorCode(index_buffer->Unlock());
}

void * Renderer::Lock_Vertex_Buffer(VertexBufferClass * vb, unsigned int flags)
{
    DX8VertexBufferClass * dx8_vb = static_cast<DX8VertexBufferClass *>(vb);
    if (dx8_vb->Peek_Shadow() != nullptr)
    {
        return dx8_vb->Peek_Shadow();
    }
    void * vertices = nullptr;
    DX8_Assert();
    DX8_ErrorCode(dx8_vb->Get_DX8_Vertex_Buffer()->Lock(0, 0, (DX8LockPointer)&vertices, flags));
    return vertices;
}

void * Renderer::Lock_Vertex_Buffer_Range(VertexBufferClass * vb, unsigned int start_vertex, unsigned int vertex_count, unsigned int flags)
{
    DX8VertexBufferClass * dx8_vb = static_cast<DX8VertexBufferClass *>(vb);
    const unsigned vertex_size = vb->FVF_Info().Get_FVF_Size();
    if (dx8_vb->Peek_Shadow() != nullptr)
    {
        return dx8_vb->Peek_Shadow() + start_vertex*vertex_size;
    }
    void * vertices = nullptr;
    DX8_Assert();
    DX8_ErrorCode(dx8_vb->Get_DX8_Vertex_Buffer()->Lock(start_vertex*vertex_size, vertex_count*vertex_size, (DX8LockPointer)&vertices, flags));
    return vertices;
}

void * Renderer::Try_Lock_Vertex_Buffer_Range(VertexBufferClass * vb, unsigned int start_vertex, unsigned int vertex_count, unsigned int flags)
{
    DX8VertexBufferClass * dx8_vb = static_cast<DX8VertexBufferClass *>(vb);
    const unsigned vertex_size = vb->FVF_Info().Get_FVF_Size();
    if (dx8_vb->Peek_Shadow() != nullptr)
    {
        return dx8_vb->Peek_Shadow() + start_vertex*vertex_size;
    }
    void * vertices = nullptr;
    if (dx8_vb->Get_DX8_Vertex_Buffer()->Lock(start_vertex*vertex_size, vertex_count*vertex_size, (DX8LockPointer)&vertices, flags) != D3D_OK)
    {
        return nullptr;
    }
    return vertices;
}

void Renderer::Unlock_Vertex_Buffer(VertexBufferClass * vb, void * vertices)
{
    Unlock_Vertex_Buffer_Range(vb, vertices, 0, vb->Get_Vertex_Count());
}

void Renderer::Unlock_Vertex_Buffer_Range(VertexBufferClass * vb, void * vertices, unsigned int start_vertex, unsigned int vertex_count)
{
    DX8VertexBufferClass * dx8_vb = static_cast<DX8VertexBufferClass *>(vb);
    if (dx8_vb->Peek_Shadow() != nullptr)
    {
        const unsigned vertex_size = vb->FVF_Info().Get_FVF_Size();
        Upload_Vertex_Shadow(dx8_vb, start_vertex*vertex_size, vertex_count*vertex_size);
        return;
    }
    DX8_Assert();
    DX8_ErrorCode(dx8_vb->Get_DX8_Vertex_Buffer()->Unlock());
}

void * Renderer::Lock_Index_Buffer(IndexBufferClass * ib, unsigned int flags)
{
    return Lock_Index_Buffer_Range(ib, 0, ib->Get_Index_Count(), flags);
}

void * Renderer::Lock_Index_Buffer_Range(IndexBufferClass * ib, unsigned int start_index, unsigned int index_count, unsigned int flags)
{
    DX8IndexBufferClass * dx8_ib = static_cast<DX8IndexBufferClass *>(ib);
    if (dx8_ib->Peek_Shadow() != nullptr)
    {
        return dx8_ib->Peek_Shadow() + start_index;
    }
    void * indices = nullptr;
    DX8_Assert();
    DX8_ErrorCode(dx8_ib->Get_DX8_Index_Buffer()->Lock(start_index*sizeof(unsigned short), index_count*sizeof(unsigned short), (DX8LockPointer)&indices, flags));
    return indices;
}

void Renderer::Unlock_Index_Buffer(IndexBufferClass * ib, void * indices)
{
    Unlock_Index_Buffer_Range(ib, indices, 0, ib->Get_Index_Count());
}

void Renderer::Unlock_Index_Buffer_Range(IndexBufferClass * ib, void * indices, unsigned int start_index, unsigned int index_count)
{
    DX8IndexBufferClass * dx8_ib = static_cast<DX8IndexBufferClass *>(ib);
    if (dx8_ib->Peek_Shadow() != nullptr)
    {
        Upload_Index_Shadow(dx8_ib, start_index, index_count);
        return;
    }
    DX8_Assert();
    DX8_ErrorCode(dx8_ib->Get_DX8_Index_Buffer()->Unlock());
}

void * Renderer::Lock_Dynamic_Vertex_Buffer(const DynamicVBAccessClass * vba)
{
    void * vertices = nullptr;
    DX8_Assert();
    // Lock with discard contents if the buffer offset is zero
    DX8_ErrorCode(static_cast<DX8VertexBufferClass*>(vba->Get_Vertex_Buffer())->Get_DX8_Vertex_Buffer()->Lock(
        vba->Get_Vertex_Buffer_Offset()*vba->Get_Vertex_Buffer()->FVF_Info().Get_FVF_Size(),
        vba->Get_Vertex_Count()*vba->Get_Vertex_Buffer()->FVF_Info().Get_FVF_Size(),
        (DX8LockPointer)&vertices,
        D3DLOCK_NOSYSLOCK | (!vba->Get_Vertex_Buffer_Offset() ? D3DLOCK_DISCARD : D3DLOCK_NOOVERWRITE)));
    return vertices;
}

void Renderer::Unlock_Dynamic_Vertex_Buffer(const DynamicVBAccessClass * vba, void * vertices)
{
    DX8_Assert();
    DX8_ErrorCode(static_cast<DX8VertexBufferClass*>(vba->Get_Vertex_Buffer())->Get_DX8_Vertex_Buffer()->Unlock());
}

void * Renderer::Lock_Dynamic_Index_Buffer(const DynamicIBAccessClass * iba)
{
    void * indices = nullptr;
    DX8_Assert();
    DX8_ErrorCode(static_cast<DX8IndexBufferClass*>(iba->Get_Index_Buffer())->Get_DX8_Index_Buffer()->Lock(
        iba->Get_Index_Buffer_Offset()*sizeof(WORD),
        iba->Get_Index_Count()*sizeof(WORD),
        (DX8LockPointer)&indices,
        !iba->Get_Index_Buffer_Offset() ? D3DLOCK_DISCARD : D3DLOCK_NOOVERWRITE));
    return indices;
}

void Renderer::Unlock_Dynamic_Index_Buffer(const DynamicIBAccessClass * iba, void * indices)
{
    DX8_Assert();
    DX8_ErrorCode(static_cast<DX8IndexBufferClass*>(iba->Get_Index_Buffer())->Get_DX8_Index_Buffer()->Unlock());
}

static IDirect3DVertexBuffer8 * ShadowRingVertexBuffers[RenderShadowRing_Count];
static IDirect3DIndexBuffer8 * ShadowRingIndexBuffers[RenderShadowRing_Count];
static IDirect3DVertexBuffer8 * ShadowVolumeStream;

bool Renderer::Create_Shadow_Ring(RenderShadowRing ring, unsigned vertex_size, unsigned vertex_count, unsigned index_count)
{
    IDirect3DDevice8 * device = DX8Wrapper::_Get_D3D_Device8();

    if (FAILED(DX8_CREATE_INDEX_BUFFER(device, index_count*sizeof(WORD), D3DUSAGE_WRITEONLY|D3DUSAGE_DYNAMIC, D3DFMT_INDEX16,
        D3DPOOL_DEFAULT, &ShadowRingIndexBuffers[ring])))
    {
        return false;
    }

    if (ShadowRingVertexBuffers[ring] == nullptr)
    {
        if (FAILED(DX8_CREATE_VERTEX_BUFFER(device, vertex_count*vertex_size, D3DUSAGE_WRITEONLY|D3DUSAGE_DYNAMIC, 0,
            D3DPOOL_DEFAULT, &ShadowRingVertexBuffers[ring])))
        {
            return false;
        }
    }

    return true;
}

void Renderer::Release_Shadow_Ring(RenderShadowRing ring)
{
    if (ShadowRingIndexBuffers[ring])
    {
        ShadowRingIndexBuffers[ring]->Release();
    }
    if (ShadowRingVertexBuffers[ring])
    {
        ShadowRingVertexBuffers[ring]->Release();
    }
    ShadowRingIndexBuffers[ring] = nullptr;
    ShadowRingVertexBuffers[ring] = nullptr;
}

bool Renderer::Has_Shadow_Ring(RenderShadowRing ring)
{
    return ShadowRingVertexBuffers[ring] != nullptr && ShadowRingIndexBuffers[ring] != nullptr;
}

bool Renderer::Lock_Shadow_Ring_Vertices(RenderShadowRing ring, unsigned first, unsigned count, unsigned vertex_size, bool discard, void ** vertices)
{
    return ShadowRingVertexBuffers[ring]->Lock(first*vertex_size, count*vertex_size, (DX8LockPointer)vertices,
        discard ? D3DLOCK_DISCARD : D3DLOCK_NOOVERWRITE) == D3D_OK;
}

void Renderer::Unlock_Shadow_Ring_Vertices(RenderShadowRing ring)
{
    ShadowRingVertexBuffers[ring]->Unlock();
}

bool Renderer::Lock_Shadow_Ring_Indices(RenderShadowRing ring, unsigned first, unsigned count, bool discard, unsigned short ** indices)
{
    return ShadowRingIndexBuffers[ring]->Lock(first*sizeof(short), count*sizeof(short), (DX8LockPointer)indices,
        discard ? D3DLOCK_DISCARD : D3DLOCK_NOOVERWRITE) == D3D_OK;
}

void Renderer::Unlock_Shadow_Ring_Indices(RenderShadowRing ring)
{
    ShadowRingIndexBuffers[ring]->Unlock();
}

void Renderer::Set_Shadow_Ring_Indices(RenderShadowRing ring, unsigned base_vertex)
{
    DX8Wrapper::Set_DX8_Indices(ShadowRingIndexBuffers[ring], base_vertex);
}

void Renderer::Set_Shadow_Ring_Stream(RenderShadowRing ring, unsigned vertex_size)
{
    DX8Wrapper::Set_DX8_Stream_Source(0, ShadowRingVertexBuffers[ring], 0, vertex_size);
}

static void Set_Shadow_Volume_Buffer(IDirect3DVertexBuffer8 * vertex_buffer, unsigned vertex_size)
{
    if (vertex_buffer != ShadowVolumeStream)
    {
        DX8Wrapper::Set_DX8_Stream_Source(0, vertex_buffer, 0, vertex_size);
        ShadowVolumeStream = vertex_buffer;
    }
}

void Renderer::Set_Shadow_Ring_Stream_Cached(RenderShadowRing ring, unsigned vertex_size)
{
    Set_Shadow_Volume_Buffer(ShadowRingVertexBuffers[ring], vertex_size);
}

void Renderer::Set_Shadow_Volume_Stream(DX8VertexBufferClass * vb)
{
    Set_Shadow_Volume_Buffer(vb->Get_DX8_Vertex_Buffer(), vb->FVF_Info().Get_FVF_Size());
}

void Renderer::Reset_Shadow_Volume_Stream()
{
    ShadowVolumeStream = nullptr;
}

static D3DPOOL To_D3D_Pool(TextureBaseClass::PoolType pool)
{
    switch (pool)
    {
        case TextureBaseClass::POOL_DEFAULT:
            return D3DPOOL_DEFAULT;
        case TextureBaseClass::POOL_MANAGED:
            return D3DPOOL_MANAGED;
        case TextureBaseClass::POOL_SYSTEMMEM:
            return D3DPOOL_SYSTEMMEM;
        default:
            WWASSERT(0);
            return D3DPOOL_DEFAULT;
    }
}

// A default pool texture has to be created again after a device reset.
static void Track_Default_Pool_Texture(TextureClass * texture, bool render_target)
{
    if (texture->Get_Pool() == TextureBaseClass::POOL_DEFAULT)
    {
        texture->Set_Dirty();
        DX8TextureManagerClass::Add(new DX8TextureTrackerClass(texture->Get_Width(), texture->Get_Height(), texture->Get_Texture_Format(),
            texture->MipLevelCount, texture, render_target));
    }
}

void Renderer::Create_Procedural_Texture(TextureClass * texture, bool render_target)
{
    texture->Poke_Texture(DX8Wrapper::_Create_DX8_Texture(texture->Get_Width(), texture->Get_Height(), texture->Get_Texture_Format(),
        texture->MipLevelCount, To_D3D_Pool(texture->Get_Pool()), render_target));
    Track_Default_Pool_Texture(texture, render_target);
}

void Renderer::Create_Texture_From_Surface(TextureClass * texture, SurfaceClass * surface)
{
    texture->Poke_Texture(DX8Wrapper::_Create_DX8_Texture(surface->Peek_D3D_Surface(), texture->MipLevelCount));
}

void Renderer::Create_Depth_Texture(ZTextureClass * texture)
{
    texture->Poke_Texture(DX8Wrapper::_Create_DX8_ZTexture(texture->Get_Width(), texture->Get_Height(), texture->Get_Texture_Format(),
        texture->MipLevelCount, To_D3D_Pool(texture->Get_Pool())));

    if (texture->Get_Pool() == TextureBaseClass::POOL_DEFAULT)
    {
        texture->Set_Dirty();
        DX8TextureManagerClass::Add(new DX8ZTextureTrackerClass(texture->Get_Width(), texture->Get_Height(), texture->Get_Texture_Format(),
            texture->MipLevelCount, texture));
    }
}

void Renderer::Create_Cube_Texture(CubeTextureClass * texture, bool render_target)
{
    texture->Poke_Texture(DX8Wrapper::_Create_DX8_Cube_Texture(texture->Get_Width(), texture->Get_Height(), texture->Get_Texture_Format(),
        texture->MipLevelCount, To_D3D_Pool(texture->Get_Pool()), render_target));
    Track_Default_Pool_Texture(texture, render_target);
}

void Renderer::Create_Volume_Texture(VolumeTextureClass * texture, unsigned int depth, bool render_target)
{
    texture->Poke_Texture(DX8Wrapper::_Create_DX8_Volume_Texture(texture->Get_Width(), texture->Get_Height(), depth, texture->Get_Texture_Format(),
        texture->MipLevelCount, To_D3D_Pool(texture->Get_Pool())));
    Track_Default_Pool_Texture(texture, render_target);
}

SurfaceClass * Renderer::Get_Texture_Surface_Level(const TextureClass * texture, unsigned int level)
{
    IDirect3DTexture8 * d3d_texture = texture->Peek_D3D_Texture();
    if (d3d_texture == nullptr)
    {
        WWASSERT_PRINT(0, "Get_Surface_Level: D3DTexture is null!");
        return nullptr;
    }

    // Surfaces are for CPU access, so they come from the lockable copy
    IDirect3DTexture8 * lockable = DX8Wrapper::_Peek_Lockable_Texture(d3d_texture);
    IDirect3DSurface8 * d3d_surface = nullptr;
    DX8_ErrorCode(lockable->GetSurfaceLevel(level, &d3d_surface));
    SurfaceClass * surface = new SurfaceClass(d3d_surface);
    d3d_surface->Release();

    if (lockable != d3d_texture)
    {
        surface->UploadTexture = d3d_texture;
        surface->UploadTexture->AddRef();
    }

    return surface;
}

bool Renderer::Begin_Texture_Load(TextureLoadTaskClass * task, unsigned int mip_level_count)
{
    task->D3DTexture = DX8Wrapper::_Create_DX8_Texture
    (
        task->Width,
        task->Height,
        task->Format,
        (MipCountType)mip_level_count,
        D3DPOOL_MANAGED
    );

    // Texture creation can fail, e.g. when out of memory
    return task->D3DTexture != nullptr;
}

void Renderer::Lock_Texture_Load(TextureLoadTaskClass * task)
{
    task->MipLevelCount = task->D3DTexture->GetLevelCount();
    IDirect3DTexture8 * lockable = DX8Wrapper::_Peek_Lockable_Texture(task->Peek_D3D_Texture());

    for (unsigned int i = 0; i < task->MipLevelCount; ++i)
    {
        D3DLOCKED_RECT locked_rect;
        DX8_ErrorCode(lockable->LockRect(i, &locked_rect, nullptr, 0));
        task->LockedSurfacePtr[i] = (unsigned char *)locked_rect.pBits;
        task->LockedSurfacePitch[i] = locked_rect.Pitch;
    }
}

void Renderer::Unlock_Texture_Load(TextureLoadTaskClass * task)
{
    IDirect3DTexture8 * lockable = DX8Wrapper::_Peek_Lockable_Texture(task->Peek_D3D_Texture());

    for (unsigned int i = 0; i < task->MipLevelCount; ++i)
    {
        if (task->LockedSurfacePtr[i])
        {
            WWASSERT(ThreadClass::_Get_Current_Thread_ID() == DX8Wrapper::_Get_Main_Thread_ID());
            DX8_ErrorCode(lockable->UnlockRect(i));
        }
        task->LockedSurfacePtr[i] = nullptr;
    }
    DX8Wrapper::_Upload_Lockable_Texture(task->Peek_D3D_Texture());
}

void Renderer::Apply_Texture_Load(TextureLoadTaskClass * task, bool initialize)
{
    WWASSERT(task->D3DTexture);

    // Verify that none of the mip levels are locked
    for (unsigned i=0;i<task->MipLevelCount;++i)
    {
        WWASSERT(task->LockedSurfacePtr[i]==nullptr);
    }

    task->Texture->Apply_New_Surface(task->D3DTexture, initialize);

    task->D3DTexture->Release();
    task->D3DTexture = nullptr;
}

void Renderer::Set_Index_Buffer_Raw(DX8IndexBufferClass * ib, unsigned base_vertex)
{
    DX8Wrapper::Set_DX8_Indices(ib->Get_DX8_Index_Buffer(), base_vertex);
}

TextureClass * Renderer::Create_Render_Target(int width, int height, WW3DFormat format)
{
    return DX8Wrapper::Create_Render_Target(width, height, format);
}

void Renderer::Create_Render_Target_With_Z(int width, int height, WW3DFormat format, WW3DZFormat zformat, TextureClass ** target, ZTextureClass ** depth_buffer)
{
    DX8Wrapper::Create_Render_Target(width, height, format, zformat, target, depth_buffer);
}

SurfaceClass * Renderer::Get_Back_Buffer(unsigned int num)
{
    return DX8Wrapper::_Get_DX8_Back_Buffer(num);
}

unsigned Renderer::Get_Sampler_State_Raw(unsigned sampler, unsigned state)
{
    DWORD value = 0;
    DX8Wrapper::_Get_D3D_Device8()->GetSamplerState(sampler, static_cast<D3DSAMPLERSTATETYPE>(state), &value);
    return value;
}

void Renderer::Set_Stream_Source_Raw(unsigned stream, IDirect3DVertexBuffer9 * vertex_buffer, unsigned offset, unsigned stride)
{
    DX8Wrapper::Set_DX8_Stream_Source(stream, vertex_buffer, offset, stride);
}

void Renderer::Set_Indices_Raw(IDirect3DIndexBuffer9 * index_buffer, unsigned base_vertex)
{
    DX8Wrapper::Set_DX8_Indices(index_buffer, base_vertex);
}

void Renderer::Set_Vertex_Format_Raw(unsigned fvf)
{
    DX8_SET_FVF(DX8Wrapper::_Get_D3D_Device8(), fvf);
}

void Renderer::Bind_Vertex_Shader_Raw(IDirect3DVertexShader9 * vertex_shader)
{
    DX8Wrapper::Bind_Vertex_Shader(vertex_shader);
}

void Renderer::Set_Light_Raw(unsigned index, _D3DLIGHT9 * light)
{
    DX8Wrapper::Set_DX8_Light(index, light);
}

void Renderer::Set_Material_Raw(const _D3DMATERIAL9 * material)
{
    DX8Wrapper::Set_DX8_Material(material);
}

void Renderer::Get_Viewport_Raw(_D3DVIEWPORT9 & viewport)
{
    DX8Wrapper::Get_Viewport(viewport);
}

void Renderer::Set_Viewport_Raw(const _D3DVIEWPORT9 & viewport)
{
    DX8Wrapper::Set_Viewport(&viewport);
}

unsigned Renderer::Get_Sent_Render_State(unsigned state)
{
    return DX8Wrapper::Get_Device_Render_State(static_cast<D3DRENDERSTATETYPE>(state));
}

unsigned Renderer::Get_Sent_Texture_Stage_State(unsigned stage, unsigned state)
{
    return DX8Wrapper::Get_Device_Texture_Stage_State(stage, static_cast<D3DTEXTURESTAGESTATETYPE>(state));
}

long Renderer::Get_Render_Target_Raw(IDirect3DSurface9 ** target)
{
    return DX8Wrapper::_Get_D3D_Device8()->GetRenderTarget(0, target);
}

long Renderer::Get_Depth_Surface_Raw(IDirect3DSurface9 ** depth)
{
    return DX8Wrapper::_Get_D3D_Device8()->GetDepthStencilSurface(depth);
}

long Renderer::Set_Depth_Surface_Raw(IDirect3DSurface9 * depth)
{
    return DX8Wrapper::_Get_D3D_Device8()->SetDepthStencilSurface(depth);
}

long Renderer::Set_Render_Surfaces_Raw(IDirect3DSurface9 * target, IDirect3DSurface9 * depth)
{
    return DX8Wrapper::Set_DX8_Render_Target_Surfaces(target, depth);
}

void Renderer::Set_Render_Target_Raw(IDirect3DSurface9 * target, IDirect3DSurface9 * depth)
{
    DX8Wrapper::Set_Render_Target(target, depth);
}

long Renderer::Create_Texture_Raw(unsigned width, unsigned height, unsigned levels, unsigned usage, unsigned format, unsigned pool, IDirect3DTexture9 ** texture)
{
    return DX8Wrapper::_Get_D3D_Device8()->CreateTexture(width, height, levels, usage, static_cast<D3DFORMAT>(format), static_cast<D3DPOOL>(pool), texture, nullptr);
}

long Renderer::Create_Render_Surface_Raw(unsigned width, unsigned height, unsigned format, unsigned multisample_type, unsigned multisample_quality, bool lockable, IDirect3DSurface9 ** surface)
{
    return DX8Wrapper::_Get_D3D_Device8()->CreateRenderTarget(width, height, static_cast<D3DFORMAT>(format), static_cast<D3DMULTISAMPLE_TYPE>(multisample_type), multisample_quality, lockable, surface, nullptr);
}

long Renderer::Create_Depth_Surface_Raw(unsigned width, unsigned height, unsigned format, unsigned multisample_type, unsigned multisample_quality, bool discard, IDirect3DSurface9 ** surface)
{
    return DX8Wrapper::_Get_D3D_Device8()->CreateDepthStencilSurface(width, height, static_cast<D3DFORMAT>(format), static_cast<D3DMULTISAMPLE_TYPE>(multisample_type), multisample_quality, discard, surface, nullptr);
}

long Renderer::Create_System_Surface_Raw(unsigned width, unsigned height, unsigned format, IDirect3DSurface9 ** surface)
{
    return DX8Wrapper::_Get_D3D_Device8()->CreateOffscreenPlainSurface(width, height, static_cast<D3DFORMAT>(format), D3DPOOL_SYSTEMMEM, surface, nullptr);
}

long Renderer::Create_Vertex_Buffer_Raw(unsigned size, unsigned usage, unsigned fvf, unsigned pool, IDirect3DVertexBuffer9 ** vertex_buffer)
{
    return DX8_CREATE_VERTEX_BUFFER(DX8Wrapper::_Get_D3D_Device8(), size, usage, fvf, static_cast<D3DPOOL>(pool), vertex_buffer);
}

long Renderer::Create_Index_Buffer_Raw(unsigned size, unsigned usage, unsigned format, unsigned pool, IDirect3DIndexBuffer9 ** index_buffer)
{
    return DX8_CREATE_INDEX_BUFFER(DX8Wrapper::_Get_D3D_Device8(), size, usage, static_cast<D3DFORMAT>(format), static_cast<D3DPOOL>(pool), index_buffer);
}

long Renderer::Create_Vertex_Declaration_Raw(const _D3DVERTEXELEMENT9 * elements, IDirect3DVertexDeclaration9 ** declaration)
{
    return DX8Wrapper::_Get_D3D_Device8()->CreateVertexDeclaration(elements, declaration);
}

long Renderer::Create_Vertex_Shader_Raw(const unsigned long * code, IDirect3DVertexShader9 ** vertex_shader)
{
    return DX8Wrapper::_Get_D3D_Device8()->CreateVertexShader(code, vertex_shader);
}

long Renderer::Create_Pixel_Shader_Raw(const unsigned long * code, IDirect3DPixelShader9 ** pixel_shader)
{
    return DX8Wrapper::_Get_D3D_Device8()->CreatePixelShader(code, pixel_shader);
}

long Renderer::Copy_Surface_Raw(IDirect3DSurface9 * source, const tagRECT * source_rects, unsigned rect_count, IDirect3DSurface9 * destination, const tagPOINT * destination_points)
{
    return DX8Wrapper::_Copy_DX8_Rects(source, source_rects, rect_count, destination, destination_points);
}

IDirect3DTexture9 * Renderer::Create_Managed_Texture(unsigned width, unsigned height, WW3DFormat format, unsigned mip_level_count)
{
    return DX8Wrapper::_Create_DX8_Texture(width, height, format, static_cast<MipCountType>(mip_level_count), D3DPOOL_MANAGED, false);
}

IDirect3DTexture9 * Renderer::Get_Lockable_Texture(IDirect3DTexture9 * texture)
{
    return DX8Wrapper::_Peek_Lockable_Texture(texture);
}

void Renderer::Upload_Lockable_Texture(IDirect3DBaseTexture9 * texture, bool whole_texture)
{
    DX8Wrapper::_Upload_Lockable_Texture(texture, whole_texture);
}

bool Renderer::Supports_Texture_Usage_Raw(unsigned format, unsigned usage)
{
    IDirect3DDevice9 * device = DX8Wrapper::_Get_D3D_Device8();
    IDirect3D9 * d3d = nullptr;
    if (device == nullptr || FAILED(device->GetDirect3D(&d3d)))
    {
        return false;
    }
    D3DDEVICE_CREATION_PARAMETERS params;
    D3DDISPLAYMODE mode;
    bool supported = false;
    if (SUCCEEDED(device->GetCreationParameters(&params)) && SUCCEEDED(d3d->GetAdapterDisplayMode(params.AdapterOrdinal, &mode)))
    {
        supported = d3d->CheckDeviceFormat(params.AdapterOrdinal, params.DeviceType, mode.Format, usage, D3DRTYPE_TEXTURE,
            static_cast<D3DFORMAT>(format)) == D3D_OK;
    }
    d3d->Release();
    return supported;
}

long Renderer::Bind_Render_Surface_Raw(IDirect3DSurface9 * target)
{
    return DX8Wrapper::_Get_D3D_Device8()->SetRenderTarget(0, target);
}
