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

// FILE: Water.h //////////////////////////////////////////////////////////////////////////////////
// Author: Colin Day, December 2001
// Desc:   Water settings
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

// INLCLUDES //////////////////////////////////////////////////////////////////////////////////////
#include "Common/GameType.h"
#include "Common/Overridable.h"
#include "Common/Override.h"

//-------------------------------------------------------------------------------------------------
struct FieldParse;

//-------------------------------------------------------------------------------------------------
/** This structures keeps the settings for how our water will look */
//-------------------------------------------------------------------------------------------------
class WaterSetting
{

public:

	WaterSetting();
	virtual ~WaterSetting();

	/// Get the INI parsing table for loading
	const FieldParse *getFieldParse() { return m_waterSettingFieldParseTable; }

	static const FieldParse m_waterSettingFieldParseTable[];		///< the parse table for INI definition
	AsciiString m_skyTextureFile;
	AsciiString m_waterTextureFile;
	Int m_waterRepeatCount;
	Real m_skyTexelsPerUnit;	//texel density of sky plane (higher value repeats texture more).
	RGBAColorInt m_vertex00Diffuse;
	RGBAColorInt m_vertex10Diffuse;
	RGBAColorInt m_vertex11Diffuse;
	RGBAColorInt m_vertex01Diffuse;
	RGBAColorInt m_waterDiffuseColor;
	RGBAColorInt m_transparentWaterDiffuse;
	Real m_uScrollPerMs;
	Real m_vScrollPerMs;

};

//-------------------------------------------------------------------------------------------------
/** This structure keeps the transparency and vertex settings, which are the same regardless of the
		time of day. They can be overridden on a per-map basis. */
//-------------------------------------------------------------------------------------------------
class WaterTransparencySetting : public Overridable
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( WaterTransparencySetting, "WaterTransparencySetting"  )

	public:
		Real m_transparentWaterDepth;
		Real m_minWaterOpacity;
		RGBColor m_standingWaterColor;
		RGBColor m_radarColor;
		Bool m_additiveBlend;
		AsciiString m_standingWaterTexture;

		AsciiString m_skyboxTextureN;
		AsciiString m_skyboxTextureE;
		AsciiString m_skyboxTextureS;
		AsciiString m_skyboxTextureW;
		AsciiString m_skyboxTextureT;

		// Shader water (D3D9 with Smooth Water on)
		Real m_shaderWaterReflection;	///< scales the Fresnel sky reflection
		Real m_shaderWaterSpecular;		///< scales the sun glint
		Real m_shaderWaterSpecularSpread;	///< widens the sun glint, so it shows at more view angles
		Bool m_shaderWaterVirtualSun;	///< glints off a sun ahead of the camera instead of the map's sun
		Real m_shaderWaterRefraction;	///< how far the waves bend the seabed, in screen fractions
		Real m_shaderWaterWaveScale;	///< world units one wave tile covers
		Real m_shaderWaterWaveStrength;	///< steepness of the waves, and their height on shader model 3 cards
		Real m_shaderWaterFoamDepth;	///< depth where shore foam fades out
		Real m_shaderWaterFoamStrength;	///< scales the foam's brightness
		Real m_shaderWaterShoreFoamDepth;	///< depth the shoreline foam band reaches at the top of its surge
		Real m_shaderWaterShoreFoamSurge;	///< share of the shoreline foam band the surge pulls back
		Real m_shaderWaterClarity;		///< scales TransparentWaterDepth, higher sees deeper
		Real m_shaderWaterOpacity;		///< opacity of deep water, 0 takes TransparentWaterMinOpacity
		Real m_shaderWaterMurk;			///< how much silt blurs and covers the seabed, 0 turns it off
		RGBColor m_shaderWaterDeepColor;	///< colour of deep water, negative takes the lagoon's
		RGBColor m_shaderWaterShallowColor;	///< colour of shallow water and of the glow in the crests, negative takes the lagoon's
		Real m_shaderWaterCaustics;		///< brightness of the caustics on the seabed, 0 turns them off
		Real m_shaderWaterCrestGlow;	///< how much of the shallow colour shows in the tall crests
		Real m_shaderWaterWhitecaps;	///< foam on the highest crests of deep water, 0 turns it off
		Real m_shaderWaterWaveShading;	///< how much the waves light and shade the water's own colour
		Real m_shaderWaterSparkle;		///< brightness of the small sun sparkles, 0 turns them off
		Real m_shaderWaterTexturePattern;	///< how much of the water texture's pattern shows over the water colour, 0 to 1
		Real m_shaderWaterTextureTint;	///< how far the water texture's average hue tints the water colour, 0 to 1
		Bool m_shaderWaterTextureTintBrightness;	///< the tint also carries the texture's brightness
		Bool m_shaderWaterFullDepthColor;	///< the deep colour sits at the map's deepest water
		Bool m_shaderWaterAutoMeasure;	///< calms water enclosed by land by its distance from shore; water reaching the map's edge is open sea
		Real m_shaderWaterOpenReach;		///< world units from shore at which water counts as open
		Real m_shaderWaterEnclosedCalm;	///< how much calmer enclosed water is than open water, 0 to 1
		Bool m_shaderWaterZoomCompensation;	///< keeps the ripples and sun specks as they look up close at any zoom and camera pitch
		Bool m_shaderWaterClearReflections;	///< shadows leave the sky and mirrored scene in the water as bright as around them
		Bool m_shaderWaterSoftShadows;	///< shadows in the water blur with depth and sway with the ripples
		Real m_shaderWaterSwellHeight;	///< height of the vertex waves, 0 turns them off
		Real m_shaderWaterSwellScale;	///< world units one swell tile covers
		Real m_shaderWaterSwellSpeed;	///< world units a second the swell drifts
		Real m_shaderWaterPlanarDistortion;	///< how far the waves bend the mirrored scene, in screen fractions
		Real m_shaderWaterPlanarStrength;	///< reflection the mirrored scene adds on top of the Fresnel term
		Real m_shaderWaterStochasticSize;	///< world units between the centres of hex cells with random texture offsets, 0 turns them off
		Bool m_shaderWaterStochasticSeabed;	///< hex cells also hide the tiling of the terrain under standing water
		Bool m_isWater;					///< FALSE draws the old water without shaders, for lava and the like
		Int m_waterAnimationFps;		///< most steps a second the water moves in, 30 to 60, 0 moves it every frame

	public:
		WaterTransparencySetting()
		{
			m_transparentWaterDepth = 1.0f;
			m_minWaterOpacity = 1.0f;
			m_standingWaterColor.red = 200.0f / 255.0f;
			m_standingWaterColor.green = 200.0f / 255.0f;
			m_standingWaterColor.blue = 160.0f / 255.0f;
			m_radarColor.red = 0.55f;
			m_radarColor.green = 0.55f;
			m_radarColor.blue = 1.0f;
			m_standingWaterTexture = "TWWater01.tga";
			m_additiveBlend = FALSE;

			m_skyboxTextureN = "TSMorningN.tga";
			m_skyboxTextureE = "TSMorningE.tga";
			m_skyboxTextureS = "TSMorningS.tga";
			m_skyboxTextureW = "TSMorningW.tga";
			m_skyboxTextureT = "TSMorningT.tga";

			m_shaderWaterReflection = 1.0f;
			m_shaderWaterSpecular = 1.0f;
			m_shaderWaterSpecularSpread = 0.1f;
			m_shaderWaterVirtualSun = TRUE;
			m_shaderWaterRefraction = 0.015f;
			m_shaderWaterWaveScale = 450.0f;
			m_shaderWaterWaveStrength = 0.95f;
			m_shaderWaterFoamDepth = 2.0f;
			m_shaderWaterFoamStrength = 0.15f;
			m_shaderWaterShoreFoamDepth = 3.0f;
			m_shaderWaterShoreFoamSurge = 0.4f;
			m_shaderWaterClarity = 0.7f;
			m_shaderWaterOpacity = 0.95f;
			m_shaderWaterMurk = 0.05f;
			m_shaderWaterDeepColor.red = -1.0f;
			m_shaderWaterDeepColor.green = -1.0f;
			m_shaderWaterDeepColor.blue = -1.0f;
			m_shaderWaterShallowColor.red = -1.0f;
			m_shaderWaterShallowColor.green = -1.0f;
			m_shaderWaterShallowColor.blue = -1.0f;
			m_shaderWaterCaustics = 0.8f;
			m_shaderWaterCrestGlow = 0.35f;
			m_shaderWaterWhitecaps = 0.9f;
			m_shaderWaterWaveShading = 1.15f;
			m_shaderWaterSparkle = 1.0f;
			m_shaderWaterTexturePattern = 0.24f;
			m_shaderWaterTextureTint = 0.46f;
			m_shaderWaterTextureTintBrightness = TRUE;
			m_shaderWaterFullDepthColor = TRUE;
			m_shaderWaterAutoMeasure = FALSE;
			m_shaderWaterOpenReach = 371.0f;
			m_shaderWaterEnclosedCalm = 0.8f;
			m_shaderWaterZoomCompensation = FALSE;
			m_shaderWaterClearReflections = TRUE;
			m_shaderWaterSoftShadows = TRUE;
			m_shaderWaterSwellHeight = 0.0f;
			m_shaderWaterSwellScale = 700.0f;
			m_shaderWaterSwellSpeed = 30.0f;
			m_shaderWaterPlanarDistortion = 0.025f;
			m_shaderWaterPlanarStrength = 0.3f;
			m_shaderWaterStochasticSize = 502.0f;
			m_shaderWaterStochasticSeabed = TRUE;
			m_isWater = TRUE;
			m_waterAnimationFps = 30;
		}

		static const FieldParse m_waterTransparencySettingFieldParseTable[];		///< the parse table for INI definition

		/// Get the INI parsing table for loading
		const FieldParse *getFieldParse() const { return m_waterTransparencySettingFieldParseTable; }
};

EMPTY_DTOR(WaterTransparencySetting)

// EXTERNAL ///////////////////////////////////////////////////////////////////////////////////////
extern WaterSetting WaterSettings[ TIME_OF_DAY_COUNT ];

extern OVERRIDE<WaterTransparencySetting> TheWaterTransparency;

/// Parses a water INI file again into the water settings, and into each map override's keys the map left alone. Throws on bad data.
void reloadWaterINI( const AsciiString& filename );
