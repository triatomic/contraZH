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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: W3DInGameUI.cpp //////////////////////////////////////////////////////////////////////////
// Author: Colin Day, April 2001
// Desct:	 In game user interface implementation for W3D
///////////////////////////////////////////////////////////////////////////////////////////////////

#include <stdlib.h>

#include "Common/GlobalData.h"
#include "Common/OptionPreferences.h"
#include "Common/ThingTemplate.h"
#include "Common/ThingFactory.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameClient/Drawable.h"
#include "GameClient/GadgetListBox.h"
#include "GameClient/GameClient.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GadgetSlider.h"
#include "GameClient/ControlBar.h"
#include "W3DDevice/GameClient/W3DAssetManager.h"
#include "W3DDevice/GameClient/W3DGUICallbacks.h"
#include "W3DDevice/GameClient/W3DInGameUI.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "W3DDevice/GameClient/W3DScene.h"
#include "W3DDevice/Common/W3DConvert.h"
#include "WW3D2/ww3d.h"
#include "WW3D2/Renderer.h"
#include "WW3D2/hanim.h"
#include "WW3D2/segline.h"
#include "Common/FileSystem.h"
#include "W3DDevice/GameClient/HeightMap.h"
#include "WW3D2/rinfo.h"
#include "WW3D2/dx8indexbuffer.h"
#include "WW3D2/dx8vertexbuffer.h"
#include "WW3D2/dx8fvf.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/vertmaterial.h"

#if defined(GENONLINE)
#include "../GenOnlineInit.h"


#endif
#include "Common/UnitTimings.h" //Contains the DO_UNIT_TIMINGS define jba.



#ifdef RTS_DEBUG
#include "W3DDevice/GameClient/HeightMap.h"
#include "WW3D2/dx8indexbuffer.h"
#include "WW3D2/dx8vertexbuffer.h"
#include "WW3D2/vertmaterial.h"
class DebugHintObject : public RenderObjClass
{

public:

	DebugHintObject();
	DebugHintObject(const DebugHintObject & src);
	DebugHintObject & operator = (const DebugHintObject &);
	~DebugHintObject();

	virtual RenderObjClass *	Clone() const;
	virtual int						Class_ID() const;
	virtual void					Render(RenderInfoClass & rinfo);
	virtual Bool					Cast_Ray(RayCollisionTestClass & raytest);

	virtual void					Get_Obj_Space_Bounding_Sphere(SphereClass & sphere) const;
  virtual void					Get_Obj_Space_Bounding_Box(AABoxClass & aabox) const;

	int updateBlock();
	void freeMapResources();
	void setLocAndColorAndSize(const Coord3D *loc, Int argb, Int size);

protected:

	Coord3D m_myLoc;
	Int m_myColor;	// argb
	Int m_mySize;

	DX8IndexBufferClass				*m_indexBuffer;
	ShaderClass								m_shaderClass; //shader or rendering state for heightmap
	VertexMaterialClass	  	  *m_vertexMaterialClass;
	DX8VertexBufferClass			*m_vertexBufferTile;	//First vertex buffer.

	void initData();
};

// Texturing, no zbuffer, disabled zbuffer write, primary gradient, alpha blending
#define SC_ALPHA ( SHADE_CNST(ShaderClass::PASS_ALWAYS, ShaderClass::DEPTH_WRITE_DISABLE, ShaderClass::COLOR_WRITE_ENABLE, ShaderClass::SRCBLEND_SRC_ALPHA, \
	ShaderClass::DSTBLEND_ONE_MINUS_SRC_ALPHA, ShaderClass::FOG_DISABLE, ShaderClass::GRADIENT_MODULATE, ShaderClass::SECONDARY_GRADIENT_DISABLE, ShaderClass::TEXTURING_ENABLE, \
	ShaderClass::ALPHATEST_DISABLE, ShaderClass::CULL_MODE_ENABLE, \
	ShaderClass::DETAILCOLOR_DISABLE, ShaderClass::DETAILALPHA_DISABLE) )


DebugHintObject::~DebugHintObject()
{
	freeMapResources();
}

DebugHintObject::DebugHintObject() :
	m_indexBuffer(nullptr),
	m_vertexMaterialClass(nullptr),
	m_vertexBufferTile(nullptr),
	m_myColor(0),
	m_mySize(0)
{
	initData();
}

Bool DebugHintObject::Cast_Ray(RayCollisionTestClass & raytest)
{
	return false;
}

DebugHintObject::DebugHintObject(const DebugHintObject & src)
{
	*this = src;
}

DebugHintObject & DebugHintObject::operator = (const DebugHintObject & that)
{
	DEBUG_CRASH(("oops"));
	return *this;
}

void DebugHintObject::Get_Obj_Space_Bounding_Sphere(SphereClass & sphere) const
{
	Vector3	ObjSpaceCenter((float)1000*0.5f,(float)1000*0.5f,(float)0);
	float length = ObjSpaceCenter.Length();
	sphere.Init(ObjSpaceCenter, length);
}

void DebugHintObject::Get_Obj_Space_Bounding_Box(AABoxClass & box) const
{
	Vector3	minPt(0,0,0);
	Vector3	maxPt((float)1000,(float)1000,(float)1000);
	box.Init(minPt,maxPt);
}

Int DebugHintObject::Class_ID() const
{
	return RenderObjClass::CLASSID_UNKNOWN;
}

RenderObjClass * DebugHintObject::Clone() const
{
	DEBUG_CRASH(("oops"));
	return NEW DebugHintObject(*this);
}


void DebugHintObject::freeMapResources()
{
	REF_PTR_RELEASE(m_indexBuffer);
	REF_PTR_RELEASE(m_vertexBufferTile);
	REF_PTR_RELEASE(m_vertexMaterialClass);
}

//Allocate a heightmap of x by y vertices.
//data must be an array matching this size.
void DebugHintObject::initData()
{
	freeMapResources();	//free old data and ib/vb

	m_indexBuffer = NEW_REF(DX8IndexBufferClass,(3));

	// Fill up the IB
	{
		DX8IndexBufferClass::WriteLockClass lockIdxBuffer(m_indexBuffer);
		UnsignedShort *ib=lockIdxBuffer.Get_Index_Array();
		ib[0]=0;
		ib[1]=1;
		ib[2]=2;
	}

	m_vertexBufferTile = NEW_REF(DX8VertexBufferClass,(DX8_FVF_XYZDUV1,3,DX8VertexBufferClass::USAGE_DEFAULT));

	//go with a preset material for now.
	m_vertexMaterialClass = VertexMaterialClass::Get_Preset(VertexMaterialClass::PRELIT_DIFFUSE);

	//use a multi-texture shader: (text1*diffuse)*text2.
	m_shaderClass = ShaderClass(SC_ALPHA);
}

void DebugHintObject::setLocAndColorAndSize(const Coord3D *loc, Int argb, Int size)
{
	m_myLoc = *loc;
	m_myColor = argb;
	m_mySize = size;

	if (m_myLoc.z < 0 && TheTerrainRenderObject)
	{
		m_myLoc.z = TheTerrainRenderObject->getHeightMapHeight(m_myLoc.x, m_myLoc.y, nullptr);
	}

	if (m_vertexBufferTile)
	{
		DX8VertexBufferClass::WriteLockClass lockVtxBuffer(m_vertexBufferTile);
		VertexFormatXYZDUV1 *vb = (VertexFormatXYZDUV1*)lockVtxBuffer.Get_Vertex_Array();

		Real x1 = m_mySize * 0.866;	// cos(30)
		Real y1 = m_mySize * 0.5;		// sin(30)

		// note, pts must go in a counterclockwise order!
		vb[0].x = 0;
		vb[0].y = m_mySize;
		vb[0].z = 0;
		vb[0].diffuse = m_myColor;
		vb[0].u1 = 0;
		vb[0].v1 = 0;

		vb[1].x = -x1;
		vb[1].y = -y1;
		vb[1].z = 0;
		vb[1].diffuse = m_myColor;
		vb[1].u1 = 0;
		vb[1].v1 = 0;

		vb[2].x = x1;
		vb[2].y = -y1;
		vb[2].z = 0;
		vb[2].diffuse = m_myColor;
		vb[2].u1 = 0;
		vb[2].v1 = 0;
	}
}

void DebugHintObject::Render(RenderInfoClass & rinfo)
{
	SphereClass bounds(Vector3(m_myLoc.x, m_myLoc.y, m_myLoc.z), m_mySize);
	if (!rinfo.Camera.Cull_Sphere(bounds))
	{
		DX8Wrapper::Set_Material(m_vertexMaterialClass);
		DX8Wrapper::Set_Shader(m_shaderClass);
		DX8Wrapper::Set_Texture(0, nullptr);
		DX8Wrapper::Set_Index_Buffer(m_indexBuffer,0);
		DX8Wrapper::Set_Vertex_Buffer(m_vertexBufferTile);

		Matrix3D tm = Transform;
		Vector3 vec(m_myLoc.x, m_myLoc.y, m_myLoc.z);
		tm.Set_Translation(vec);
		Renderer::Set_Transform(RenderTransform_World, tm);

		DX8Wrapper::Draw_Triangles(	0, 1, 0, 3);
	}
}
#endif // RTS_DEBUG


///////////////////////////////////////////////////////////////////////////////////////////////////
// DEFINITIONS
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
class CaptureGroundHint : public RenderObjClass
{
public:
	CaptureGroundHint() : m_quadCount(0), m_bounds(Vector3(0, 0, 0), Vector3(1, 1, 1))
	{
		Set_Hidden(1);
	}
	virtual RenderObjClass *Clone() const override { return NEW CaptureGroundHint(*this); }
	virtual Int Class_ID() const override { return CLASSID_UNKNOWN; }
	virtual Int Get_Sort_Level() const override { return 1; }
	virtual void Get_Obj_Space_Bounding_Sphere(SphereClass &sphere) const override
	{
		sphere = SphereClass(m_bounds.Center, m_bounds.Extent.Length());
	}
	virtual void Get_Obj_Space_Bounding_Box(AABoxClass &box) const override { box = m_bounds; }
	void setHint(const Coord3D &position, Real halfWidth, Real opacity)
	{
		Matrix3D transform;
		const PathfindLayerEnum layer = TheTerrainLogic->alignOnTerrain(0, position, true, transform);
		m_quadCount = 0;

		const UnsignedInt color = ((UnsignedInt)(opacity * 224) << 24) | 0x00FFFFFF;
		WorldHeightMap *map = TheTerrainRenderObject ? TheTerrainRenderObject->getMap() : nullptr;
		if (!map || halfWidth <= 0)
		{
			return;
		}
		const Int border = map->getBorderSizeInline();
		const Int firstX = REAL_TO_INT_FLOOR((position.x - halfWidth) / MAP_XY_FACTOR);
		const Int firstY = REAL_TO_INT_FLOOR((position.y - halfWidth) / MAP_XY_FACTOR);
		const Int lastX = REAL_TO_INT_CEIL((position.x + halfWidth) / MAP_XY_FACTOR);
		const Int lastY = REAL_TO_INT_CEIL((position.y + halfWidth) / MAP_XY_FACTOR);
		for (Int y = firstY; y < lastY; ++y)
		{
			for (Int x = firstX; x < lastX; ++x)
			{
				Vector3 corners[] = {Vector3(x * MAP_XY_FACTOR, y * MAP_XY_FACTOR, 0),
					Vector3((x + 1) * MAP_XY_FACTOR, y * MAP_XY_FACTOR, 0),
					Vector3((x + 1) * MAP_XY_FACTOR, (y + 1) * MAP_XY_FACTOR, 0),
					Vector3(x * MAP_XY_FACTOR, (y + 1) * MAP_XY_FACTOR, 0)};
				for (Int i = 0; i < 4; ++i)
				{
					Vector3 &point = corners[i];
					point.Z = TheTerrainLogic->getLayerHeight(point.X, point.Y, layer);
					Real waterZ;
					if (layer == LAYER_GROUND && TheTerrainLogic->isUnderwater(point.X, point.Y, &waterZ))
					{
						point.Z = waterZ;
					}
					point -= Vector3(position.x, position.y, position.z);
					point.Z += 1.25f;
				}
				const Int col = x + border, row = y + border;
                if (col < 0 || row < 0 || col >= map->getXExtent() - 1 || row >= map->getYExtent() - 1)
                    continue;
                const Bool flip = map->getFlipState(col, row);
				addTriangle(corners[0], corners[1], corners[flip ? 3 : 2], halfWidth, color);
				addTriangle(corners[flip ? 1 : 0], corners[2], corners[3], halfWidth, color);
			}
		}
		if (!m_quadCount)
            return;
        Vector3 lo(FLT_MAX, FLT_MAX, FLT_MAX), hi(-FLT_MAX, -FLT_MAX, -FLT_MAX);
		for (Int i = 0; i < m_quadCount * 4; ++i)
		{
			lo.Update_Min(m_points[i]);
			hi.Update_Max(m_points[i]);
		}
		m_bounds.Init(lo, hi);
		Set_Position(Vector3(position.x, position.y, position.z));
		Invalidate_Cached_Bounding_Volumes();
	}
	virtual void Render(RenderInfoClass &rinfo) override
	{
		if (!Is_Not_Hidden_At_All() || m_quadCount == 0)
		{
			return;
		}
		if (WW3D::Are_Static_Sort_Lists_Enabled())
		{
			WW3D::Add_To_Static_Sort_List(this, Get_Sort_Level());
			return;
		}
		// Ground markers share the scene depth buffer so models can occlude them.
		ShaderClass shader = ShaderClass::_PresetAlphaShader;
		shader.Set_Depth_Compare(ShaderClass::PASS_LEQUAL);
		shader.Set_Depth_Mask(ShaderClass::DEPTH_WRITE_DISABLE);
		shader.Set_Cull_Mode(ShaderClass::CULL_MODE_DISABLE);
		DX8Wrapper::Set_Shader(shader);
		TextureClass *texture = WW3DAssetManager::Get_Instance()->Get_Texture("scccaptureflag680000.tga");
		DX8Wrapper::Set_Texture(0, texture);
		VertexMaterialClass *material = VertexMaterialClass::Get_Preset(VertexMaterialClass::PRELIT_DIFFUSE);
		DX8Wrapper::Set_Material(material);
		REF_PTR_RELEASE(material);
		DX8Wrapper::Set_Transform(D3DTS_WORLD, Transform);

		DynamicVBAccessClass vertices(BUFFER_TYPE_DYNAMIC_DX8, dynamic_fvf_type, m_quadCount * 4);
		{
			DynamicVBAccessClass::WriteLockClass lock(&vertices);
			const FVFInfoClass &format = vertices.FVF_Info();
			unsigned char *vertex = (unsigned char*)lock.Get_Formatted_Vertex_Array();
			for (Int i = 0; i < m_quadCount * 4; ++i)
			{
				*(Vector3*)(vertex + format.Get_Location_Offset()) = m_points[i];
				*(UnsignedInt*)(vertex + format.Get_Diffuse_Offset()) = m_colors[i / 4];
				*(Vector2*)(vertex + format.Get_Tex_Offset(0)) = m_uv[i];
				vertex += format.Get_FVF_Size();
			}
		}
		DynamicIBAccessClass indices(BUFFER_TYPE_DYNAMIC_DX8, m_quadCount * 6);
		{
			DynamicIBAccessClass::WriteLockClass lock(&indices);
			UnsignedShort *index = lock.Get_Index_Array();
			for (Int quad = 0; quad < m_quadCount; ++quad)
			{
				const UnsignedShort base = (UnsignedShort)(quad * 4);
				*index++ = base;
				*index++ = base + 1;
				*index++ = base + 2;
				*index++ = base;
				*index++ = base + 2;
				*index++ = base + 3;
			}
		}
		DX8Wrapper::Set_Vertex_Buffer(vertices);
		DX8Wrapper::Set_Index_Buffer(indices, 0);
		if (texture)
		{
			DX8Wrapper::Apply_Render_State_Changes();
			TextureFilterClass filter = texture->Get_Filter();
			filter.Set_Min_Filter(TextureFilterClass::FILTER_TYPE_NONE);
			filter.Set_Mag_Filter(TextureFilterClass::FILTER_TYPE_NONE);
			filter.Set_Mip_Mapping(TextureFilterClass::FILTER_TYPE_NONE);
			filter.Apply(0);
		}
		DX8Wrapper::Draw_Triangles(0, m_quadCount * 2, 0, m_quadCount * 4);
		if (texture)
		{
			// Restore sampling without changing the shared cursor texture.
			texture->Get_Filter().Apply(0);
		}
		REF_PTR_RELEASE(texture);
	}

private:
	void addTriangle(const Vector3 &a, const Vector3 &b, const Vector3 &c, Real halfWidth, UnsignedInt color)
	{
		Vector3 polygon[8] = {a, b, c};
		Int count = 3;
		for (Int edge = 0; edge < 4 && count; ++edge)
		{
			Vector3 clipped[8];
			Int nextCount = 0;
			const Real sign = (edge % 2) ? -1.0f : 1.0f;
			for (Int i = 0; i < count; ++i)
			{
				const Vector3 &current = polygon[i];
				const Vector3 &previous = polygon[(i + count - 1) % count];
				const Real d = halfWidth - sign * (edge < 2 ? current.X : current.Y);
				const Real prevD = halfWidth - sign * (edge < 2 ? previous.X : previous.Y);
				if ((d >= 0) != (prevD >= 0))
				{
					clipped[nextCount++] = previous + (current - previous) * (prevD / (prevD - d));
				}
				if (d >= 0)
				{
					clipped[nextCount++] = current;
				}
			}
			count = nextCount;
			for (Int i = 0; i < count; ++i)
			{
				polygon[i] = clipped[i];
			}
		}
		for (Int i = 1; i + 1 < count && m_quadCount < MAX_QUADS; ++i)
		{
			const Vector3 points[] = {polygon[0], polygon[i], polygon[i + 1], polygon[i + 1]};
			m_colors[m_quadCount] = color;
			for (Int corner = 0; corner < 4; ++corner)
			{
				const Int index = m_quadCount * 4 + corner;
				m_points[index] = points[corner];
				m_uv[index].Set(0.5f + points[corner].X * (0.5f / halfWidth),
					0.5f - points[corner].Y * (0.5f / halfWidth));
			}
			++m_quadCount;
		}
	}

	enum { MAX_QUADS = 64 };
	Vector3 m_points[MAX_QUADS * 4];
	Vector2 m_uv[MAX_QUADS * 4];
	UnsignedInt m_colors[MAX_QUADS];
	Int m_quadCount;
	AABoxClass m_bounds;
};

// Each marker supplies its own opacity without changing shared model materials.
class FadingOrderHint : public RenderObjClass
{
public:
    explicit FadingOrderHint(RenderObjClass *model) : m_model(model), m_opacity(1.0f)
    {
        m_model->Add_Ref();
    }
    virtual ~FadingOrderHint() override { REF_PTR_RELEASE(m_model); }
    virtual RenderObjClass *Clone() const override
    {
        RenderObjClass *model = m_model->Clone();
        FadingOrderHint *copy = NEW FadingOrderHint(model);
        model->Release_Ref();
        return copy;
    }
    virtual void Get_Obj_Space_Bounding_Sphere(SphereClass &sphere) const override
    {
        m_model->Get_Obj_Space_Bounding_Sphere(sphere);
    }
    virtual void Get_Obj_Space_Bounding_Box(AABoxClass &box) const override
    {
        m_model->Get_Obj_Space_Bounding_Box(box);
    }
    void updateVisual(HAnimClass *animation, Real age)
    {
        m_opacity = OrderFeedback::clickOpacity(age);
        if (animation)
        {
            m_model->Set_Animation(animation, 6.0f, ANIM_MODE_MANUAL);
        }
    }
    virtual void Render(RenderInfoClass &info) override
    {
        const Real previousAlpha = info.alphaOverride;
        info.alphaOverride *= m_opacity;
        m_model->Set_Transform(Get_Transform());
        m_model->Render(info);
        info.alphaOverride = previousAlpha;
    }
private:
    RenderObjClass *m_model;
    Real m_opacity;
};

W3DInGameUI::W3DInGameUI()
{
	m_buildingPlacementAnchor = nullptr;
	m_buildingPlacementArrow = nullptr;
	m_facingDragAnchor = nullptr;
	m_facingDragArrow = nullptr;

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
W3DInGameUI::~W3DInGameUI()
{
    removeOrderArt();
    if (m_orderMarker)
    {
        m_orderMarker->Remove();
        REF_PTR_RELEASE(m_orderMarker);
    }
	REF_PTR_RELEASE( m_buildingPlacementAnchor );
	REF_PTR_RELEASE( m_buildingPlacementArrow );
	REF_PTR_RELEASE( m_facingDragAnchor );
	REF_PTR_RELEASE( m_facingDragArrow );

}

// loadText ===================================================================
/** Load text from the file */
//=============================================================================
static void loadText( char *filename, GameWindow *listboxText )
{
	if (!listboxText)
		return;
	GadgetListBoxReset(listboxText);

	FILE *fp;

	// open the file
	fp = fopen( filename, "r" );
	if( fp == nullptr )
		return;

	char buffer[ 1024 ];
	UnicodeString line;
	Color color = GameMakeColor(255, 255, 255, 255);
	while( fgets( buffer, 1024, fp ) != nullptr )
	{
		line.translate(buffer);
		line.trim();
		if (line.isEmpty())
			line = L" ";
		GadgetListBoxAddEntryText(listboxText, line, color, -1, -1);
	}

	// close the file
	fclose( fp );

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DInGameUI::init()
{

	// extending functionality
	InGameUI::init();
	// for the beta, they didn't want the help menu showing up, but I left this as a bock
	// comment because we'll probably want to add this back in.
/*
		// create the MOTD
		GameWindow *motd = TheWindowManager->winCreateFromScript( "MOTD.wnd" );
		if( motd )
		{
			NameKeyType listboxTextID = TheNameKeyGenerator->nameToKey( "MOTD.wnd:ListboxMOTD" );
			GameWindow *listboxText = TheWindowManager->winGetWindowFromId(motd, listboxTextID);

			loadText( "HelpScreen.txt", listboxText );

			// hide it for now
			motd->winHide( TRUE );

		}
*/

}

//-------------------------------------------------------------------------------------------------
/** Update in game UI */
//-------------------------------------------------------------------------------------------------
void W3DInGameUI::update()
{

	// call base
	InGameUI::update();

}

//-------------------------------------------------------------------------------------------------
/** Reset the in game ui */
//-------------------------------------------------------------------------------------------------
void W3DInGameUI::reset()
{
    removeOrderArt();
    if (m_orderMarker)
    {
        m_orderMarker->Remove();
    }

	// call base
	InGameUI::reset();

}

//-------------------------------------------------------------------------------------------------
/** Draw member for the W3D implementation of the game user interface */
//-------------------------------------------------------------------------------------------------
void W3DInGameUI::draw()
{
	PROFILER_SECTION_NAME("W3DInGameUI::draw");
	TheDisplay->beginBatch();
	preDraw();

	// draw selection region if drag selecting
	if( m_isDragSelecting )
		drawSelectionRegion();

	if( TheGlobalData->m_actionLineMode != ActionLineMode_Off )
	{
		drawActionLines();
	}

	// for each view draw hints
	/// @todo should the UI be iterating through views like this?
	if( TheDisplay )
	{
		View *view;

		for( view = TheDisplay->getFirstView();
				 view;
				 view = TheDisplay->getNextView( view ) )
		{

			// draw move hints
			drawMoveHints( view );

			// draw attack hints
			drawAttackHints( view );

			// draw placement angle selection if needed
			drawPlaceAngle( view );

		}

		drawFacingDragAngle();

	}

	// repaint all our windows

#ifdef EXTENDED_STATS
	if (!DX8Wrapper::stats.m_disableConsole) {
#endif

#ifdef DO_UNIT_TIMINGS
#pragma MESSAGE("*** WARNING *** DOING DO_UNIT_TIMINGS!!!!")
	extern Bool g_UT_startTiming;
	if (!g_UT_startTiming)
#endif

	postDraw();

	TheWindowManager->winRepaint();

	postWindowDraw();

#ifdef EXTENDED_STATS
	}
#endif

	TheDisplay->endBatch();

}

//-------------------------------------------------------------------------------------------------
/** draw 2d selection region on screen */
//-------------------------------------------------------------------------------------------------
void W3DInGameUI::drawSelectionRegion()
{
	Real width = 2.0f;
	UnsignedInt color = 0x9933FF33;  //0xAARRGGBB

	TheDisplay->drawOpenRect( m_dragSelectRegion.lo.x,
														m_dragSelectRegion.lo.y,
														m_dragSelectRegion.hi.x - m_dragSelectRegion.lo.x,
														m_dragSelectRegion.hi.y - m_dragSelectRegion.lo.y,
														width,
														color );

}

//-------------------------------------------------------------------------------------------------
/** Pink for an attack move, red for an attack, blue for a guard, green for everything else. */
//-------------------------------------------------------------------------------------------------
static UnsignedInt actionLineColor( InGameUI::ActionLineKind kind )
{
	switch( kind )
	{
		case InGameUI::ACTION_LINE_ATTACK_MOVE:
			return 0x00FF66CC;
		case InGameUI::ACTION_LINE_ATTACK:
		case InGameUI::ACTION_LINE_ATTACK_GROUND:
			return 0x00FF5555;
		case InGameUI::ACTION_LINE_GUARD:
			return 0x0055CCFF;
		default:
			return 0x0055FF55;
	}
}

//-------------------------------------------------------------------------------------------------
/** A dashed line per bunch of selected units, ending in an outlined dot on the destination. */
//-------------------------------------------------------------------------------------------------
void W3DInGameUI::drawActionLines()
{
	const std::vector<ActionLine>& lines = getActionLines();
	if( lines.empty() )
	{
		return;
	}

	const Real dashLength = 7.0f;
	const Real dashPeriod = 12.0f;
	const Real startFade = 16.0f;
	const Real lineWidth = 2.0f;
	const Real lineAlpha = 217.0f;
	const Real screenWidth = (Real)TheDisplay->getWidth();
	const Real screenHeight = (Real)TheDisplay->getHeight();

	for( std::vector<ActionLine>::const_iterator it = lines.begin(); it != lines.end(); ++it )
	{
		// off-screen points still project usefully, so drop only those behind the camera
		ICoord2D from, to;
		if( TheTacticalView->worldToScreenTriReturn( &it->from, &from ) == View::WTS_INVALID ||
				TheTacticalView->worldToScreenTriReturn( &it->to, &to ) == View::WTS_INVALID )
		{
			continue;
		}

		const UnsignedInt rgb = actionLineColor( it->kind );
		const Real dx = (Real)( to.x - from.x );
		const Real dy = (Real)( to.y - from.y );
		const Real length = sqrtf( dx * dx + dy * dy );
		if( length >= 1.0f )
		{
			// clear at the unit, so the lines do not crowd the selection
			const Real fade = min( startFade, length * 0.5f );

			// counting from the destination keeps the pattern still while the unit moves
			for( Real end = length; end > 0.0f; end -= dashPeriod )
			{
				const Real start = max( end - dashLength, 0.0f );
				const Real x1 = from.x + dx * start / length;
				const Real y1 = from.y + dy * start / length;
				const Real x2 = from.x + dx * end / length;
				const Real y2 = from.y + dy * end / length;

				// projected off-screen points can lie thousands of pixels away
				if( ( x1 < 0.0f && x2 < 0.0f ) || ( x1 > screenWidth && x2 > screenWidth ) ||
						( y1 < 0.0f && y2 < 0.0f ) || ( y1 > screenHeight && y2 > screenHeight ) )
				{
					continue;
				}

				const Real fade1 = min( start / fade, 1.0f );
				const Real fade2 = min( end / fade, 1.0f );

				// rounded ends would tilt each short dash off the line's angle
				TheDisplay->drawSubPixelLine( x1, y1, x2, y2, lineWidth,
					( (UnsignedInt)REAL_TO_INT( lineAlpha * fade1 ) << 24 ) | rgb,
					( (UnsignedInt)REAL_TO_INT( lineAlpha * fade2 ) << 24 ) | rgb );
			}
		}

		TheDisplay->drawFillRect( to.x - 3, to.y - 3, 7, 7, 0x99000000 );
		TheDisplay->drawFillRect( to.x - 2, to.y - 2, 5, 5, rgb | 0xFF000000 );
	}
}

//-------------------------------------------------------------------------------------------------
/** Draw the visual feedback for clicking in the world and telling units
	* to move there */
//-------------------------------------------------------------------------------------------------
void W3DInGameUI::removeOrderArt()
{
    if (m_orderArt)
    {
        m_orderArt->Remove();
        REF_PTR_RELEASE(m_orderArt);
    }
    REF_PTR_RELEASE(m_orderAnimation);
    m_orderArtKind = -1;
}

Bool W3DInGameUI::drawOrderArt(UnsignedInt now)
{
    if (m_orderArtKind != m_groundOrder)
    {
        removeOrderArt();
        m_orderArtKind = m_groundOrder;
        if (m_groundOrder == GROUND_CAPTURE)
        {
            if (TheFileSystem && TheFileSystem->doesFileExist("Art/Textures/scccaptureflag680000.tga"))
                m_orderArt = NEW CaptureGroundHint;
        }
        else
        {
            const char *names[] = {"SCMovHint0", "SCAtkHint0", "SCGrdHint0"};
            const char *name = names[m_groundOrder];
            if (RenderObjClass *model = W3DDisplay::m_assetManager->Create_Render_Obj(name))
            {
                m_orderArt = NEW FadingOrderHint(model);
                model->Release_Ref();
                AsciiString anim;
                anim.format("%s.%s", name, name);
                m_orderAnimation = W3DDisplay::m_assetManager->Get_HAnim(anim.str());
            }
        }
    }
    if (!m_orderArt)
        return FALSE;
    const Real age = m_groundClock.age(now);
    if (m_groundOrder == GROUND_CAPTURE)
    {
        static_cast<CaptureGroundHint *>(m_orderArt)->setHint(m_groundPosition, 5.25f, OrderFeedback::clickOpacity(age));
    }
    else
    {
        static_cast<FadingOrderHint *>(m_orderArt)->updateVisual(m_orderAnimation, age);
        Matrix3D transform;
        const PathfindLayerEnum layer = TheTerrainLogic->alignOnTerrain(0, m_groundPosition, true, transform);
        Real water;
        if (layer == LAYER_GROUND && TheTerrainLogic->isUnderwater(m_groundPosition.x, m_groundPosition.y, &water))
        {
            transform.Make_Identity();
            transform.Set_Translation(Vector3(m_groundPosition.x, m_groundPosition.y, water));
        }
        transform.Rotate_Z(m_groundClock.rotation(now));
        Vector3 raised = transform.Get_Translation();
        raised.Z += 1.25f;
        transform.Set_Translation(raised);
        m_orderArt->Set_Transform(transform);
    }
    m_orderArt->Set_Hidden(0);
    if (!m_orderArt->Peek_Scene())
        W3DDisplay::m_3DScene->Add_Render_Object(m_orderArt);
    return TRUE;
}

void W3DInGameUI::drawMoveHints(View *view)
{
    if (view != TheTacticalView)
    {
        return;
    }
    const UnsignedInt now = timeGetTime();
    if (!m_groundClock.visible(now) || !getInputEnabled() || isQuitMenuVisible() || !TheTerrainLogic ||
        !TheGameLogic || !TheGameLogic->isInGame() || TheGameLogic->getGameMode() == GAME_SHELL)
    {
        if (m_orderArt && m_orderArt->Peek_Scene())
            m_orderArt->Remove();
        if (m_orderMarker && m_orderMarker->Peek_Scene())
        {
            m_orderMarker->Remove();
        }
        return;
    }
    if (drawOrderArt(now))
    {
        if (m_orderMarker && m_orderMarker->Peek_Scene())
            m_orderMarker->Remove();
        return;
    }
    if (!m_orderMarker)
    {
        m_orderMarker = NEW SegmentedLineClass;
        ShaderClass shader = ShaderClass::_PresetAlphaShader;
        shader.Set_Texturing(ShaderClass::TEXTURING_DISABLE);
        shader.Set_Depth_Compare(ShaderClass::PASS_LEQUAL);
        shader.Set_Depth_Mask(ShaderClass::DEPTH_WRITE_DISABLE);
        m_orderMarker->Set_Shader(shader);
        m_orderMarker->Set_Width(0.75f);
    }
    // A compact four-point marker rotates about the click; a pennant stays upright.
    static const Vector2 marker[] = {{0,5},{1.4f,1.4f},{5,0},{1.4f,-1.4f},{0,-5},
        {-1.4f,-1.4f},{-5,0},{-1.4f,1.4f},{0,5}};
    static const Vector2 pennant[] = {{-2,-5},{-2,5},{4,3},{-2,1}};
    static const Vector3 colors[] = {{0.20f,1.0f,0.28f},{1.0f,0.18f,0.10f},{1,1,1},{1.0f,0.83f,0.10f}};
    const Bool capture = m_groundOrder == GROUND_CAPTURE;
    const Vector2 *shape = capture ? pennant : marker;
    const Int count = capture ? ARRAY_SIZE(pennant) : ARRAY_SIZE(marker);
    const Real angle = capture ? 0.0f : m_groundClock.rotation(now);
    const Real c = cosf(angle), s = sinf(angle);
    Matrix3D ground;
    const PathfindLayerEnum layer = TheTerrainLogic->alignOnTerrain(0, m_groundPosition, true, ground);
    Vector3 points[ARRAY_SIZE(marker)];
    for (Int i = 0; i < count; ++i)
    {
        const Real x = m_groundPosition.x + c * shape[i].X - s * shape[i].Y;
        const Real y = m_groundPosition.y + s * shape[i].X + c * shape[i].Y;
        Real z = TheTerrainLogic->getLayerHeight(x, y, layer);
        Real water;
        if (layer == LAYER_GROUND && TheTerrainLogic->isUnderwater(x, y, &water))
        {
            z = MAX(z, water);
        }
        points[i].Set(x, y, z + 0.8f);
    }
    m_orderMarker->Set_Points(count, points);
    m_orderMarker->Set_Color(colors[m_groundOrder]);
    m_orderMarker->Set_Opacity(OrderFeedback::clickOpacity(m_groundClock.age(now)));
    if (!m_orderMarker->Peek_Scene())
    {
        W3DDisplay::m_3DScene->Add_Render_Object(m_orderMarker);
    }
}

//-------------------------------------------------------------------------------------------------
/** Draw visual back for clicking to attack a unit in the world */
//-------------------------------------------------------------------------------------------------
void W3DInGameUI::drawAttackHints( View *view )
{

}

//-------------------------------------------------------------------------------------------------
/** Drag-to-face: the building placement anchor ring for a short drag, its arrow along the facing after. */
//-------------------------------------------------------------------------------------------------
void W3DInGameUI::drawFacingDragAngle()
{
	if (!m_facingDragActive && !m_facingDragAnchor && !m_facingDragArrow)
	{
		return;
	}

	if( !m_facingDragAnchor )
	{
		m_facingDragAnchor = W3DDisplay::m_assetManager->Create_Render_Obj( "Locater01" );
	}
	if( !m_facingDragArrow )
	{
		m_facingDragArrow = W3DDisplay::m_assetManager->Create_Render_Obj( "Locater02" );
	}
	if( !m_facingDragAnchor || !m_facingDragArrow )
	{
		return;
	}

	Coord3D anchor;
	Real angle;
	Bool showArrow;
	const Bool active = getFacingDragPreview( &anchor, &angle, &showArrow );

	RenderObjClass *shown = active ? (showArrow ? m_facingDragArrow : m_facingDragAnchor) : nullptr;
	RenderObjClass *hidden[2] = { m_facingDragAnchor, m_facingDragArrow };
	for( Int i = 0; i < 2; ++i )
	{
		if( hidden[i] != shown && hidden[i]->Peek_Scene() )
		{
			W3DDisplay::m_3DScene->Remove_Render_Object( hidden[i] );
		}
	}
	if( !shown )
	{
		return;
	}
	if( !shown->Peek_Scene() )
	{
		W3DDisplay::m_3DScene->Add_Render_Object( shown );
	}

	// as the building icon's transform, which drawPlaceAngle copies: at the point, turned to the angle
	Matrix3D transform( true );
	transform.Translate( Vector3( anchor.x, anchor.y, anchor.z ) );
	transform.Rotate_Z( angle );
	shown->Set_Transform( transform );
}

//-------------------------------------------------------------------------------------------------
/** Draw the angle selection for placing building if needed */
//-------------------------------------------------------------------------------------------------
void W3DInGameUI::drawPlaceAngle( View *view )
{
//	Coord2D v, p, o;
	//Real size = 15.0f;

	//Create the anchor & arrow if not already created!
	if( !m_buildingPlacementAnchor )
	{
		m_buildingPlacementAnchor = W3DDisplay::m_assetManager->Create_Render_Obj( "Locater01" );

		// sanity
		if( !m_buildingPlacementAnchor )
		{
			DEBUG_CRASH( ("Unable to create BuildingPlacementAnchor (Locator01.w3d) -- cursor for placing buildings") );
			return;
		}
	}
	if( !m_buildingPlacementArrow )
	{
		m_buildingPlacementArrow = W3DDisplay::m_assetManager->Create_Render_Obj( "Locater02" );

		// sanity
		if( !m_buildingPlacementArrow )
		{
			DEBUG_CRASH( ("Unable to create BuildingPlacementArrow (Locator02.w3d) -- cursor for placing buildings") );
			return;
		}
	}

	Bool anchorInScene = m_buildingPlacementAnchor->Peek_Scene() != nullptr;
	Bool arrowInScene	 = m_buildingPlacementArrow->Peek_Scene() != nullptr;

	// get out of here if this display isn't up anyway
	if( isPlacementAnchored() == FALSE )
	{
		if( anchorInScene )
		{
			//If our anchor is in the scene, remove it from the scene but don't delete it.
			W3DDisplay::m_3DScene->Remove_Render_Object( m_buildingPlacementAnchor );
		}
		if( arrowInScene )
		{
			//If our arrow is in the scene, remove it from the scene but don't delete it.
			W3DDisplay::m_3DScene->Remove_Render_Object( m_buildingPlacementArrow );
		}
		return;
	}

	// get the anchor points
	ICoord2D start, end;
	getPlacementPoints( &start, &end );




	Coord3D vector;
	vector.x = end.x - start.x;
	vector.y = end.y - start.y;
	vector.z = 0.0f;
	Real length = vector.length();

	Bool showArrow = length >= 5.0f;

	if( showArrow )
	{
		if( anchorInScene )
		{
			//We're switching to the arrow!
			W3DDisplay::m_3DScene->Remove_Render_Object( m_buildingPlacementAnchor );
		}
		if( !arrowInScene )
		{
			W3DDisplay::m_3DScene->Add_Render_Object( m_buildingPlacementArrow );
			arrowInScene = TRUE;
		}
	}
	else
	{
		if( arrowInScene )
		{
			//We're switching to the anchor!
			W3DDisplay::m_3DScene->Remove_Render_Object( m_buildingPlacementArrow );
		}
		if( !anchorInScene )
		{
			W3DDisplay::m_3DScene->Add_Render_Object( m_buildingPlacementAnchor );
			anchorInScene = TRUE;
		}
	}

	//The proper way to orient the placement arrow is to copy the matrix from the m_placeIcon[0]!
	if( anchorInScene )
	{
		if ( m_placeIcon[ 0 ] )
			m_buildingPlacementAnchor->Set_Transform( *m_placeIcon[ 0 ]->getTransformMatrix() );
	}
	else if( arrowInScene )
	{
		if ( m_placeIcon[ 0 ] )
			m_buildingPlacementArrow->Set_Transform( *m_placeIcon[ 0 ]->getTransformMatrix() );
	}


	//m_buildingPlacementArrow->Set_Transform(

	// draw a little box at the start to show the "anchor" point
	//Real rectSize = 4.0f;
	//TheDisplay->drawFillRect( start.x - rectSize / 2, start.y - rectSize / 2,
	//													rectSize, rectSize, color );

	// compute vector for line
	//v.x = end.x - start.x;
	//v.y = end.y - start.y;
	//v.normalize();

	// compute opposite vector
	//o.x = -v.x;
	//o.y = -v.y;

	// compute perpendicular vector one way
	//p.x = -v.y;
	//p.y = v.x;

	// draw the line
	//start.x = o.x * size + p.x * (size/2.0f) + end.x;
	//start.y = o.y * size + p.y * (size/2.0f) + end.y;
	//TheDisplay->drawLine( start.x, start.y, end.x, end.y, width, color );

	// compute perpendicular vector other way
	//p.x = v.y;
	//p.y = -v.x;

	// draw the line
	//start.x = o.x * size + p.x * (size/2.0f) + end.x;
	//start.y = o.y * size + p.y * (size/2.0f) + end.y;
	//TheDisplay->drawLine( start.x, start.y, end.x, end.y, width, color );

}

