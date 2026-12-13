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

// FILE: Water.cpp ////////////////////////////////////////////////////////////////////////////////
// Author: Colin Day, December 2001
// Desc:   Map water settings
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/Water.h"
#include "Common/INI.h"

// GLOBALS ////////////////////////////////////////////////////////////////////////////////////////
WaterSetting WaterSettings[ TIME_OF_DAY_COUNT ];
OVERRIDE<WaterTransparencySetting> TheWaterTransparency = nullptr;

// PRIVATE DATA ///////////////////////////////////////////////////////////////////////////////////

// Keys whose tuning is fixed in the renderer still load, so older Water.ini and map.ini files keep working.
static void parseRetiredKey( INI *ini, void * /*instance*/, void * /*store*/, const void * /*userData*/ )
{
	while( ini->getNextTokenOrNull() != nullptr )
	{
	}
}

const FieldParse WaterSetting::m_waterSettingFieldParseTable[] =
{

	{ "SkyTexture",									INI::parseAsciiString,			nullptr, offsetof( WaterSetting, m_skyTextureFile ) },
	{ "WaterTexture",								INI::parseAsciiString,			nullptr, offsetof( WaterSetting, m_waterTextureFile ) },
  { "Vertex00Color",							INI::parseRGBAColorInt,			nullptr, offsetof( WaterSetting, m_vertex00Diffuse ) },
	{ "Vertex10Color",							INI::parseRGBAColorInt,			nullptr, offsetof( WaterSetting, m_vertex10Diffuse ) },
	{ "Vertex01Color",							INI::parseRGBAColorInt,			nullptr, offsetof( WaterSetting, m_vertex01Diffuse ) },
  { "Vertex11Color",							INI::parseRGBAColorInt,			nullptr, offsetof( WaterSetting, m_vertex11Diffuse ) },
	{ "DiffuseColor",								INI::parseRGBAColorInt,			nullptr, offsetof( WaterSetting, m_waterDiffuseColor ) },
  { "TransparentDiffuseColor",		INI::parseRGBAColorInt,			nullptr, offsetof( WaterSetting, m_transparentWaterDiffuse ) },
  { "UScrollPerMS",								INI::parseReal,							nullptr, offsetof( WaterSetting, m_uScrollPerMs ) },
  { "VScrollPerMS",								INI::parseReal,							nullptr, offsetof( WaterSetting, m_vScrollPerMs ) },
	{ "SkyTexelsPerUnit",						INI::parseReal,							nullptr, offsetof( WaterSetting, m_skyTexelsPerUnit ) },
  { "WaterRepeatCount",						INI::parseInt,							nullptr, offsetof( WaterSetting, m_waterRepeatCount ) },

	{ nullptr,													nullptr,												nullptr, 0 },

};

// PRIVATE DATA ///////////////////////////////////////////////////////////////////////////////////
const FieldParse WaterTransparencySetting::m_waterTransparencySettingFieldParseTable[] =
{

	{ "TransparentWaterDepth",			INI::parseReal,				nullptr,			offsetof( WaterTransparencySetting, m_transparentWaterDepth ) },
	{ "TransparentWaterMinOpacity",	INI::parseReal,				nullptr,			offsetof( WaterTransparencySetting, m_minWaterOpacity ) },
	{ "StandingWaterColor",	INI::parseRGBColor,			nullptr,			offsetof( WaterTransparencySetting, m_standingWaterColor ) },
	{ "StandingWaterTexture",INI::parseAsciiString,		nullptr,			offsetof( WaterTransparencySetting, m_standingWaterTexture ) },
	{ "AdditiveBlending", INI::parseBool,				nullptr,			offsetof( WaterTransparencySetting, m_additiveBlend) },
	{ "RadarWaterColor", INI::parseRGBColor,			nullptr,			offsetof( WaterTransparencySetting, m_radarColor) },
	{ "SkyboxTextureN",							INI::parseAsciiString,nullptr,			offsetof( WaterTransparencySetting, m_skyboxTextureN ) },
	{ "SkyboxTextureE",							INI::parseAsciiString,nullptr,			offsetof( WaterTransparencySetting, m_skyboxTextureE ) },
	{ "SkyboxTextureS",							INI::parseAsciiString,nullptr,			offsetof( WaterTransparencySetting, m_skyboxTextureS ) },
	{ "SkyboxTextureW",							INI::parseAsciiString,nullptr,			offsetof( WaterTransparencySetting, m_skyboxTextureW ) },
	{ "SkyboxTextureT",							INI::parseAsciiString,nullptr,			offsetof( WaterTransparencySetting, m_skyboxTextureT ) },
	{ "ShaderWaterReflection",			INI::parseReal,				nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterReflection ) },
	{ "ShaderWaterSpecular",				INI::parseReal,				nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterSpecular ) },
	{ "ShaderWaterSpecularSpread",		INI::parseReal,				nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterSpecularSpread ) },
	{ "ShaderWaterVirtualSun",			INI::parseBool,				nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterVirtualSun ) },
	{ "ShaderWaterRefraction",			INI::parseReal,				nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterRefraction ) },
	{ "ShaderWaterWaveScale",				INI::parseReal,				nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterWaveScale ) },
	{ "ShaderWaterWaveStrength",		INI::parseReal,				nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterWaveStrength ) },
	{ "ShaderWaterFoamDepth",				INI::parseReal,				nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterFoamDepth ) },
	{ "ShaderWaterFoamReach",				parseRetiredKey,				nullptr,			0 },
	{ "ShaderWaterFoamScale",				parseRetiredKey,				nullptr,			0 },
	{ "ShaderWaterFoamStrength",			INI::parseReal,				nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterFoamStrength ) },
	{ "ShaderWaterShoreFoamDepth",		INI::parseReal,				nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterShoreFoamDepth ) },
	{ "ShaderWaterShoreFoamSurge",		INI::parseReal,				nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterShoreFoamSurge ) },
	{ "ShaderWaterClarity",					INI::parseReal,				nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterClarity ) },
	{ "ShaderWaterOpacity",					INI::parseReal,				nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterOpacity ) },
	{ "ShaderWaterMurk",						INI::parseReal,				nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterMurk ) },
	{ "ShaderWaterDeepColor",				INI::parseRGBColor,			nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterDeepColor ) },
	{ "ShaderWaterShallowColor",		INI::parseRGBColor,			nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterShallowColor ) },
	{ "ShaderWaterCaustics",				INI::parseReal,				nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterCaustics ) },
	{ "ShaderWaterCrestGlow",				INI::parseReal,				nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterCrestGlow ) },
	{ "ShaderWaterWhitecaps",				INI::parseReal,				nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterWhitecaps ) },
	{ "ShaderWaterWaveShading",			INI::parseReal,				nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterWaveShading ) },
	{ "ShaderWaterSparkle",					INI::parseReal,				nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterSparkle ) },
	{ "ShaderWaterSparkleSize",			parseRetiredKey,				nullptr,			0 },
	{ "ShaderWaterSparkleSpread",		parseRetiredKey,				nullptr,			0 },
	{ "ShaderWaterTexturePattern",		INI::parseReal,				nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterTexturePattern ) },
	{ "ShaderWaterTextureTint",		INI::parseReal,				nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterTextureTint ) },
	{ "ShaderWaterTextureTintBrightness",	INI::parseBool,			nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterTextureTintBrightness ) },
	{ "ShaderWaterFullDepthColor",		INI::parseBool,				nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterFullDepthColor ) },
	{ "ShaderWaterAutoMeasure",			INI::parseBool,				nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterAutoMeasure ) },
	{ "ShaderWaterOpenReach",			INI::parseReal,				nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterOpenReach ) },
	{ "ShaderWaterEnclosedCalm",		INI::parseReal,				nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterEnclosedCalm ) },
	{ "ShaderWaterZoomCompensation",	INI::parseBool,				nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterZoomCompensation ) },
	{ "ShaderWaterClearReflections",	INI::parseBool,				nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterClearReflections ) },
	{ "ShaderWaterSoftShadows",			INI::parseBool,				nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterSoftShadows ) },
	{ "ShaderWaterEnclosedWaves",		parseRetiredKey,				nullptr,			0 },
	{ "ShaderWaterEnclosedWaveScale",	parseRetiredKey,				nullptr,			0 },
	{ "ShaderWaterEnclosedSwell",		parseRetiredKey,				nullptr,			0 },
	{ "ShaderWaterEnclosedColor",		parseRetiredKey,			nullptr,			0 },
	{ "ShaderWaterSwellHeight",			INI::parseReal,				nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterSwellHeight ) },
	{ "ShaderWaterSwellScale",			INI::parseReal,				nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterSwellScale ) },
	{ "ShaderWaterSwellSpeed",			INI::parseReal,				nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterSwellSpeed ) },
	{ "ShaderWaterPlanarDistortion",	INI::parseReal,				nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterPlanarDistortion ) },
	{ "ShaderWaterPlanarFade",			parseRetiredKey,				nullptr,			0 },
	{ "ShaderWaterPlanarStrength",		INI::parseReal,				nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterPlanarStrength ) },
	{ "ShaderWaterStochasticSize",		INI::parseReal,				nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterStochasticSize ) },
	{ "ShaderWaterStochasticSharpness",	parseRetiredKey,				nullptr,			0 },
	{ "ShaderWaterStochasticRandom",	parseRetiredKey,				nullptr,			0 },
	{ "ShaderWaterStochasticRotation",	parseRetiredKey,				nullptr,			0 },
	{ "ShaderWaterStochasticSeabed",	INI::parseBool,				nullptr,			offsetof( WaterTransparencySetting, m_shaderWaterStochasticSeabed ) },
	{ "IsWater",						INI::parseBool,				nullptr,			offsetof( WaterTransparencySetting, m_isWater ) },
	{ "WaterAnimationFps",				INI::parseInt,				nullptr,			offsetof( WaterTransparencySetting, m_waterAnimationFps ) },


	{ nullptr, nullptr, nullptr, 0 },
};


//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
WaterSetting::WaterSetting()
{

	m_skyTextureFile.clear();
	m_waterTextureFile.clear();
	m_waterRepeatCount = 0;
	m_skyTexelsPerUnit = 0.0f;

	m_vertex00Diffuse.red = 0;
	m_vertex00Diffuse.green = 0;
	m_vertex00Diffuse.blue = 0;
	m_vertex00Diffuse.alpha = 0;

	m_vertex01Diffuse.red = 0;
	m_vertex01Diffuse.green = 0;
	m_vertex01Diffuse.blue = 0;
	m_vertex01Diffuse.alpha = 0;

	m_vertex10Diffuse.red = 0;
	m_vertex10Diffuse.green = 0;
	m_vertex10Diffuse.blue = 0;
	m_vertex10Diffuse.alpha = 0;

	m_vertex11Diffuse.red = 0;
	m_vertex11Diffuse.green = 0;
	m_vertex11Diffuse.blue = 0;
	m_vertex11Diffuse.alpha = 0;

	m_waterDiffuseColor.red = 0;
	m_waterDiffuseColor.green = 0;
	m_waterDiffuseColor.blue = 0;
	m_waterDiffuseColor.alpha = 0;

	m_transparentWaterDiffuse.red = 0;
	m_transparentWaterDiffuse.green = 0;
	m_transparentWaterDiffuse.blue = 0;
	m_transparentWaterDiffuse.alpha = 0;

	m_uScrollPerMs = 0.0f;
	m_vScrollPerMs = 0.0f;

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
WaterSetting::~WaterSetting()
{

}


