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

// A single directional shadow map cast by the sun.
//
// Runs alongside the legacy stencil volume and decal shadows and never at the same
// time, so a hard volume shadow can never meet a filtered map shadow.

#pragma once

#include "WWLib/always.h"
#include "WWMath/matrix4.h"
#include "WWMath/vector2.h"
#include "WWMath/vector3.h"
#include "WWMath/frustum.h"
#include "WW3D2/matpass.h"
#include "WW3D2/dx8compat.h"

class CameraClass;
class RenderInfoClass;
class SphereClass;
class TextureClass;
class ZTextureClass;

// Multiplies the sun's shadow into an object after its own passes. Objects light
// fixed function, so this receives without reproducing their lighting in a shader.
class W3DShadowReceiveMaterialPassClass : public MaterialPassClass
{
public:

	W3DShadowReceiveMaterialPassClass()
	{
		Enable_On_Sorted_Meshes(false);
	}

	virtual void Install_Materials() const override;
	virtual void UnInstall_Materials() const override;
};

class W3DShadowMap
{
public:

	// How the depth ends up in a texture. The hardware path samples a depth surface
	// directly and gets PCF from the sampler; the packed path encodes depth into
	// RGBA8 for devices and wrappers that cannot sample depth.
	enum DepthMode
	{
		DEPTH_MODE_NONE = 0,
		DEPTH_MODE_HARDWARE,
		DEPTH_MODE_PACKED
	};

	W3DShadowMap();
	~W3DShadowMap();

	Bool init();
	void ReleaseResources();
	Bool ReAcquireResources();
	void followResolution();	///< rebuilds the map when the Options menu changes its size

	Bool isAvailable() const { return m_depthMode != DEPTH_MODE_NONE; }
	DepthMode getDepthMode() const { return m_depthMode; }

	// True once the depth pass has filled the map, until clearDepth is called.
	Bool hasDepth() const { return m_hasDepth; }
	void clearDepth() { m_hasDepth = FALSE; m_screenReceiver = FALSE; }

	// Fits the sun frustum to the ground the camera can see, for this frame. The sun is
	// lifted to minSunElevation degrees when it sits lower.
	void updateFrustum(const CameraClass& camera, const Vector3& lightPosWorld, Real minSunElevation);

	// Fills the map with caster depth. Binds its own render target, then restores the
	// back buffer and the camera in rinfo.
	void renderDepthPass(RenderInfoClass& rinfo);

	// True if a caster with these bounds can reach the fitted area of the map.
	Bool isCasterInRange(const SphereClass& bounds) const;

	// True if a caster's shadow can fall on ground or objects the camera sees.
	Bool isCasterShadowInView(const SphereClass& bounds) const;

	// Why candidates were kept or dropped in the current depth pass, for the debug log.
	struct CasterStats
	{
		Int disabled;
		Int hidden;
		Int shrouded;
		Int outOfRange;
		Int outOfView;
		Int drawn;
	};
	CasterStats& getCasterStats() { return m_casterStats; }

	// Takes the map's shadow colour, which multiplies shadowed pixels per channel as the
	// stencil shadows did, so a tinted colour tints the shadow.
	void setShadowColor(UnsignedInt argb);

	// Binds the map to a texture stage for a receiving pixel shader. The shader reads
	// the sun clip position from that stage's texcoord, its parameters from c0 and the
	// shadow colour from c4.
	// Fails when the map holds no depth to receive.
	Bool bindReceiver(Int stage) const;
	void unbindReceiver(Int stage) const;

	// Binds the map for a shader that finds the shadow position itself and returns the world-to-map transform.
	Bool bindWorldReceiver(Int stage, D3DMATRIX& worldToMap) const;
	Vector4 getReceiverParams() const;
	Vector4 getReceiverColor() const;

	// True when a surface can multiply the shadow in with a second draw of its own, as bridges do.
	Bool canMultiplyReceive() const;

	// The pass objects push to receive the shadow, or null when they receive some other way or not at all.
	MaterialPassClass* getReceivePass();

	// The stencil bit the scene sets on object pixels for the full-screen receiver.
	enum { SCREEN_RECEIVER_STENCIL_BIT = 0x04 };

	// True while this frame's objects are left to the full-screen receiver.
	Bool usesScreenReceiver() const { return m_screenReceiver; }

	// Shadows the marked object pixels from the scene's depth in one full-screen draw.
	void renderScreenReceiver(RenderInfoClass& rinfo);

	const Matrix4x4& getSunViewProjection() const { return m_sunViewProj; }
	const Matrix4x4& getSunProjection() const { return m_sunProjection; }
	TextureClass* peekColorTarget() const { return m_colorTarget; }
	ZTextureClass* peekDepthTarget() const { return m_depthTarget; }
	Int getResolution() const { return m_resolution; }

	// Depth biases in light-space units, recomputed with the fit each frame. The caster bias
	// applies in the depth pass on top of the slope-scaled bias, the other at receivers.
	Real getDepthBias() const { return m_depthBias; }
	Real getCasterDepthBias() const { return m_casterDepthBias; }
	static Real getCasterSlopeBias();

protected:

	Bool canUseScreenReceiver();

	// Both read the fit updateFrustum stores.
	void computeSunViewProjection();
	Vector3 nearestGridPoint(const Vector3& point) const;
	void updateCullCamera();

	DepthMode      m_depthMode;
	Int            m_resolution;
	Int            m_requestedResolution;	///< the size asked for at the last build, before the device caps it
	TextureClass*  m_colorTarget;
	ZTextureClass* m_depthTarget;

	// A colour target in the driver's NULL format, which takes no memory. Used instead of
	// m_colorTarget where supported, since the hardware path reads back only depth.
	IDirect3DSurface8* m_nullTarget;

	// The packed path's depth buffer, sized to m_colorTarget since the default one is the back buffer's.
	IDirect3DSurface8* m_packedDepth;

	// The mesh renderer culls against a camera, so the depth pass needs one that
	// contains the sun's box. It never reaches the device.
	CameraClass*   m_cullCamera;

	Matrix4x4      m_sunView;
	Matrix4x4      m_sunProjection;
	Matrix4x4      m_sunViewProj;
	Vector3        m_fittedCenter;
	Vector3        m_lightDirection;

	// The map's width and height axes, across the light. Height follows the camera's heading.
	Vector3        m_lightX;
	Vector3        m_lightY;
	Vector3        m_gridAnchor;	///< a world point held on a whole texel, which fixes the texel grid to the world
	Real           m_depthBias;
	Real           m_casterDepthBias;
	Vector2        m_fittedHalfExtent;	///< half the map's width and height in world units
	Real           m_filterSpacing;	///< receivers' filter tap spacing in texels
	FrustumClass   m_viewFrustum;
	Real           m_lowestVisibleGround;
	Bool           m_hasViewFrustum;
	Vector3        m_shadowColor;
	Bool           m_hasDepth;
	CasterStats    m_casterStats;

	DWORD          m_screenShader;
	DWORD          m_screenCloudShader;
	Bool           m_screenShaderLoaded;
	Bool           m_screenReceiver;	///< this frame's objects are left to the full-screen pass

	W3DShadowReceiveMaterialPassClass m_receivePass;
};

extern W3DShadowMap* TheW3DShadowMap;
