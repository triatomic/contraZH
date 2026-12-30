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

#include "StdAfx.h"

#include "ViewportOverlay.h"

#include "BoneView.h"

#include "WW3D2/hlod.h"
#include "WW3D2/mesh.h"
#include "WW3D2/meshmdl.h"
#include "WW3D2/rendobj.h"
#include "WW3D2/Renderer.h"
#include "WW3D2/shader.h"
#include "WW3D2/vertmaterial.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <vector>

namespace
{

// Cube layout, in pixels. The picture holds the cube in any turn.
const float CUBE_HALF = 30.0F;
const float CUBE_INSET = 66.0F;
const int CUBE_PICTURE = 128;

// Radius of the cube's edges, where the cube runs from -1 to 1
const float CUBE_ROUND = 0.16F;

// Samples per pixel along each axis
const int CUBE_SAMPLES = 3;
const float CUBE_OPACITY = 0.92F;

// Face coordinate where the edge and corner regions begin
const float EDGE_SPLIT = 0.62F;

const DWORD SNAP_MS = 180;
const int DRAG_START_PIXELS = 3;
const int ORBIT_GAIN = 3;

const int LABEL_CELL = 128;
const int LABEL_FONT = 26;
const int ATLAS_WIDTH = LABEL_CELL * 6;

const Vector3 COLOR_CUBE(232.0F, 236.0F, 242.0F);
const Vector3 COLOR_CUBE_HOVER(74.0F, 144.0F, 235.0F);
const Vector3 COLOR_LABEL(44.0F, 52.0F, 66.0F);
const Vector3 COLOR_LABEL_HOVER(255.0F, 255.0F, 255.0F);

const int STATS_FONT = 13;
const int STATS_LINE_HEIGHT = 18;
const int STATS_PAD_X = 10;
const int STATS_PAD_Y = 6;
const int STATS_COLUMN_GAP = 14;
const float STATS_ROUND = 6.0F;
const float STATS_LEFT = 10.0F;
const float STATS_TOP = 10.0F;
const float STATS_OPACITY = 0.75F;

const Vector3 COLOR_STATS_PANEL(22.0F, 25.0F, 31.0F);
const Vector3 COLOR_STATS_NAME(255.0F, 170.0F, 64.0F);
const Vector3 COLOR_STATS_LABEL(150.0F, 160.0F, 175.0F);
const Vector3 COLOR_STATS_VALUE(240.0F, 243.0F, 248.0F);
const Vector3 COLOR_STATS_TOTAL(130.0F, 140.0F, 155.0F);

// right and up are the label's axes, as seen by a camera facing the side
struct CubeFace
{
	Vector3		normal;
	Vector3		right;
	Vector3		up;
	const char	*label;
};

// Front is +X, matching Camera > Front
const CubeFace FACES[6] =
{
	{ Vector3(1.0F, 0.0F, 0.0F),	Vector3(0.0F, 1.0F, 0.0F),	Vector3(0.0F, 0.0F, 1.0F),	"FRONT" },
	{ Vector3(-1.0F, 0.0F, 0.0F),	Vector3(0.0F, -1.0F, 0.0F),	Vector3(0.0F, 0.0F, 1.0F),	"BACK" },
	{ Vector3(0.0F, -1.0F, 0.0F),	Vector3(1.0F, 0.0F, 0.0F),	Vector3(0.0F, 0.0F, 1.0F),	"LEFT" },
	{ Vector3(0.0F, 1.0F, 0.0F),	Vector3(-1.0F, 0.0F, 0.0F),	Vector3(0.0F, 0.0F, 1.0F),	"RIGHT" },
	{ Vector3(0.0F, 0.0F, 1.0F),	Vector3(0.0F, 1.0F, 0.0F),	Vector3(-1.0F, 0.0F, 0.0F),	"TOP" },
	{ Vector3(0.0F, 0.0F, -1.0F),	Vector3(0.0F, 1.0F, 0.0F),	Vector3(1.0F, 0.0F, 0.0F),	"BOTTOM" },
};

// The axes of an orthographic view of the cube, and its centre in the viewport
struct CubeView
{
	Vector3	right;
	Vector3	up;
	Vector3	back;
	float	cx;
	float	cy;
};

struct OverlayVertex
{
	float	x, y, z, rhw;
	DWORD	color;
	float	u, v;
};

const DWORD OVERLAY_FVF = D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1;

const D3DRENDERSTATETYPE RENDER_STATES[] =
{
	D3DRS_ALPHABLENDENABLE,
	D3DRS_SRCBLEND,
	D3DRS_DESTBLEND,
	D3DRS_ZENABLE,
	D3DRS_ZWRITEENABLE,
	D3DRS_CULLMODE,
	D3DRS_LIGHTING,
	D3DRS_FOGENABLE,
	D3DRS_ALPHATESTENABLE,
	D3DRS_FILLMODE,
	D3DRS_ZFUNC,
	D3DRS_COLORWRITEENABLE,
};

const DWORD RENDER_VALUES[] =
{
	TRUE,
	D3DBLEND_SRCALPHA,
	D3DBLEND_INVSRCALPHA,
	D3DZB_FALSE,
	FALSE,
	D3DCULL_NONE,
	FALSE,
	FALSE,
	FALSE,
	D3DFILL_SOLID,
	D3DCMP_LESSEQUAL,
	0x0F,
};

const D3DTEXTURESTAGESTATETYPE STAGE_STATES[] =
{
	D3DTSS_COLOROP,
	D3DTSS_COLORARG1,
	D3DTSS_COLORARG2,
	D3DTSS_ALPHAOP,
	D3DTSS_ALPHAARG1,
	D3DTSS_ALPHAARG2,
};

const int RENDER_STATE_COUNT = OverlayStates::RENDER_STATE_COUNT;
const int STAGE_STATE_COUNT = OverlayStates::STAGE_STATE_COUNT;
static_assert(sizeof(RENDER_STATES) / sizeof(RENDER_STATES[0]) == RENDER_STATE_COUNT, "one saved value per render state");
static_assert(sizeof(STAGE_STATES) / sizeof(STAGE_STATES[0]) == STAGE_STATE_COUNT, "one saved value per stage state");

}	// namespace

void Begin_Overlay(IDirect3DDevice8 *dev, OverlayStates &saved)
{
	// A wrapper pass first, so no shader or texture mapper from the scene is left bound
	ShaderClass shader = ShaderClass::_PresetOpaqueSolidShader;
	Renderer::Set_Shader(shader);
	Renderer::Set_Texture(0, nullptr);
	VertexMaterialClass *material = VertexMaterialClass::Get_Preset(VertexMaterialClass::PRELIT_DIFFUSE);
	Renderer::Set_Material(material);
	REF_PTR_RELEASE(material);
	Renderer::Apply_Render_State_Changes();

	for (int i = 0; i < RENDER_STATE_COUNT; i++)
	{
		saved.render[i] = RENDER_VALUES[i];
		saved.render[i] = Renderer::Get_Render_State_Raw(RENDER_STATES[i]);
		Renderer::Set_Render_State_Raw(RENDER_STATES[i], RENDER_VALUES[i]);
	}

	for (int i = 0; i < STAGE_STATE_COUNT; i++)
	{
		saved.stage[i] = 0;
		saved.stage[i] = Renderer::Get_Texture_Stage_State_Raw(0, STAGE_STATES[i]);
	}

	saved.min_filter = D3DTEXF_LINEAR;
	saved.mag_filter = D3DTEXF_LINEAR;
	saved.mip_filter = D3DTEXF_NONE;
	VIEW_GET_FILTER(dev, MINFILTER, &saved.min_filter);
	VIEW_GET_FILTER(dev, MAGFILTER, &saved.mag_filter);
	VIEW_GET_FILTER(dev, MIPFILTER, &saved.mip_filter);
	VIEW_SET_FILTER(dev, MINFILTER, D3DTEXF_LINEAR);
	VIEW_SET_FILTER(dev, MAGFILTER, D3DTEXF_LINEAR);
	VIEW_SET_FILTER(dev, MIPFILTER, D3DTEXF_NONE);

	saved.fvf = 0;
	VIEW_GET_FVF(dev, &saved.fvf);
	Renderer::Set_Vertex_Format_Raw(OVERLAY_FVF);

	saved.texture = nullptr;
	saved.texture = Renderer::Get_Texture_Raw(0);

	Renderer::Set_Texture_Stage_State_Raw(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
	Renderer::Set_Texture_Stage_State_Raw(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
	Renderer::Set_Texture_Stage_State_Raw(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
	Renderer::Set_Texture_Stage_State_Raw(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
}

void Set_Overlay_Texture(IDirect3DDevice8 *dev, IDirect3DTexture8 *texture)
{
	Renderer::Bind_Texture_Raw(0, texture);
	Renderer::Set_Texture_Stage_State_Raw(0, D3DTSS_COLOROP, D3DTOP_SELECTARG2);
	Renderer::Set_Texture_Stage_State_Raw(0, D3DTSS_ALPHAOP, (texture != nullptr) ? D3DTOP_MODULATE : D3DTOP_SELECTARG2);
}

void End_Overlay(IDirect3DDevice8 *dev, OverlayStates &saved)
{
	Renderer::Bind_Texture_Raw(0, saved.texture);
	if (saved.texture != nullptr)
	{
		saved.texture->Release();
		saved.texture = nullptr;
	}

	if (saved.fvf != 0)
	{
		Renderer::Set_Vertex_Format_Raw(saved.fvf);
	}

	VIEW_SET_FILTER(dev, MINFILTER, saved.min_filter);
	VIEW_SET_FILTER(dev, MAGFILTER, saved.mag_filter);
	VIEW_SET_FILTER(dev, MIPFILTER, saved.mip_filter);

	for (int i = 0; i < STAGE_STATE_COUNT; i++)
	{
		Renderer::Set_Texture_Stage_State_Raw(0, STAGE_STATES[i], saved.stage[i]);
	}

	for (int i = 0; i < RENDER_STATE_COUNT; i++)
	{
		Renderer::Set_Render_State_Raw(RENDER_STATES[i], saved.render[i]);
	}

	Renderer::Invalidate_Cached_Render_States();
}

namespace
{

struct TextItem
{
	std::string	text;
	RECT			rect;
	UINT			format;
	Vector3		color;
};

// Greyscale antialiasing, because ClearType's colour fringes are not a coverage value
HFONT Create_Overlay_Font(int height)
{
	return ::CreateFontA(-height, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
		OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, "Segoe UI");
}

int Get_Text_Width(const std::string &text, int font_height)
{
	SIZE size = { 0, 0 };
	HDC dc = ::CreateCompatibleDC(nullptr);
	if (dc != nullptr)
	{
		HFONT font = Create_Overlay_Font(font_height);
		HGDIOBJ old_font = ::SelectObject(dc, (font != nullptr) ? (HGDIOBJ)font : ::GetStockObject(DEFAULT_GUI_FONT));
		::GetTextExtentPoint32A(dc, text.c_str(), (int)text.size(), &size);
		::SelectObject(dc, old_font);
		if (font != nullptr)
		{
			::DeleteObject(font);
		}
		::DeleteDC(dc);
	}
	return size.cx;
}

// Writes the glyph coverage of each pixel, 0 to 255
bool Rasterize_Text(int width, int height, const std::vector<TextItem> &items, int font_height, std::vector<BYTE> &coverage)
{
	HDC dc = ::CreateCompatibleDC(nullptr);
	if (dc == nullptr)
	{
		return false;
	}

	BITMAPINFO info;
	::ZeroMemory(&info, sizeof(info));
	info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	info.bmiHeader.biWidth = width;
	info.bmiHeader.biHeight = -height;
	info.bmiHeader.biPlanes = 1;
	info.bmiHeader.biBitCount = 32;
	info.bmiHeader.biCompression = BI_RGB;

	void *bits = nullptr;
	HBITMAP bitmap = ::CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
	if (bitmap == nullptr || bits == nullptr)
	{
		if (bitmap != nullptr)
		{
			::DeleteObject(bitmap);
		}
		::DeleteDC(dc);
		return false;
	}

	const int pixel_count = width * height;
	::ZeroMemory(bits, pixel_count * 4);

	HFONT font = Create_Overlay_Font(font_height);
	HGDIOBJ old_bitmap = ::SelectObject(dc, bitmap);
	HGDIOBJ old_font = ::SelectObject(dc, (font != nullptr) ? (HGDIOBJ)font : ::GetStockObject(DEFAULT_GUI_FONT));
	::SetTextColor(dc, RGB(255, 255, 255));
	::SetBkMode(dc, TRANSPARENT);

	for (size_t i = 0; i < items.size(); i++)
	{
		RECT rect = items[i].rect;
		::DrawTextA(dc, items[i].text.c_str(), -1, &rect, items[i].format | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
	}
	::GdiFlush();

	coverage.resize(pixel_count);
	const DWORD *source = (const DWORD *)bits;
	for (int p = 0; p < pixel_count; p++)
	{
		coverage[p] = (BYTE)(source[p] & 0xFF);
	}

	::SelectObject(dc, old_font);
	::SelectObject(dc, old_bitmap);
	if (font != nullptr)
	{
		::DeleteObject(font);
	}
	::DeleteObject(bitmap);
	::DeleteDC(dc);
	return true;
}

}	// namespace

IDirect3DTexture8 *Create_Overlay_Texture(IDirect3DDevice8 *dev, int width, int height, const DWORD *pixels)
{
	IDirect3DTexture8 *texture = nullptr;
	// D3D9Ex has no managed pool, and a dynamic texture locks in the default one
	HRESULT result = Renderer::Create_Texture_Raw(width, height, 1, D3DUSAGE_DYNAMIC, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &texture);
	if (FAILED(result) || texture == nullptr)
	{
		return nullptr;
	}

	D3DLOCKED_RECT locked;
	if (FAILED(texture->LockRect(0, &locked, nullptr, 0)))
	{
		texture->Release();
		return nullptr;
	}

	for (int y = 0; y < height; y++)
	{
		::memcpy((BYTE *)locked.pBits + y * locked.Pitch, pixels + y * width, width * 4);
	}
	texture->UnlockRect(0);
	return texture;
}

namespace
{

void Set_Vertex(OverlayVertex &vertex, float x, float y, DWORD color, float u, float v)
{
	// Half a pixel back, so texel centres land on pixel centres
	vertex.x = x - 0.5F;
	vertex.y = y - 0.5F;
	vertex.z = 0.0F;
	vertex.rhw = 1.0F;
	vertex.color = color;
	vertex.u = u;
	vertex.v = v;
}

DWORD Pack_Color(const Vector3 &color, float alpha)
{
	const int r = (int)min(max(color.X + 0.5F, 0.0F), 255.0F);
	const int g = (int)min(max(color.Y + 0.5F, 0.0F), 255.0F);
	const int b = (int)min(max(color.Z + 0.5F, 0.0F), 255.0F);
	return D3DCOLOR_ARGB((int)(alpha * 255.0F + 0.5F), r, g, b);
}

// Blends a picture over the viewport, one texel per pixel
void Draw_Picture(IDirect3DDevice8 *dev, float left, float top, int width, int height, const std::vector<DWORD> &pixels)
{
	OverlayStates saved;
	Begin_Overlay(dev, saved);

	IDirect3DTexture8 *texture = Create_Overlay_Texture(dev, width, height, &pixels[0]);
	if (texture != nullptr)
	{
		const float right = left + (float)width;
		const float bottom = top + (float)height;
		OverlayVertex vertices[4];
		Set_Vertex(vertices[0], left, top, 0xFFFFFFFF, 0.0F, 0.0F);
		Set_Vertex(vertices[1], right, top, 0xFFFFFFFF, 1.0F, 0.0F);
		Set_Vertex(vertices[2], left, bottom, 0xFFFFFFFF, 0.0F, 1.0F);
		Set_Vertex(vertices[3], right, bottom, 0xFFFFFFFF, 1.0F, 1.0F);

		// The picture brings its own colours
		Set_Overlay_Texture(dev, texture);
		Renderer::Set_Texture_Stage_State_Raw(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
		dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, vertices, sizeof(OverlayVertex));
		Renderer::Bind_Texture_Raw(0, nullptr);
		texture->Release();
	}

	End_Overlay(dev, saved);
}

bool Get_Cube_View(HWND hwnd, const Matrix3D &camera, CubeView &view)
{
	RECT rect;
	if (!::GetClientRect(hwnd, &rect))
	{
		return false;
	}
	if ((float)rect.right < CUBE_INSET * 2.0F || (float)rect.bottom < CUBE_INSET * 2.0F)
	{
		return false;
	}

	view.right = camera.Get_X_Vector();
	view.up = camera.Get_Y_Vector();
	view.back = camera.Get_Z_Vector();
	view.cx = (float)rect.right - CUBE_INSET;
	view.cy = CUBE_INSET;
	return true;
}

void Project(const CubeView &view, const Vector3 &point, float &x, float &y)
{
	x = view.cx + CUBE_HALF * Vector3::Dot_Product(point, view.right);
	y = view.cy - CUBE_HALF * Vector3::Dot_Product(point, view.up);
}

bool Is_Face_Visible(const CubeView &view, const CubeFace &face)
{
	return Vector3::Dot_Product(face.normal, view.back) > 0.05F;
}

int Region_Index(float coordinate)
{
	if (coordinate < -EDGE_SPLIT)
	{
		return -1;
	}
	if (coordinate > EDGE_SPLIT)
	{
		return 1;
	}
	return 0;
}

// Looks at center from the region's side. Straight up and down keep Front at the bottom and top.
Matrix3D Build_Snap_Transform(const Vector3 &region, const Vector3 &center, float distance)
{
	Vector3 back = region;
	back.Normalize();

	Vector3 up_hint(0.0F, 0.0F, 1.0F);
	if (fabs(back.Z) > 0.999F)
	{
		up_hint = (back.Z > 0.0F) ? Vector3(-1.0F, 0.0F, 0.0F) : Vector3(1.0F, 0.0F, 0.0F);
	}

	Vector3 right;
	Vector3::Normalized_Cross_Product(up_hint, back, &right);
	Vector3 up;
	Vector3::Cross_Product(back, right, &up);
	return Matrix3D(right, up, back, center + back * distance);
}

const std::vector<BYTE> &Get_Label_Atlas()
{
	static std::vector<BYTE> atlas;
	if (atlas.empty())
	{
		std::vector<TextItem> items(6);
		for (int i = 0; i < 6; i++)
		{
			items[i].text = FACES[i].label;
			items[i].format = DT_CENTER;
			::SetRect(&items[i].rect, i * LABEL_CELL, 0, (i + 1) * LABEL_CELL, LABEL_CELL);
		}
		if (!Rasterize_Text(ATLAS_WIDTH, LABEL_CELL, items, LABEL_FONT, atlas))
		{
			atlas.assign(ATLAS_WIDTH * LABEL_CELL, 0);
		}
	}
	return atlas;
}

// a and b run -1 to 1 along the face's right and up axes
float Sample_Label(const std::vector<BYTE> &atlas, int face, float a, float b)
{
	const float limit = (float)LABEL_CELL - 1.001F;
	const float x = min(max((a + 1.0F) * 0.5F * (float)LABEL_CELL - 0.5F, 0.0F), limit);
	const float y = min(max((1.0F - b) * 0.5F * (float)LABEL_CELL - 0.5F, 0.0F), limit);
	const int ix = (int)x;
	const int iy = (int)y;
	const float fx = x - (float)ix;
	const float fy = y - (float)iy;

	const BYTE *row = &atlas[iy * ATLAS_WIDTH + face * LABEL_CELL + ix];
	const float upper = (float)row[0] + ((float)row[1] - (float)row[0]) * fx;
	const float lower = (float)row[ATLAS_WIDTH] + ((float)row[ATLAS_WIDTH + 1] - (float)row[ATLAS_WIDTH]) * fx;
	return (upper + (lower - upper) * fy) / 255.0F;
}

// The point of the rounded cube that the view shows at origin, a point on the plane through the cube's centre
bool Trace_Cube(const Vector3 &origin, const Vector3 &back, Vector3 &point, Vector3 &normal)
{
	float enter = -1000.0F;
	float leave = 1000.0F;
	for (int axis = 0; axis < 3; axis++)
	{
		if (fabsf(back[axis]) < 0.00001F)
		{
			if (fabsf(origin[axis]) > 1.0F)
			{
				return false;
			}
			continue;
		}
		const float a = (1.0F - origin[axis]) / back[axis];
		const float b = (-1.0F - origin[axis]) / back[axis];
		enter = max(enter, min(a, b));
		leave = min(leave, max(a, b));
	}
	if (enter > leave)
	{
		return false;
	}

	// From the sharp cube, step inwards to the rounded one
	const float core = 1.0F - CUBE_ROUND;
	point = origin + back * leave;
	for (int step = 0; step < 12; step++)
	{
		Vector3 offset;
		for (int axis = 0; axis < 3; axis++)
		{
			offset[axis] = point[axis] - min(max(point[axis], -core), core);
		}
		const float length = offset.Length();
		if (length - CUBE_ROUND < 0.01F)
		{
			normal = offset * (1.0F / max(length, 0.0001F));
			return true;
		}
		point -= back * (length - CUBE_ROUND);
	}
	return false;
}

// Whether the point lies in the region the mouse is on. A face lights up whole.
bool Is_Hovered(const Vector3 &point, const Vector3 &hover)
{
	if (fabsf(hover.X) + fabsf(hover.Y) + fabsf(hover.Z) < 1.5F)
	{
		return Vector3::Dot_Product(point, hover) >= max(max(fabsf(point.X), fabsf(point.Y)), fabsf(point.Z)) - 0.0001F;
	}
	for (int axis = 0; axis < 3; axis++)
	{
		if ((float)Region_Index(point[axis]) != hover[axis])
		{
			return false;
		}
	}
	return true;
}

Vector3 Shade_Cube(const Vector3 &point, const Vector3 &normal, const Vector3 &back, const Vector3 &light, const Vector3 &half, const Vector3 *hover)
{
	const float facing = max(Vector3::Dot_Product(normal, back), 0.0F);
	float shade = 0.5F + 0.5F * max(Vector3::Dot_Product(normal, light), 0.0F);

	// The outline darkens, so the cube stands out from a light background
	shade *= 0.8F + 0.2F * min(facing * 2.5F, 1.0F);

	float shine = max(Vector3::Dot_Product(normal, half), 0.0F);
	for (int i = 0; i < 5; i++)
	{
		shine *= shine;
	}

	const bool lit = hover != nullptr && Is_Hovered(point, *hover);
	if (lit)
	{
		shade = 0.4F + 0.6F * shade;
	}

	Vector3 color = (lit ? COLOR_CUBE_HOVER : COLOR_CUBE) * shade + Vector3(28.0F, 28.0F, 28.0F) * shine;

	for (int i = 0; i < 6; i++)
	{
		const CubeFace &face = FACES[i];
		if (Vector3::Dot_Product(point, face.normal) < 0.995F)
		{
			continue;
		}

		// A label seen almost edge on is unreadable, so it fades out
		const float fade = min(max(facing * 3.0F - 0.3F, 0.0F), 1.0F);
		const float ink = fade * Sample_Label(Get_Label_Atlas(), i, Vector3::Dot_Product(point, face.right), Vector3::Dot_Product(point, face.up));
		return color * (1.0F - ink) + (lit ? COLOR_LABEL_HOVER : COLOR_LABEL) * ink;
	}
	return color;
}

void Paint_Cube(const CubeView &view, const Vector3 *hover, std::vector<DWORD> &pixels)
{
	// The light stays at the upper left of the view
	Vector3 light = view.right * -0.35F + view.up * 0.6F + view.back * 0.72F;
	light.Normalize();
	Vector3 half = light + view.back;
	half.Normalize();

	const float opacity = (hover != nullptr) ? 1.0F : CUBE_OPACITY;
	const float middle = (float)CUBE_PICTURE * 0.5F;
	pixels.assign(CUBE_PICTURE * CUBE_PICTURE, 0);
	for (int y = 0; y < CUBE_PICTURE; y++)
	{
		for (int x = 0; x < CUBE_PICTURE; x++)
		{
			Vector3 sum(0.0F, 0.0F, 0.0F);
			int hits = 0;
			for (int sample = 0; sample < CUBE_SAMPLES * CUBE_SAMPLES; sample++)
			{
				const float sx = (float)x + ((float)(sample % CUBE_SAMPLES) + 0.5F) / (float)CUBE_SAMPLES;
				const float sy = (float)y + ((float)(sample / CUBE_SAMPLES) + 0.5F) / (float)CUBE_SAMPLES;
				const Vector3 origin = view.right * ((sx - middle) / CUBE_HALF) + view.up * ((middle - sy) / CUBE_HALF);
				Vector3 point;
				Vector3 normal;
				if (Trace_Cube(origin, view.back, point, normal))
				{
					sum += Shade_Cube(point, normal, view.back, light, half, hover);
					hits++;
				}
			}
			if (hits > 0)
			{
				pixels[y * CUBE_PICTURE + x] = Pack_Color(sum * (1.0F / (float)hits), opacity * (float)hits / (float)(CUBE_SAMPLES * CUBE_SAMPLES));
			}
		}
	}
}

std::string Format_Count(int value)
{
	char digits[16];
	const int length = ::sprintf(digits, "%d", value);

	// Thousands separators
	char grouped[24];
	int written = 0;
	for (int i = 0; i < length; i++)
	{
		if (i > 0 && ((length - i) % 3) == 0)
		{
			grouped[written++] = ',';
		}
		grouped[written++] = digits[i];
	}
	grouped[written] = '\0';
	return grouped;
}

bool s_StatsLoaded = false;
bool s_StatsVisible = false;

// The cube is painted again only when it turns or the hovered region changes
struct CubeCache
{
	Vector3				right;
	Vector3				up;
	Vector3				hover;
	std::vector<DWORD>	pixels;
};

CubeCache s_Cube;

struct StatsCache
{
	std::string				name;
	ViewportStats::Counts	shown;
	ViewportStats::Counts	total;
	int						width;
	int						height;
	std::vector<DWORD>		pixels;
};

StatsCache s_Stats;

void Add_Text(std::vector<TextItem> &items, const std::string &text, int left, int top, int width, UINT format, const Vector3 &color)
{
	TextItem item;
	item.text = text;
	item.format = format;
	item.color = color;
	::SetRect(&item.rect, left, top, left + width, top + STATS_LINE_HEIGHT);
	items.push_back(item);
}

// A rounded panel with the counts, and with the name and the totals when only some meshes are counted
void Paint_Stats(StatsCache &stats)
{
	const bool has_name = !stats.name.empty();
	const bool has_total = stats.shown.polys != stats.total.polys || stats.shown.verts != stats.total.verts;
	const std::string labels[2] = { "Polys", "Verts" };
	const std::string values[2] = { Format_Count(stats.shown.polys), Format_Count(stats.shown.verts) };
	std::string totals[2];
	if (has_total)
	{
		totals[0] = " / " + Format_Count(stats.total.polys);
		totals[1] = " / " + Format_Count(stats.total.verts);
	}

	int label_width = 0;
	int value_width = 0;
	int total_width = 0;
	for (int i = 0; i < 2; i++)
	{
		label_width = max(label_width, Get_Text_Width(labels[i], STATS_FONT) + STATS_COLUMN_GAP);
		value_width = max(value_width, Get_Text_Width(values[i], STATS_FONT));
		total_width = max(total_width, Get_Text_Width(totals[i], STATS_FONT));
	}
	const int name_width = Get_Text_Width(stats.name, STATS_FONT);

	stats.width = max(label_width + value_width + total_width, name_width) + STATS_PAD_X * 2;
	stats.height = STATS_LINE_HEIGHT * (has_name ? 3 : 2) + STATS_PAD_Y * 2;

	std::vector<TextItem> items;
	int top = STATS_PAD_Y;
	if (has_name)
	{
		Add_Text(items, stats.name, STATS_PAD_X, top, name_width, DT_LEFT, COLOR_STATS_NAME);
		top += STATS_LINE_HEIGHT;
	}
	for (int i = 0; i < 2; i++)
	{
		const int value_left = STATS_PAD_X + label_width;
		Add_Text(items, labels[i], STATS_PAD_X, top, label_width, DT_LEFT, COLOR_STATS_LABEL);
		Add_Text(items, values[i], value_left, top, value_width, DT_RIGHT, COLOR_STATS_VALUE);
		Add_Text(items, totals[i], value_left + value_width, top, total_width, DT_LEFT, COLOR_STATS_TOTAL);
		top += STATS_LINE_HEIGHT;
	}

	std::vector<BYTE> coverage;
	stats.pixels.clear();
	if (!Rasterize_Text(stats.width, stats.height, items, STATS_FONT, coverage))
	{
		return;
	}

	const float half_width = (float)stats.width * 0.5F;
	const float half_height = (float)stats.height * 0.5F;
	stats.pixels.resize(stats.width * stats.height);
	for (int y = 0; y < stats.height; y++)
	{
		for (int x = 0; x < stats.width; x++)
		{
			Vector3 text_color = COLOR_STATS_VALUE;
			const POINT place = { x, y };
			for (size_t i = 0; i < items.size(); i++)
			{
				if (::PtInRect(&items[i].rect, place))
				{
					text_color = items[i].color;
					break;
				}
			}

			const float corner_x = max(fabsf((float)x + 0.5F - half_width) - (half_width - STATS_ROUND), 0.0F);
			const float corner_y = max(fabsf((float)y + 0.5F - half_height) - (half_height - STATS_ROUND), 0.0F);
			const float outside = sqrtf(corner_x * corner_x + corner_y * corner_y) - STATS_ROUND;
			const float inside = min(max(0.5F - outside, 0.0F), 1.0F);

			const float ink = (float)coverage[y * stats.width + x] / 255.0F;
			const float panel = STATS_OPACITY * (1.0F - ink);
			const Vector3 color = (text_color * ink + COLOR_STATS_PANEL * panel) * (1.0F / (ink + panel));
			stats.pixels[y * stats.width + x] = Pack_Color(color, (ink + panel) * inside);
		}
	}
}

void Add_Counts(RenderObjClass *obj, ViewportStats::Counts &counts);

// Hidden parts are not drawn, and neither are the boxes a model carries for collision
void Add_Part_Counts(RenderObjClass *part, ViewportStats::Counts &counts)
{
	if (part == nullptr)
	{
		return;
	}
	const int class_id = part->Class_ID();
	if (class_id != RenderObjClass::CLASSID_AABOX && class_id != RenderObjClass::CLASSID_OBBOX && part->Is_Not_Hidden_At_All())
	{
		Add_Counts(part, counts);
	}
	part->Release_Ref();
}

// Get_Num_Polys counts a mesh once per pass, so the numbers of a mesh come from its model
void Add_Counts(RenderObjClass *obj, ViewportStats::Counts &counts)
{
	if (obj->Class_ID() == RenderObjClass::CLASSID_MESH)
	{
		MeshModelClass *model = static_cast<MeshClass *>(obj)->Peek_Model();
		if (model != nullptr)
		{
			counts.polys += model->Get_Polygon_Count();
			counts.verts += model->Get_Vertex_Count();
		}
		return;
	}

	if (obj->Class_ID() == RenderObjClass::CLASSID_HLOD)
	{
		// Only the level of detail on display
		HLodClass *hlod = static_cast<HLodClass *>(obj);
		const int level = hlod->Get_LOD_Level();
		for (int i = 0; i < hlod->Get_Lod_Model_Count(level); i++)
		{
			Add_Part_Counts(hlod->Get_Lod_Model(level, i), counts);
		}
		for (int i = 0; i < hlod->Get_Additional_Model_Count(); i++)
		{
			Add_Part_Counts(hlod->Get_Additional_Model(i), counts);
		}
		return;
	}

	const int part_count = obj->Get_Num_Sub_Objects();
	if (part_count == 0)
	{
		counts.polys += obj->Get_Num_Polys();
		return;
	}
	for (int i = 0; i < part_count; i++)
	{
		Add_Part_Counts(obj->Get_Sub_Object(i), counts);
	}
}

// Returns the number of meshes found and writes the short name of the last one
int Add_Named_Counts(RenderObjClass *obj, const std::vector<std::string> &names, ViewportStats::Counts &counts, std::string &found)
{
	if (obj->Class_ID() == RenderObjClass::CLASSID_MESH)
	{
		const char *part_name = BoneView::Get_Part_Name(obj->Get_Name());
		for (size_t i = 0; i < names.size(); i++)
		{
			if (::lstrcmpiA(part_name, names[i].c_str()) == 0)
			{
				Add_Counts(obj, counts);
				found = part_name;
				return 1;
			}
		}
		return 0;
	}

	int total = 0;
	for (int i = 0; i < obj->Get_Num_Sub_Objects(); i++)
	{
		RenderObjClass *part = obj->Get_Sub_Object(i);
		if (part != nullptr)
		{
			total += Add_Named_Counts(part, names, counts, found);
			part->Release_Ref();
		}
	}
	return total;
}

}	// namespace


ViewCubeClass::ViewCubeClass() :
	m_Pressed(false),
	m_Dragging(false),
	m_PressRegion(0.0F, 0.0F, 0.0F),
	m_Snapping(false),
	m_SnapStarted(false),
	m_SnapStartTicks(0),
	m_SnapRegion(0.0F, 0.0F, 0.0F),
	m_SnapFrom(true),
	m_SnapTo(true),
	m_SnapDistance(0.0F)
{
	m_PressPoint.x = 0;
	m_PressPoint.y = 0;
	m_LastPoint.x = 0;
	m_LastPoint.y = 0;
}

Matrix3D ViewCubeClass::Get_Snap_Transform(const Vector3 &region, const Vector3 &center, float distance)
{
	return Build_Snap_Transform(region, center, distance);
}

bool ViewCubeClass::Hit_Test(HWND hwnd, const Matrix3D &camera, POINT point, Vector3 &region) const
{
	CubeView view;
	if (!Get_Cube_View(hwnd, camera, view))
	{
		return false;
	}

	for (int i = 0; i < 6; i++)
	{
		const CubeFace &face = FACES[i];
		if (!Is_Face_Visible(view, face))
		{
			continue;
		}

		// Solve point = centre + a * right + b * up in screen space
		float cx, cy;
		Project(view, face.normal, cx, cy);
		const float rx = CUBE_HALF * Vector3::Dot_Product(face.right, view.right);
		const float ry = -CUBE_HALF * Vector3::Dot_Product(face.right, view.up);
		const float ux = CUBE_HALF * Vector3::Dot_Product(face.up, view.right);
		const float uy = -CUBE_HALF * Vector3::Dot_Product(face.up, view.up);
		const float det = rx * uy - ry * ux;
		if (fabs(det) < 0.001F)
		{
			continue;
		}

		const float dx = (float)point.x - cx;
		const float dy = (float)point.y - cy;
		const float a = (dx * uy - dy * ux) / det;
		const float b = (rx * dy - ry * dx) / det;
		if (fabs(a) > 1.0F || fabs(b) > 1.0F)
		{
			continue;
		}

		region = face.normal + face.right * (float)Region_Index(a) + face.up * (float)Region_Index(b);
		return true;
	}
	return false;
}

bool ViewCubeClass::On_LButton_Down(HWND hwnd, const Matrix3D &camera, POINT point)
{
	m_Pressed = false;
	m_Dragging = false;

	Vector3 region;
	if (!Hit_Test(hwnd, camera, point, region))
	{
		return false;
	}

	m_Pressed = true;
	m_PressPoint = point;
	m_LastPoint = point;
	m_PressRegion = region;
	m_Snapping = false;
	return true;
}

bool ViewCubeClass::On_Mouse_Move(POINT point, int &orbit_dx, int &orbit_dy)
{
	orbit_dx = 0;
	orbit_dy = 0;
	if (!m_Pressed)
	{
		return false;
	}

	// The button went up while another window had the mouse
	if ((::GetKeyState(VK_LBUTTON) & 0x8000) == 0)
	{
		m_Pressed = false;
		m_Dragging = false;
		return false;
	}

	if (!m_Dragging)
	{
		const int move_x = point.x - m_PressPoint.x;
		const int move_y = point.y - m_PressPoint.y;
		if (move_x * move_x + move_y * move_y < DRAG_START_PIXELS * DRAG_START_PIXELS)
		{
			return true;
		}
		m_Dragging = true;
	}

	orbit_dx = (m_LastPoint.x - point.x) * ORBIT_GAIN;
	orbit_dy = (m_LastPoint.y - point.y) * ORBIT_GAIN;
	m_LastPoint = point;
	return true;
}

bool ViewCubeClass::On_LButton_Up()
{
	if (!m_Pressed)
	{
		return false;
	}

	if (!m_Dragging)
	{
		m_SnapRegion = m_PressRegion;
		m_Snapping = true;
		m_SnapStarted = false;
	}
	m_Pressed = false;
	m_Dragging = false;
	return true;
}

bool ViewCubeClass::Update_Snap(const Vector3 &center, const Matrix3D &camera, Matrix3D &transform)
{
	if (!m_Snapping)
	{
		return false;
	}

	const DWORD now = ::GetTickCount();
	if (!m_SnapStarted)
	{
		m_SnapStarted = true;
		m_SnapStartTicks = now;
		m_SnapDistance = (camera.Get_Translation() - center).Length();
		m_SnapFrom = Build_Quaternion(camera);
		m_SnapTo = Build_Quaternion(Build_Snap_Transform(m_SnapRegion, center, m_SnapDistance));

		// Take the short way round
		const float dot = m_SnapFrom.X * m_SnapTo.X + m_SnapFrom.Y * m_SnapTo.Y + m_SnapFrom.Z * m_SnapTo.Z + m_SnapFrom.W * m_SnapTo.W;
		if (dot < 0.0F)
		{
			m_SnapTo.X = -m_SnapTo.X;
			m_SnapTo.Y = -m_SnapTo.Y;
			m_SnapTo.Z = -m_SnapTo.Z;
			m_SnapTo.W = -m_SnapTo.W;
		}
	}

	float t = (float)(now - m_SnapStartTicks) / (float)SNAP_MS;
	if (t >= 1.0F)
	{
		transform = Build_Snap_Transform(m_SnapRegion, center, m_SnapDistance);
		m_Snapping = false;
		return true;
	}

	// Ease in and out
	t = t * t * (3.0F - 2.0F * t);

	Quaternion orientation(true);
	::Slerp(orientation, m_SnapFrom, m_SnapTo, t);
	orientation.Normalize();

	Matrix3D turned(orientation, Vector3(0.0F, 0.0F, 0.0F));
	turned.Set_Translation(center + turned.Get_Z_Vector() * m_SnapDistance);
	transform = turned;
	return true;
}

void ViewCubeClass::Render(HWND hwnd, const Matrix3D &camera)
{
	IDirect3DDevice8 *dev = DX8Wrapper::_Get_D3D_Device8();
	CubeView view;
	if (dev == nullptr || !Get_Cube_View(hwnd, camera, view))
	{
		return;
	}

	// The pressed region stays lit until a drag starts; otherwise the one under the cursor
	Vector3 hover(0.0F, 0.0F, 0.0F);
	bool has_hover = false;
	if (m_Pressed)
	{
		hover = m_PressRegion;
		has_hover = !m_Dragging;
	}
	else if (::GetCapture() == nullptr)
	{
		POINT cursor;
		if (::GetCursorPos(&cursor) && ::WindowFromPoint(cursor) == hwnd)
		{
			::ScreenToClient(hwnd, &cursor);
			has_hover = Hit_Test(hwnd, camera, cursor, hover);
		}
	}

	if (!has_hover)
	{
		hover.Set(0.0F, 0.0F, 0.0F);
	}
	if (s_Cube.pixels.empty() || s_Cube.right != view.right || s_Cube.up != view.up || s_Cube.hover != hover)
	{
		Paint_Cube(view, has_hover ? &hover : nullptr, s_Cube.pixels);
		s_Cube.right = view.right;
		s_Cube.up = view.up;
		s_Cube.hover = hover;
	}

	const float half = (float)CUBE_PICTURE * 0.5F;
	Draw_Picture(dev, view.cx - half, view.cy - half, CUBE_PICTURE, CUBE_PICTURE, s_Cube.pixels);
}


bool ViewportStats::Is_Visible()
{
	if (!s_StatsLoaded)
	{
		s_StatsLoaded = true;
		s_StatsVisible = (::AfxGetApp()->GetProfileInt("Config", "ShowStats", 0) != 0);
	}
	return s_StatsVisible;
}

void ViewportStats::Toggle()
{
	s_StatsVisible = !Is_Visible();
	::AfxGetApp()->WriteProfileInt("Config", "ShowStats", s_StatsVisible ? 1 : 0);
}

bool ViewportStats::Is_Toggle_Key(const MSG *msg)
{
	if (msg == nullptr || msg->message != WM_KEYDOWN)
	{
		return false;
	}
	if (msg->wParam != '7' && msg->wParam != VK_NUMPAD7)
	{
		return false;
	}
	if ((msg->lParam & (1 << 30)) != 0)
	{
		return false;
	}
	if ((::GetKeyState(VK_CONTROL) & 0x8000) || (::GetKeyState(VK_SHIFT) & 0x8000) || (::GetKeyState(VK_MENU) & 0x8000))
	{
		return false;
	}

	// A 7 typed into an edit box is text
	char class_name[32];
	HWND focus = ::GetFocus();
	if (focus != nullptr && ::GetClassNameA(focus, class_name, sizeof(class_name)) > 0)
	{
		if (::_stricmp(class_name, "Edit") == 0 || ::_strnicmp(class_name, "RichEdit", 8) == 0)
		{
			return false;
		}
	}
	return true;
}

ViewportStats::Counts ViewportStats::Count(RenderObjClass *obj)
{
	Counts counts = { 0, 0 };
	if (obj != nullptr)
	{
		Add_Counts(obj, counts);
	}
	return counts;
}

ViewportStats::Counts ViewportStats::Count_Selection(RenderObjClass *obj, const std::vector<std::string> &names, std::string &label)
{
	label.clear();
	if (obj != nullptr && !names.empty())
	{
		Counts counts = { 0, 0 };
		const int found = Add_Named_Counts(obj, names, counts, label);
		if (found > 1)
		{
			label = Format_Count(found) + " meshes";
		}
		if (found > 0)
		{
			return counts;
		}
	}
	return Count(obj);
}

void ViewportStats::Render(RenderObjClass *obj, const std::vector<std::string> &names)
{
	IDirect3DDevice8 *dev = DX8Wrapper::_Get_D3D_Device8();
	if (dev == nullptr)
	{
		return;
	}

	std::string label;
	const Counts shown = Count_Selection(obj, names, label);
	const Counts total = Count(obj);
	if (s_Stats.pixels.empty() || s_Stats.name != label ||
		s_Stats.shown.polys != shown.polys || s_Stats.shown.verts != shown.verts ||
		s_Stats.total.polys != total.polys || s_Stats.total.verts != total.verts)
	{
		s_Stats.name = label;
		s_Stats.shown = shown;
		s_Stats.total = total;
		Paint_Stats(s_Stats);
	}

	if (!s_Stats.pixels.empty())
	{
		Draw_Picture(dev, STATS_LEFT, STATS_TOP, s_Stats.width, s_Stats.height, s_Stats.pixels);
	}
}
