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

#include "W3DDevice/GameClient/W3DShadowMap.h"

#include <stdlib.h>

#include "WW3D2/camera.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/Renderer.h"
#include "WW3D2/dx8caps.h"
#include "WW3D2/dx8renderer.h"
#include "WW3D2/mesh.h"
#include "WW3D2/rinfo.h"
#include "WW3D2/shader.h"
#include "WW3D2/vertmaterial.h"
#include "WW3D2/sortingrenderer.h"
#include "WW3D2/texture.h"
#include "WW3D2/formconv.h"
#include "WW3D2/ww3d.h"
#include "WW3D2/vramtracker.h"
#include "WWMath/sphere.h"
#include "WWMath/wwmath.h"
#include "Common/Debug.h"
#include "GameClient/Color.h"
#include "W3DDevice/GameClient/W3DShaderManager.h"
#include "W3DDevice/GameClient/BaseHeightMap.h"
#include "Common/GlobalData.h"

#if RTS_ZEROHOUR
#include "Lib/BaseType.h"
#include "GameClient/View.h"
#include "W3DDevice/GameClient/W3DShadow.h"
#include "W3DDevice/GameClient/W3DVolumetricShadow.h"
#include "W3DDevice/GameClient/W3DProjectedShadow.h"
#include "W3DDevice/GameClient/W3DBridgeBuffer.h"
#endif

W3DShadowMap* TheW3DShadowMap = nullptr;

#if defined(BUILD_WITH_D3D9)
static const D3DFORMAT D3DFMT_NULL_TARGET = (D3DFORMAT)MAKEFOURCC('N', 'U', 'L', 'L');
#endif

// Depth range of the sun frustum. Shallow, because an RTS view covers a bounded
// slab of ground rather than a deep scene.
static const Real SHADOW_NEAR = 1.0f;
static const Real SHADOW_FAR  = 10000.0f;

// Biases in shadow map texels rather than depth units, so they keep their meaning as the
// fit changes with zoom. Casters carry most of it, scaled by their slope in the depth
// pass, because steep surfaces are what shadow themselves. Receivers keep a hair, since
// any more detaches every shadow from its caster's base.
static const Real SHADOW_CASTER_BIAS_TEXELS   = 1.0f;
static const Real SHADOW_CASTER_SLOPE_BIAS    = 2.0f;
static const Real SHADOW_RECEIVER_BIAS_TEXELS = 0.5f;

// Spacing of the receivers' 3x3 filter taps. The edge softens across roughly twice this
// plus one texel, so larger values blur and smaller ones step.
static const Real SHADOW_FILTER_SPACING_TEXELS = 0.33f;
static const Real SHADOW_FILTER_SPACING_MAX_TEXELS = 1.0f;

// The circle fit's edge softness at this size is the least blur in world units, so the tighter fit sharpens only stair steps.
static const Real SHADOW_FILTER_REFERENCE_RESOLUTION = 4096.0f;

// Quantising the fitted half extents stops small zoom and scroll changes resizing the
// frustum, which would make every shadow edge crawl.
static const Real SHADOW_EXTENT_STEP = 64.0f;
static const Real SHADOW_EXTENT_MIN  = 300.0f;
static const Real SHADOW_EXTENT_MAX  = 2600.0f;
static const Real SHADOW_HEADING_STEP = DEG_TO_RADF(15.0f);

// The cull camera is perspective, because that is all CameraClass culls with. Placed
// this far back along the sun ray its frustum is close enough to the ortho box.
static const Real SHADOW_CULL_DISTANCE = 100000.0f;

// Bisects shadow map faults without a rebuild. CONTRA_SHADOWMAP=0 turns the map off and
// 1 fills it without letting anything receive it.
enum { SHADOW_DEBUG_OFF = 0, SHADOW_DEBUG_DEPTH_ONLY = 1, SHADOW_DEBUG_FULL = 2 };

static Int Get_Shadow_Debug_Mode()
{
	const char *value = getenv("CONTRA_SHADOWMAP");
	return (value != nullptr) ? atoi(value) : SHADOW_DEBUG_FULL;
}

static const Int ShadowDebugMode = Get_Shadow_Debug_Mode();

// CONTRA_CLOUDSUN=0 brings back cloud shadows that darken everything, for comparing the looks.
static Bool Get_Clouds_Block_Sun()
{
	const char *value = getenv("CONTRA_CLOUDSUN");
	return (value != nullptr) ? atoi(value) != 0 : TRUE;
}

static const Bool CloudsBlockSun = Get_Clouds_Block_Sun();

// CONTRA_SCREENSHADOW=0 returns objects to their own receiver draws, in place of the one full-screen pass.
static Bool Get_Screen_Shadow_Enabled()
{
	const char *value = getenv("CONTRA_SCREENSHADOW");
	return (value != nullptr) ? atoi(value) != 0 : TRUE;
}

static const Bool ScreenShadowEnabled = Get_Screen_Shadow_Enabled();

W3DShadowMap::W3DShadowMap()
	: m_depthMode(DEPTH_MODE_NONE),
	  m_resolution(0),
	  m_requestedResolution(0),
	  m_colorTarget(nullptr),
	  m_depthTarget(nullptr),
	  m_nullTarget(nullptr),
	  m_packedDepth(nullptr),
	  m_cullCamera(nullptr),
	  m_fittedCenter(0.0f, 0.0f, 0.0f),
	  m_lightDirection(0.0f, 0.0f, -1.0f),
	  m_lightX(1.0f, 0.0f, 0.0f),
	  m_lightY(0.0f, 1.0f, 0.0f),
	  m_gridAnchor(0.0f, 0.0f, 0.0f),
	  m_depthBias(0.0f),
	  m_casterDepthBias(0.0f),
	  m_fittedHalfExtent(0.0f, 0.0f),
	  m_filterSpacing(SHADOW_FILTER_SPACING_TEXELS),
	  m_lowestVisibleGround(0.0f),
	  m_hasViewFrustum(FALSE),
	  m_shadowColor(1.0f, 1.0f, 1.0f),
	  m_hasDepth(FALSE),
	  m_screenShader(0),
	  m_screenCloudShader(0),
	  m_screenShaderLoaded(FALSE),
	  m_screenReceiver(FALSE)
{
	memset(&m_casterStats, 0, sizeof(m_casterStats));
	m_sunView.Make_Identity();
	m_sunProjection.Make_Identity();
	m_sunViewProj.Make_Identity();
	m_cullCamera = NEW_REF(CameraClass, ());
}

W3DShadowMap::~W3DShadowMap()
{
	ReleaseResources();
	REF_PTR_RELEASE(m_cullCamera);
}

Bool W3DShadowMap::init()
{
	return ReAcquireResources();
}

void W3DShadowMap::ReleaseResources()
{
	REF_PTR_RELEASE(m_colorTarget);
	REF_PTR_RELEASE(m_depthTarget);
	if (m_nullTarget != nullptr)
	{
		m_nullTarget->Release();
		m_nullTarget = nullptr;
	}
	if (m_packedDepth != nullptr)
	{
		m_packedDepth->Release();
		m_packedDepth = nullptr;
	}
	IDirect3DDevice8 *device = DX8Wrapper::_Get_D3D_Device8();
	if (device != nullptr)
	{
		DX8_DELETE_PIXEL_SHADER(device, m_screenShader);
		DX8_DELETE_PIXEL_SHADER(device, m_screenCloudShader);
	}
	m_screenShader = 0;
	m_screenCloudShader = 0;
	m_screenShaderLoaded = FALSE;
	m_screenReceiver = FALSE;
	m_depthMode = DEPTH_MODE_NONE;
	m_hasDepth = FALSE;
}

void W3DShadowMap::followResolution()
{
	if (m_requestedResolution != TheGlobalData->m_shadowMapResolution)
	{
		ReAcquireResources();
	}
}

Bool W3DShadowMap::ReAcquireResources()
{
	ReleaseResources();
	m_requestedResolution = TheGlobalData->m_shadowMapResolution;

	RENDER_LOG(("W3DShadowMap: debug mode %d", ShadowDebugMode));
	if (ShadowDebugMode == SHADOW_DEBUG_OFF)
	{
		return FALSE;
	}

	const DX8Caps* caps = DX8Wrapper::Get_Current_Caps();
	if (caps == nullptr)
	{
		return FALSE;
	}

	// Checked against the device caps because the engine's chipset table files every
	// NVIDIA card since 2002 under GeForce4.
	if (caps->Get_Vertex_Shader_Major_Version() < 2 || caps->Get_Pixel_Shader_Major_Version() < 2)
	{
		RENDER_LOG(("W3DShadowMap: shader model 2 unavailable, falling back to legacy shadows"));
		return FALSE;
	}

	// Every target shares one size, so it is capped here rather than by each creator.
	const D3DCAPS8 &deviceCaps = caps->Get_DX8_Caps();
	m_resolution = m_requestedResolution;
	if (m_resolution > (Int)deviceCaps.MaxTextureWidth)
	{
		m_resolution = (Int)deviceCaps.MaxTextureWidth;
	}
	if (m_resolution > (Int)deviceCaps.MaxTextureHeight)
	{
		m_resolution = (Int)deviceCaps.MaxTextureHeight;
	}

	// Prefer sampling depth directly: the sampler does the compare and its bilinear
	// filter gives 2x2 PCF for one instruction.
	if (caps->Support_Depth_Stencil_Format(WW3D_ZFORMAT_D24S8))
	{
		// D3DUSAGE_DEPTHSTENCIL requires the default pool.
		m_depthTarget = NEW_REF(ZTextureClass,
			(m_resolution, m_resolution, WW3D_ZFORMAT_D24S8, MIP_LEVELS_1,
			 TextureBaseClass::POOL_DEFAULT));

		// The object exists even when the device ran out of memory for its texture.
		if (m_depthTarget != nullptr && m_depthTarget->Peek_D3D_Base_Texture() != nullptr)
		{
			m_depthMode = DEPTH_MODE_HARDWARE;
			VramTrackerClass::Set_Label(m_depthTarget->Peek_D3D_Base_Texture(), "shadow map");
		}
		else
		{
			REF_PTR_RELEASE(m_depthTarget);
		}
	}

#if defined(BUILD_WITH_D3D9)
	// The wrapper cannot bind a depth surface alone, so the hardware path still needs a
	// colour target. Called on the device directly, because an unsupported format is an
	// expected answer here rather than an error worth logging.
	if (m_depthMode == DEPTH_MODE_HARDWARE)
	{
		DX8Wrapper::_Get_D3D_Device8()->CreateRenderTarget(m_resolution, m_resolution,
			D3DFMT_NULL_TARGET, D3DMULTISAMPLE_NONE, 0, FALSE, &m_nullTarget, nullptr);
	}
#endif

	if (m_nullTarget == nullptr)
	{
		m_colorTarget = DX8Wrapper::Create_Render_Target(m_resolution, m_resolution,
			WW3D_FORMAT_A8R8G8B8);

		if (m_colorTarget == nullptr)
		{
			ReleaseResources();
			RENDER_LOG(("W3DShadowMap: no usable render target, falling back to legacy shadows"));
			return FALSE;
		}
	}

	if (m_depthMode == DEPTH_MODE_NONE)
	{
		// Fall back to encoding depth into the colour target.
#if defined(BUILD_WITH_D3D9)
		const D3DFORMAT depthFormats[2] = { D3DFMT_D24S8, D3DFMT_D16 };
		for (Int i = 0; i < 2 && m_packedDepth == nullptr; ++i)
		{
			DX8Wrapper::_Get_D3D_Device8()->CreateDepthStencilSurface(m_resolution, m_resolution,
				depthFormats[i], D3DMULTISAMPLE_NONE, 0, FALSE, &m_packedDepth, nullptr);
		}
#endif
		if (m_packedDepth == nullptr)
		{
			ReleaseResources();
			RENDER_LOG(("W3DShadowMap: no depth buffer for packed depth, falling back to legacy shadows"));
			return FALSE;
		}
		m_depthMode = DEPTH_MODE_PACKED;
	}

	RENDER_LOG(("W3DShadowMap: %dx%d, %s depth, %s colour target",
		m_resolution, m_resolution,
		m_depthMode == DEPTH_MODE_HARDWARE ? "hardware" : "packed",
		m_nullTarget != nullptr ? "null" : "RGBA8"));

	return TRUE;
}

// Where the ray from near to far crosses the given height, or the end nearer to it when
// the ray does not reach, as when it looks over the horizon.
static Vector3 Ray_At_Height(const Vector3& nearPoint, const Vector3& farPoint, Real height)
{
	if (nearPoint.Z <= height)
	{
		return nearPoint;
	}
	if (farPoint.Z >= height)
	{
		return farPoint;
	}

	const Real t = (nearPoint.Z - height) / (nearPoint.Z - farPoint.Z);
	return nearPoint + (farPoint - nearPoint) * t;
}

// The map's height follows the camera's quantised heading, so the visible trapezoid fills it and turning only pops the grid at each step.
static void Light_Axes(const CameraClass& camera, const Vector3& lightDirection, Vector3 *xAxis, Vector3 *yAxis)
{
	const Matrix3D &transform = camera.Get_Transform();
	Vector3 heading = transform.Get_Y_Vector();
	heading.Z = 0.0f;
	if (heading.Length2() < 1e-4f)
	{
		heading = -transform.Get_Z_Vector();
		heading.Z = 0.0f;
	}
	if (heading.Length2() >= 1e-4f)
	{
		const Real angle = WWMath::Floorf(WWMath::Atan2(heading.Y, heading.X) / SHADOW_HEADING_STEP + 0.5f) * SHADOW_HEADING_STEP;
		heading.Set(WWMath::Cosf_Legacy(angle), WWMath::Sinf_Legacy(angle), 0.0f);
	}
	heading -= lightDirection * Vector3::Dot_Product(heading, lightDirection);

	if (heading.Length2() < 1e-4f)
	{
		Vector3 up(0.0f, 0.0f, 1.0f);
		if (WWMath::Fabs(lightDirection.Z) > 0.99f)
		{
			up.Set(0.0f, 1.0f, 0.0f);
		}
		Vector3::Cross_Product(up, lightDirection, xAxis);
		xAxis->Normalize();
		Vector3::Cross_Product(lightDirection, *xAxis, yAxis);
		return;
	}

	heading.Normalize();
	*yAxis = heading;
	Vector3::Cross_Product(heading, lightDirection, xAxis);
	xAxis->Normalize();
}

// Ground wider than the map can cover, as when the camera tilts toward the horizon, keeps the part nearest the camera.
static void Fit_Interval(Real lo, Real hi, Real eye, Real *middle, Real *halfExtent)
{
	const Real half = 0.5f * (hi - lo);
	if (half > SHADOW_EXTENT_MAX)
	{
		*halfExtent = SHADOW_EXTENT_MAX;
		*middle = WWMath::Clamp(eye - SHADOW_EXTENT_MAX, lo, hi - 2.0f * SHADOW_EXTENT_MAX) + SHADOW_EXTENT_MAX;
		return;
	}

	*halfExtent = WWMath::Ceilf(half / SHADOW_EXTENT_STEP) * SHADOW_EXTENT_STEP;
	*halfExtent = WWMath::Clamp(*halfExtent, SHADOW_EXTENT_MIN, SHADOW_EXTENT_MAX);
	*middle = 0.5f * (lo + hi);
}

void W3DShadowMap::updateFrustum(const CameraClass& camera, const Vector3& lightPosWorld, Real minSunElevation)
{
	// Fit to the terrain the camera can see. The frustum's own corners include the far
	// plane, thousands of units away and below the ground, which drags the fit off the map.
	AABoxClass visibleBox;
	if (TheTerrainRenderObject == nullptr || TheTerrainRenderObject->getMap() == nullptr ||
		!TheTerrainRenderObject->getMaximumVisibleBox(camera.Get_Frustum(), &visibleBox, TRUE))
	{
		return;
	}

	// Fit to where the camera's edge rays meet the ground, between the lowest and highest
	// visible terrain. The box itself is far larger than the ground on screen once the
	// camera tilts, and every unit of slack costs texel density.
	const Real groundHeights[2] =
	{
		visibleBox.Center.Z - visibleBox.Extent.Z,
		visibleBox.Center.Z + visibleBox.Extent.Z
	};

	const Vector3 *corners = camera.Get_Frustum_Corners();
	Vector3 groundPoints[8];
	Int pointCount = 0;

	for (Int h = 0; h < 2; ++h)
	{
		for (Int i = 0; i < 4; ++i)
		{
			groundPoints[pointCount++] = Ray_At_Height(corners[i], corners[i + 4], groundHeights[h]);
		}
	}

	Vector3 center(0.0f, 0.0f, 0.0f);
	for (Int i = 0; i < pointCount; ++i)
	{
		center += groundPoints[i];
	}
	center /= (Real)pointCount;

	// The stencil volumes aim each object at the sun's point. The map aims at the map's middle, since a ray that follows the view turns every shadow while scrolling.
	WorldHeightMap *heightMap = TheTerrainRenderObject->getMap();
	const Real border = (Real)heightMap->getBorderSizeInline();
	const Vector3 mapMiddle(
		(0.5f * (Real)(heightMap->getXExtent() - 1) - border) * MAP_XY_FACTOR,
		(0.5f * (Real)(heightMap->getYExtent() - 1) - border) * MAP_XY_FACTOR,
		0.0f);
	Vector3 lightDirection = mapMiddle - lightPosWorld;
	lightDirection.Normalize();

	// Shadow length is height over tan(elevation). Maps light their objects with low suns
	// that the stencil volumes shortened per object, which one shared sun cannot, so the sun
	// is lifted instead and every shadow shortens alike. Its heading is kept, and a sun
	// straight overhead has none to keep and is already above any floor.
	const Real minElevation = DEG_TO_RADF(minSunElevation);
	const Real horizontal = WWMath::Sqrt(lightDirection.X * lightDirection.X + lightDirection.Y * lightDirection.Y);
	if (-lightDirection.Z < WWMath::Sinf_Legacy(minElevation) && horizontal > WWMATH_EPSILON)
	{
		const Real scale = WWMath::Cosf_Legacy(minElevation) / horizontal;
		lightDirection.Set(lightDirection.X * scale, lightDirection.Y * scale, -WWMath::Sinf_Legacy(minElevation));
	}

	// Bounded in the light's plane, where ground along the sun's heading foreshortens, so no texels go to slack.
	Vector3 xAxis;
	Vector3 yAxis;
	Light_Axes(camera, lightDirection, &xAxis, &yAxis);

	// The ground below the camera, since the camera itself projects along the light far from it.
	Vector3 below = camera.Get_Position();
	below.Z = center.Z;

	const Vector3 *axes[2] = { &xAxis, &yAxis };
	Real middle[2];
	Real halfExtent[2];
	for (Int a = 0; a < 2; ++a)
	{
		Real lo = Vector3::Dot_Product(groundPoints[0] - center, *axes[a]);
		Real hi = lo;
		for (Int i = 1; i < pointCount; ++i)
		{
			const Real along = Vector3::Dot_Product(groundPoints[i] - center, *axes[a]);
			lo = WWMath::Min(lo, along);
			hi = WWMath::Max(hi, along);
		}
		const Real eye = Vector3::Dot_Product(below - center, *axes[a]);
		Fit_Interval(lo, hi, eye, &middle[a], &halfExtent[a]);
	}

	Real circle = 0.0f;
	for (Int i = 0; i < pointCount; ++i)
	{
		circle = WWMath::Max(circle, (groundPoints[i] - center).Length());
	}
	circle = WWMath::Clamp(circle, SHADOW_EXTENT_MIN, SHADOW_EXTENT_MAX);
	const Real softest = SHADOW_FILTER_SPACING_TEXELS * 2.0f * circle / SHADOW_FILTER_REFERENCE_RESOLUTION;
	const Real texelWorld = 2.0f * WWMath::Sqrt(halfExtent[0] * halfExtent[1]) / (Real)m_resolution;
	m_filterSpacing = WWMath::Clamp(softest / texelWorld, SHADOW_FILTER_SPACING_TEXELS, SHADOW_FILTER_SPACING_MAX_TEXELS);

	center += xAxis * middle[0] + yAxis * middle[1];

	// A moving sun turns the texel grid about its anchor, so a far anchor would sweep the grid under every shadow edge.
	if (m_hasViewFrustum && lightDirection != m_lightDirection)
	{
		m_gridAnchor = nearestGridPoint(center);
	}

	m_fittedHalfExtent.Set(halfExtent[0], halfExtent[1]);
	m_fittedCenter = center;
	m_lightDirection = lightDirection;
	m_lightX = xAxis;
	m_lightY = yAxis;
	m_viewFrustum = camera.Get_Frustum();
	m_lowestVisibleGround = groundHeights[0];
	m_hasViewFrustum = TRUE;

	computeSunViewProjection();
	updateCullCamera();

	// The coarser axis sets the bias, since one depth bias must cover the larger texel side or that axis speckles.
	const Real worldPerTexel = (2.0f * WWMath::Max(halfExtent[0], halfExtent[1])) / (Real)m_resolution;
	const Real depthRange = SHADOW_FAR - SHADOW_NEAR;
	m_depthBias = (SHADOW_RECEIVER_BIAS_TEXELS * worldPerTexel) / depthRange;
	m_casterDepthBias = (SHADOW_CASTER_BIAS_TEXELS * worldPerTexel) / depthRange;
}

Real W3DShadowMap::getCasterSlopeBias()
{
	return SHADOW_CASTER_SLOPE_BIAS;
}

Bool W3DShadowMap::isCasterInRange(const SphereClass& bounds) const
{
	// The map is a box along the light, so a caster reaches it when its bounds overlap the fitted rectangle.
	const Vector3 offset = bounds.Center - m_fittedCenter;
	return WWMath::Fabs(Vector3::Dot_Product(offset, m_lightX)) <= m_fittedHalfExtent.X + bounds.Radius &&
		WWMath::Fabs(Vector3::Dot_Product(offset, m_lightY)) <= m_fittedHalfExtent.Y + bounds.Radius;
}

Bool W3DShadowMap::isCasterShadowInView(const SphereClass& bounds) const
{
	if (!m_hasViewFrustum || m_lightDirection.Z >= 0.0f)
	{
		return TRUE;
	}

	// Anything the shadow can land on lies along the light between the caster and the
	// lowest visible ground, so the bounds swept that far must touch the view frustum.
	const Vector3 &start = bounds.Center;
	Vector3 end = start;
	const Real drop = start.Z + bounds.Radius - m_lowestVisibleGround;
	if (drop > 0.0f)
	{
		end += m_lightDirection * (drop / -m_lightDirection.Z);
	}

	for (Int i = 0; i < 6; ++i)
	{
		const PlaneClass &plane = m_viewFrustum.Planes[i];
		const Real startDistance = Vector3::Dot_Product(start, plane.N) - plane.D;
		const Real endDistance = Vector3::Dot_Product(end, plane.N) - plane.D;
		if (startDistance > bounds.Radius && endDistance > bounds.Radius)
		{
			return FALSE;
		}
	}
	return TRUE;
}

void W3DShadowMap::setShadowColor(UnsignedInt argb)
{
	Real alpha;
	GameGetColorComponentsReal(argb, &m_shadowColor.X, &m_shadowColor.Y, &m_shadowColor.Z, &alpha);
}

Bool W3DShadowMap::bindReceiver(Int stage) const
{
	D3DMATRIX worldToMap;
	if (!bindWorldReceiver(stage, worldToMap))
	{
		return FALSE;
	}

	// Camera space back to world, then onto the map.
	// The view is read from the device, because every invalidate zeroes the wrapper's copy
	// and receivers drawn after the terrain would otherwise invert a zero matrix.
	D3DMATRIX view;
	DX8Wrapper::_Get_DX8_Transform(D3DTS_VIEW, view);

	D3DMATRIX inverseView;
	float det;
	Invert_D3DMATRIX(inverseView, &det, view);

	D3DMATRIX textureTransform = inverseView * worldToMap;
	DX8Wrapper::_Set_DX8_Transform((D3DTRANSFORMSTATETYPE)(D3DTS_TEXTURE0 + stage), textureTransform);

	DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_TEXCOORDINDEX, D3DTSS_TCI_CAMERASPACEPOSITION);
	DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_COUNT4);

	const Vector4 params = getReceiverParams();
	DX8Wrapper::Set_Pixel_Shader_Constant(0, &params, 1);

	const Vector4 color = getReceiverColor();
	DX8Wrapper::Set_Pixel_Shader_Constant(4, &color, 1);

	return TRUE;
}

Vector4 W3DShadowMap::getReceiverParams() const
{
	return Vector4(1.0f / (Real)m_resolution, m_depthBias, CloudsBlockSun ? 1.0f : 0.0f, m_filterSpacing);
}

Vector4 W3DShadowMap::getReceiverColor() const
{
	return Vector4(m_shadowColor.X, m_shadowColor.Y, m_shadowColor.Z, 1.0f);
}

Bool W3DShadowMap::bindWorldReceiver(Int stage, D3DMATRIX& worldToMap) const
{
	if (!m_hasDepth || ShadowDebugMode == SHADOW_DEBUG_DEPTH_ONLY)
	{
		return FALSE;
	}

	TextureBaseClass *texture = (m_depthMode == DEPTH_MODE_HARDWARE)
		? (TextureBaseClass *)m_depthTarget : (TextureBaseClass *)m_colorTarget;

	// Bound through the wrapper so its texture cache stays true for whatever draws next,
	// since a receiver pass can run between two ordinary passes with no invalidate. The
	// first call forces the change through when the map is already the cached texture,
	// and it is applied now because applying a texture also applies its own sampler state.
	DX8Wrapper::Set_Texture(stage, nullptr);
	DX8Wrapper::Set_Texture(stage, texture);
	DX8Wrapper::Apply_Render_State_Changes();

	DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
	DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
	DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_MIPFILTER, D3DTEXF_NONE);

	// Linear filtering on a depth texture is what gives the hardware path its PCF. The
	// packed path filters by hand, since blending packed channels corrupts the depth.
	const DWORD filter = (m_depthMode == DEPTH_MODE_HARDWARE) ? D3DTEXF_LINEAR : D3DTEXF_POINT;
	DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_MINFILTER, filter);
	DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_MAGFILTER, filter);

	// World into the sun's clip space, then onto the map. The half texel lines D3D9's
	// texel centres up with the pixels the depth pass wrote.
	const float halfTexel = 0.5f / (float)m_resolution;

	D3DMATRIX toMap;
	Set_D3DMATRIX_Identity(toMap);
	toMap.m[0][0] = 0.5f;
	toMap.m[1][1] = -0.5f;
	toMap.m[3][0] = 0.5f + halfTexel;
	toMap.m[3][1] = 0.5f + halfTexel;

	worldToMap = To_D3DMATRIX(m_sunViewProj) * toMap;
	return TRUE;
}

void W3DShadowMap::unbindReceiver(Int stage) const
{
	DX8Wrapper::Set_Texture(stage, nullptr);
	DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
	DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_TEXCOORDINDEX, D3DTSS_TCI_PASSTHRU | stage);
}

Bool W3DShadowMap::canMultiplyReceive() const
{
	return m_hasDepth && W3DShaderManager::getShaderPasses(W3DShaderManager::ST_SHADOW_MULTIPLY) != 0;
}

MaterialPassClass* W3DShadowMap::getReceivePass()
{
	if (!canMultiplyReceive() || m_screenReceiver)
	{
		return nullptr;
	}
	return &m_receivePass;
}

// Needs the hardware map for its sampler compare, a stencil for the object mark, and the scene's depth as a texture, which multisampling rules out.
Bool W3DShadowMap::canUseScreenReceiver()
{
#if defined(BUILD_WITH_D3D9)
	if (!ScreenShadowEnabled || m_depthMode != DEPTH_MODE_HARDWARE || !Renderer::Has_Stencil() ||
		DX8Wrapper::Peek_Scene_Depth_Texture() == nullptr)
	{
		return FALSE;
	}
	if (!m_screenShaderLoaded)
	{
		m_screenShaderLoaded = TRUE;
		if (!W3DShaderManager::supportsPixelShader2a() ||
			FAILED(W3DShaderManager::LoadAndCreateD3DShader("shaders\\screenshadow.pso", nullptr, 0, false, &m_screenShader)))
		{
			m_screenShader = 0;
		}

		// Without the cloud variant, objects take the shadow alone.
		if (m_screenShader == 0 ||
			FAILED(W3DShaderManager::LoadAndCreateD3DShader("shaders\\screenshadowcloud.pso", nullptr, 0, false, &m_screenCloudShader)))
		{
			m_screenCloudShader = 0;
		}
		RENDER_LOG(("W3DShadowMap: full-screen receiver %s", m_screenShader != 0 ? "on" : "unavailable"));
	}
	return m_screenShader != 0;
#else
	return FALSE;
#endif
}

void W3DShadowMap::renderScreenReceiver(RenderInfoClass& rinfo)
{
#if defined(BUILD_WITH_D3D9)
	IDirect3DTexture8 *depthTexture = DX8Wrapper::Peek_Scene_Depth_Texture();
	if (!m_screenReceiver || depthTexture == nullptr)
	{
		return;
	}

	// Only while the scene's depth is the bound one, which leaves out reflections.
	// It stays bound for its stencil, which INTZ allows while depth writes are off.
	IDirect3DDevice8 *device = DX8Wrapper::_Get_D3D_Device8();
	IDirect3DSurface8 *bound = nullptr;
	if (FAILED(device->GetDepthStencilSurface(&bound)) || bound == nullptr)
	{
		return;
	}
	const Bool sceneDepth = (bound == DX8Wrapper::Peek_Scene_Depth_Surface());
	bound->Release();
	if (!sceneDepth)
	{
		return;
	}

	rinfo.Camera.Apply();
	DX8Wrapper::Apply_Render_State_Changes();
	D3DMATRIX view;
	D3DMATRIX projection;
	DX8Wrapper::_Get_DX8_Transform(D3DTS_VIEW, view);
	DX8Wrapper::_Get_DX8_Transform(D3DTS_PROJECTION, projection);

	// The depth buffer shares the target's pixels, so the viewport maps onto it whatever the target's size.
	D3DSURFACE_DESC depthDesc;
	depthTexture->GetLevelDesc(0, &depthDesc);
	const Vector4 depthMap = W3DShaderManager::getClipToTargetMapping((Real)depthDesc.Width, (Real)depthDesc.Height);

	// Depth texture uv to the camera's clip space, then back through the projection to camera space.
	D3DMATRIX uvToClip;
	Set_D3DMATRIX_Identity(uvToClip);
	uvToClip.m[0][0] = 1.0f / depthMap.X;
	uvToClip.m[1][1] = 1.0f / depthMap.Y;
	uvToClip.m[3][0] = -depthMap.Z / depthMap.X;
	uvToClip.m[3][1] = -depthMap.W / depthMap.Y;
	D3DMATRIX unproject;
	D3DMATRIX inverseView;
	float det;
	Invert_D3DMATRIX(unproject, &det, projection);
	Invert_D3DMATRIX(inverseView, &det, view);
	const D3DMATRIX toView = uvToClip * unproject;

	// The cloud map reads the scene's view, so it binds before the quad's identity transforms.
	D3DMATRIX cameraToCloud;
	const Bool clouded = m_screenCloudShader != 0 && W3DShaderManager::bindCloudMap(2, cameraToCloud);

	DX8Wrapper::Set_Texture(0, nullptr);
	DX8Wrapper::Set_Texture(1, nullptr);
	VertexMaterialClass *material = VertexMaterialClass::Get_Preset(VertexMaterialClass::PRELIT_DIFFUSE);
	DX8Wrapper::Set_Material(material);
	REF_PTR_RELEASE(material);
	Matrix4x4 identity(true);
	Renderer::Set_World_Identity();
	Renderer::Set_View_Identity();
	Renderer::Set_Transform(RenderTransform_Projection, identity);
	ShaderClass multiply = ShaderClass::_PresetMultiplicative2DShader;
	multiply.Set_Cull_Mode(ShaderClass::CULL_MODE_DISABLE);
	DX8Wrapper::Set_Shader(multiply);

	// Applies the state above with the map's own sampler state.
	D3DMATRIX worldToMap;
	const Bool mapped = bindWorldReceiver(1, worldToMap);
	const D3DMATRIX toMap = inverseView * worldToMap;

	// The device is read because the wrapper's cache can hold a placeholder after an invalidate.
	DWORD depthTest = D3DZB_TRUE;
	DWORD stencil = FALSE;
	device->GetRenderState(D3DRS_ZENABLE, &depthTest);
	device->GetRenderState(D3DRS_STENCILENABLE, &stencil);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZENABLE, TRUE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZFUNC, D3DCMP_ALWAYS);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZWRITEENABLE, FALSE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ALPHATESTENABLE, FALSE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_FOGENABLE, FALSE);

	// Only the pixels the object flushes marked. The ground, roads and bridges shadow themselves.
	DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILENABLE, TRUE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILFUNC, D3DCMP_EQUAL);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILREF, SCREEN_RECEIVER_STENCIL_BIT);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILMASK, SCREEN_RECEIVER_STENCIL_BIT);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILWRITEMASK, 0);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILPASS, D3DSTENCILOP_KEEP);

	// Depth reads stay point sampled, so a pixel takes its own surface and not a blend across an edge.
	DX8Wrapper::Set_DX8_Texture_Stage_State(0, D3DTSS_MINFILTER, D3DTEXF_POINT);
	DX8Wrapper::Set_DX8_Texture_Stage_State(0, D3DTSS_MAGFILTER, D3DTEXF_POINT);
	DX8Wrapper::Set_DX8_Texture_Stage_State(0, D3DTSS_MIPFILTER, D3DTEXF_NONE);
	DX8Wrapper::Set_DX8_Texture_Stage_State(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
	DX8Wrapper::Set_DX8_Texture_Stage_State(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
	DX8Wrapper::Set_DX8_Texture_Stage_State(0, D3DTSS_TEXCOORDINDEX, 0);
	DX8Wrapper::Set_DX8_Texture_Stage_State(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);

	if (mapped)
	{
		device->SetTexture(0, depthTexture);
		DX8Wrapper::Set_Pixel_Shader(clouded ? m_screenCloudShader : m_screenShader);

		const Vector4 params = getReceiverParams();
		const Vector4 color = getReceiverColor();
		DX8Wrapper::Set_Pixel_Shader_Constant(0, &params, 1);
		DX8Wrapper::Set_Pixel_Shader_Constant(4, &color, 1);
		DX8Wrapper::Set_Pixel_Shader_Constant(5, &toView, 4);
		DX8Wrapper::Set_Pixel_Shader_Constant(9, &toMap, 4);
		if (clouded)
		{
			const D3DMATRIX &c = cameraToCloud;
			const Vector4 cloudColumns[2] =
			{
				Vector4(c.m[0][0], c.m[1][0], c.m[2][0], c.m[3][0]),
				Vector4(c.m[0][1], c.m[1][1], c.m[2][1], c.m[3][1])
			};
			DX8Wrapper::Set_Pixel_Shader_Constant(13, cloudColumns, 2);
		}
		W3DShaderManager::drawClipQuad(depthMap);
	}

	DX8Wrapper::Set_Pixel_Shader(0);
	device->SetTexture(0, nullptr);
	DX8Wrapper::Set_Texture(1, nullptr);
	DX8Wrapper::Set_Texture(2, nullptr);
	DX8Wrapper::Set_Vertex_Buffer(nullptr);
	DX8Wrapper::Set_Index_Buffer(nullptr, 0);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZENABLE, depthTest);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILENABLE, stencil);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILMASK, 0xffffffff);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILWRITEMASK, 0xffffffff);

	// Blend, depth compare, alpha test, fog and cull are ShaderClass state, so the next shader set restores them in full.
	ShaderClass::Invalidate();
	rinfo.Camera.Apply();

	// The camera's view is deferred, and rivers invalidate the wrapper before drawing, which would drop it.
	DX8Wrapper::Apply_Render_State_Changes();
#else
	(void)rinfo;
#endif
}

void W3DShadowReceiveMaterialPassClass::Install_Materials() const
{
	W3DShaderManager::setShader(W3DShaderManager::ST_SHADOW_MULTIPLY, W3DShaderManager::SHADOW_MULTIPLY_PASS_CLOUDS);
}

void W3DShadowReceiveMaterialPassClass::UnInstall_Materials() const
{
	W3DShaderManager::resetShader(W3DShaderManager::ST_SHADOW_MULTIPLY);
}

// The caster lists live in the Zero Hour shadow managers, so Generals keeps its legacy
// shadows and this pass does nothing there.
void W3DShadowMap::renderDepthPass(RenderInfoClass& rinfo)
{
#if RTS_ZEROHOUR
	if (!isAvailable() || W3DShaderManager::getShaderPasses(W3DShaderManager::ST_SHADOW_DEPTH) == 0)
	{
		return;
	}

	// One level of render target nesting is all the wrapper allows, so this pass must
	// not run inside another one.
	if (DX8Wrapper::Is_Render_To_Texture())
	{
		return;
	}

	if (m_nullTarget != nullptr)
	{
		IDirect3DSurface8 *depthSurface = m_depthTarget->Get_D3D_Surface_Level();
		DX8Wrapper::Set_Render_Target(m_nullTarget, depthSurface);
		depthSurface->Release();
	}
	else if (m_packedDepth != nullptr)
	{
		IDirect3DSurface8 *colorSurface = m_colorTarget->Get_D3D_Surface_Level();
		DX8Wrapper::Set_Render_Target(colorSurface, m_packedDepth);
		colorSurface->Release();
	}
	else
	{
		DX8Wrapper::Set_Render_Target_With_Z(m_colorTarget, m_depthTarget);
	}

	// A null colour target has nothing to clear.
	Renderer::Clear(m_nullTarget == nullptr, true, Vector3(1.0f, 1.0f, 1.0f), 1.0f);

	// Stencil is outside ShaderClass, so it is the one piece of inherited state that
	// could reject casters. Read from the device because the wrapper's cache holds a
	// sentinel after every invalidate, and restoring that would switch stencil on.
	DWORD stencilEnable = FALSE;
	DX8Wrapper::_Get_D3D_Device8()->GetRenderState(D3DRS_STENCILENABLE, &stencilEnable);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILENABLE, FALSE);

	// Fixed-function casters and the instancing and skinning shaders all read the sun from these.
	Renderer::Set_Transform(RenderTransform_View, m_sunView);
	Renderer::Set_Transform(RenderTransform_Projection, m_sunProjection);

	// A mesh with a sort level would otherwise go onto the static sort list and be
	// drawn a second time in the main scene.
	const bool staticSortLists = WW3D::Are_Static_Sort_Lists_Enabled();
	WW3D::Enable_Static_Sort_Lists(false);

	// Casters draw with their own textures and shaders so cutouts keep their shape. The
	// depth shader overrides the rest of each shader's state for as long as it is set.
	RenderInfoClass sunInfo(*m_cullCamera);
	W3DShaderManager::setShader(W3DShaderManager::ST_SHADOW_DEPTH, 0);

	// The depth pass draws both faces, so a piece facing away from the sun still casts.
	MeshClass::Facing_Cull_Enabled = false;

	// Aligned and oriented casters face this view. The renderer still holds the last scene's camera,
	// which WorldBuilder's top-view captures release before the next one renders.
	TheDX8MeshRenderer.Set_Camera(&rinfo.Camera);

	memset(&m_casterStats, 0, sizeof(m_casterStats));

	// Set from the casters' own renders to the sorter's flush, since both renderers skip draws that cast nothing.
	DX8MeshRendererClass::Set_Stats_Scene(DX8InstancingStatsStruct::SCENE_SHADOW_DEPTH);

	// Each list casts only while its option is on, as the legacy shadows check every frame.
	if (TheW3DVolumetricShadowManager != nullptr && TheGlobalData->m_useShadowVolumes)
	{
		TheW3DVolumetricShadowManager->renderShadowMapCasters(sunInfo);
	}

	if (TheW3DProjectedShadowManager != nullptr && TheGlobalData->m_useShadowDecals)
	{
		TheW3DProjectedShadowManager->renderShadowMapCasters(sunInfo);
	}

	// Sampled rather than every pass, so a whole match stays readable.
	static Int passCount = 0;
	if (passCount % 300 == 0 && passCount <= 300 * 15)
	{
		RENDER_LOG(("W3DShadowMap: pass %d drew %d, dropped %d disabled %d hidden %d shrouded %d out of range %d out of view, centre (%.0f, %.0f, %.0f) half extent %.0f x %.0f",
			passCount, m_casterStats.drawn, m_casterStats.disabled, m_casterStats.hidden,
			m_casterStats.shrouded, m_casterStats.outOfRange, m_casterStats.outOfView,
			m_fittedCenter.X, m_fittedCenter.Y, m_fittedCenter.Z, m_fittedHalfExtent.X, m_fittedHalfExtent.Y));
	}
	++passCount;

	// Kept tasks would replay into the bloom target alongside the main pass's.
	const bool bloomCapture = DX8MeshRendererClass::Is_Bloom_Capture_Enabled();
	DX8MeshRendererClass::Enable_Bloom_Capture(false);
	TheDX8MeshRenderer.Flush_Solid_Casters(sunInfo);
	TheDX8MeshRenderer.Flush();
	DX8MeshRendererClass::Enable_Bloom_Capture(bloomCapture);

	// Sorted meshes, often foliage, were deferred rather than drawn. Flushed here they
	// draw into the map with the sun's matrices, and not into the main view later.
	SortingRendererClass::Flush();
	DX8MeshRendererClass::Set_Stats_Scene(DX8InstancingStatsStruct::SCENE_MAIN);
	MeshClass::Facing_Cull_Enabled = true;

	// Terrain casts too, so cliffs and hills shadow the ground below them. It receives its
	// own depth as a result, which the casters' slope-scaled bias keeps from speckling.
	if (TheTerrainRenderObject != nullptr)
	{
		TheTerrainRenderObject->renderShadowMapCaster(m_cullCamera->Get_Frustum());

		// Bridges draw from the terrain's own buffer rather than as scene objects, so no caster list holds them.
		if (TheTerrainRenderObject->getBridgeBuffer() != nullptr)
		{
			TheTerrainRenderObject->getBridgeBuffer()->renderShadowMapCaster();
		}
	}

	W3DShaderManager::resetShader(W3DShaderManager::ST_SHADOW_DEPTH);

	WW3D::Enable_Static_Sort_Lists(staticSortLists);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILENABLE, stencilEnable);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_COLORWRITEENABLE, 0x0000000f);
	DX8Wrapper::Set_Render_Target((IDirect3DSurface8 *)nullptr);
	DX8Wrapper::Invalidate_Cached_Render_States();

	// Restores the viewport, view and projection the scene was rendering with.
	rinfo.Camera.Apply();

	// Depth-only debugging leaves the map unreceived and the legacy shadows in place.
	m_hasDepth = (ShadowDebugMode != SHADOW_DEBUG_DEPTH_ONLY);
	m_screenReceiver = m_hasDepth && canUseScreenReceiver();
#else
	(void)rinfo;
#endif
}

void W3DShadowMap::updateCullCamera()
{
	// The map's axes, with X flipped because a camera looks down its own -Z and must stay right-handed.
	const Vector3 &center = m_fittedCenter;
	const Vector2 &halfExtent = m_fittedHalfExtent;
	const Vector3 &lightDirection = m_lightDirection;
	const Vector3 &xAxis = m_lightX;
	const Vector3 &yAxis = m_lightY;

	const Vector3 position = center - lightDirection * (SHADOW_FAR * 0.5f + SHADOW_CULL_DISTANCE);

	Matrix3D transform(
		-xAxis.X, yAxis.X, -lightDirection.X, position.X,
		-xAxis.Y, yAxis.Y, -lightDirection.Y, position.Y,
		-xAxis.Z, yAxis.Z, -lightDirection.Z, position.Z);

	m_cullCamera->Set_Transform(transform);
	m_cullCamera->Set_Clip_Planes(SHADOW_CULL_DISTANCE + SHADOW_NEAR, SHADOW_CULL_DISTANCE + SHADOW_FAR);

	// The frustum widens with distance, so covering the map at the near plane covers it throughout. A texel of margin takes in the projection's snap.
	const Real margin = 1.0f + 2.0f / (Real)m_resolution;
	const Vector2 viewPlane = halfExtent * (margin / (SHADOW_CULL_DISTANCE + SHADOW_NEAR));
	m_cullCamera->Set_View_Plane(-viewPlane, viewPlane);
}

// Reads the last fit, so the grid keeps its place when the anchor moves here.
Vector3 W3DShadowMap::nearestGridPoint(const Vector3& point) const
{
	const Vector3 offset = point - m_gridAnchor;
	const Real texelX = 2.0f * m_fittedHalfExtent.X / (Real)m_resolution;
	const Real texelY = 2.0f * m_fittedHalfExtent.Y / (Real)m_resolution;
	const Real x = WWMath::Floorf(Vector3::Dot_Product(offset, m_lightX) / texelX + 0.5f) * texelX;
	const Real y = WWMath::Floorf(Vector3::Dot_Product(offset, m_lightY) / texelY + 0.5f) * texelY;
	return m_gridAnchor + m_lightX * x + m_lightY * y + m_lightDirection * Vector3::Dot_Product(offset, m_lightDirection);
}

void W3DShadowMap::computeSunViewProjection()
{
	// Look at the fitted centre from far enough back that the whole depth range is
	// in front of the near plane.
	Vector3 eye = m_fittedCenter - m_lightDirection * (SHADOW_FAR * 0.5f);
	const Vector2 &halfExtent = m_fittedHalfExtent;

	const Vector3 &xAxis = m_lightX;
	const Vector3 &yAxis = m_lightY;
	const Vector3 &zAxis = m_lightDirection;

	m_sunView[0].Set(xAxis.X, xAxis.Y, xAxis.Z, -Vector3::Dot_Product(xAxis, eye));
	m_sunView[1].Set(yAxis.X, yAxis.Y, yAxis.Z, -Vector3::Dot_Product(yAxis, eye));
	m_sunView[2].Set(zAxis.X, zAxis.Y, zAxis.Z, -Vector3::Dot_Product(zAxis, eye));
	m_sunView[3].Set(0.0f, 0.0f, 0.0f, 1.0f);

	// Orthographic projection into the [0,1] depth range D3D expects.
	const Real invRange = 1.0f / (SHADOW_FAR - SHADOW_NEAR);

	m_sunProjection.Make_Identity();
	m_sunProjection[0][0] = 1.0f / halfExtent.X;
	m_sunProjection[1][1] = 1.0f / halfExtent.Y;
	m_sunProjection[2][2] = invRange;
	m_sunProjection[2][3] = -SHADOW_NEAR * invRange;

	// Snap the anchor to a whole texel so the texel grid stays fixed to the world.
	// Without this, sub-texel drift while scrolling makes every shadow edge shimmer. The
	// fitted centre cannot be the snap point, because it always projects to zero.
	Matrix4x4 unsnapped = m_sunProjection * m_sunView;
	Vector4 projected = unsnapped * Vector4(m_gridAnchor.X, m_gridAnchor.Y, m_gridAnchor.Z, 1.0f);

	const Real halfMap = 0.5f * (Real)m_resolution;

	Real x = projected.X * halfMap;
	Real y = projected.Y * halfMap;

	// Exact in the projection because it is orthographic and the view's last row is
	// (0,0,0,1), so the offset lands unchanged on every projected point.
	m_sunProjection[0][3] += (WWMath::Floorf(x + 0.5f) - x) / halfMap;
	m_sunProjection[1][3] += (WWMath::Floorf(y + 0.5f) - y) / halfMap;

	m_sunViewProj = m_sunProjection * m_sunView;
}
