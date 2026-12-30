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

// 2D overlays shared by the main viewport and the Material Viewer preview

#pragma once

#include "WWMath/vector3.h"
#include "WWMath/matrix3d.h"
#include "WWMath/quat.h"
#include "WW3D2/dx8wrapper.h"

#include <string>
#include <vector>

class RenderObjClass;

// The device states the wrapper's cache does not put back by itself
struct OverlayStates
{
	enum { RENDER_STATE_COUNT = 12, STAGE_STATE_COUNT = 6 };

	DWORD					render[RENDER_STATE_COUNT];
	DWORD					stage[STAGE_STATE_COUNT];
	DWORD					min_filter;
	DWORD					mag_filter;
	DWORD					mip_filter;
	DWORD					fvf;
	IDirect3DBaseTexture8	*texture;
};

// Sets up alpha blended drawing without depth, for vertices in pixels. End_Overlay puts the states back.
void Begin_Overlay(IDirect3DDevice8 *dev, OverlayStates &saved);
void End_Overlay(IDirect3DDevice8 *dev, OverlayStates &saved);

// Vertex colour alone, or vertex colour with the texture's alpha as coverage
void Set_Overlay_Texture(IDirect3DDevice8 *dev, IDirect3DTexture8 *texture);

// Colour channels run from 0 to 255 and are clamped, alpha runs from 0 to 1
DWORD Pack_Color(const Vector3 &color, float alpha = 1.0F);

// Made per frame, so nothing has to survive a device reset. The caller releases it.
IDirect3DTexture8 *Create_Overlay_Texture(IDirect3DDevice8 *dev, int width, int height, const DWORD *pixels);

// D3D9 moved the filter states to the sampler and split the FVF from the vertex shader
#define VIEW_GET_FILTER(dev, state, out)		(dev)->GetSamplerState (0, D3DSAMP_##state, out)
#define VIEW_SET_FILTER(dev, state, value)	(dev)->SetSamplerState (0, D3DSAMP_##state, value)
#define VIEW_GET_FVF(dev, out)					(dev)->GetFVF (out)

// 3ds Max style cube at the top right of a viewport. A click on a face, edge or
// corner turns the camera to that side, and a drag on the cube orbits.
class ViewCubeClass
{
public:
	ViewCubeClass();

	// Draws inside the render bracket, after the scene. Highlights the region under the cursor.
	void Render(HWND hwnd, const Matrix3D &camera);

	// Mouse events in client coordinates. Each returns true when the cube took the event.
	bool On_LButton_Down(HWND hwnd, const Matrix3D &camera, POINT point);
	bool On_Mouse_Move(POINT point, int &orbit_dx, int &orbit_dy);
	bool On_LButton_Up();

	// Steps a running turn about center and writes the new camera transform. Returns false when idle.
	bool Update_Snap(const Vector3 &center, const Matrix3D &camera, Matrix3D &transform);

	// Camera transform a click on region ends at. region is the sum of the face normals it touches.
	static Matrix3D Get_Snap_Transform(const Vector3 &region, const Vector3 &center, float distance);

private:
	// region gets the sum of the face normals the point touches
	bool Hit_Test(HWND hwnd, const Matrix3D &camera, POINT point, Vector3 &region) const;

	bool		m_Pressed;
	bool		m_Dragging;
	POINT		m_PressPoint;
	POINT		m_LastPoint;
	Vector3		m_PressRegion;

	bool		m_Snapping;
	bool		m_SnapStarted;
	DWORD		m_SnapStartTicks;
	Vector3		m_SnapRegion;
	Quaternion	m_SnapFrom;
	Quaternion	m_SnapTo;
	float		m_SnapDistance;
};

// Poly and vertex totals at the top left of a viewport, toggled with the 7 key
namespace ViewportStats
{
	bool Is_Visible();
	void Toggle();

	// A plain 7 press, without modifiers or auto-repeat, while no edit box has the focus
	bool Is_Toggle_Key(const MSG *msg);

	struct Counts
	{
		int	polys;
		int	verts;
	};

	// The visible meshes of obj, each polygon once however many passes draw it
	Counts Count(RenderObjClass *obj);

	// The meshes with these names, or all of obj when it has none of them. Names carry no "OBJECT." prefix.
	// label gets the mesh's name or the number of meshes, and stays empty for all of obj.
	Counts Count_Selection(RenderObjClass *obj, const std::vector<std::string> &names, std::string &label);

	// Draws inside the render bracket, after the scene. names are the selected meshes.
	void Render(RenderObjClass *obj, const std::vector<std::string> &names);
}
