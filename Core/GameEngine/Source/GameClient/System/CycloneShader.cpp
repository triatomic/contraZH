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

// FILE: CycloneShader.cpp ////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the Game

#include "GameClient/CycloneShader.h"
#include "Common/INI.h"

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
CycloneShaderTuning::CycloneShaderTuning() :
	brightness(1.0f),
	size(1.0f),
	spin(0.33f),
	arms(2),
	tilt(0.4f),
	coreSize(1.0f),
	glow(1.0f),
	growTime(1.5f),
	startSize(0.3f)
{
	color.red = 0.16f;
	color.green = 0.72f;
	color.blue = 1.0f;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
const FieldParse *CycloneShaderTuning::getFieldParse()
{
	static const FieldParse cycloneFieldParse[] =
	{
		{ "CycloneColor",				INI::parseRGBColor,	nullptr,	offsetof( CycloneShaderTuning, color ) },
		{ "CycloneBrightness",	INI::parseReal,			nullptr,	offsetof( CycloneShaderTuning, brightness ) },
		{ "CycloneSize",				INI::parseReal,			nullptr,	offsetof( CycloneShaderTuning, size ) },
		{ "CycloneSpin",				INI::parseReal,			nullptr,	offsetof( CycloneShaderTuning, spin ) },
		{ "CycloneArms",				INI::parseInt,			nullptr,	offsetof( CycloneShaderTuning, arms ) },
		{ "CycloneTilt",				INI::parseAngleReal,	nullptr,	offsetof( CycloneShaderTuning, tilt ) },
		{ "CycloneCoreSize",		INI::parseReal,			nullptr,	offsetof( CycloneShaderTuning, coreSize ) },
		{ "CycloneGlow",				INI::parseReal,			nullptr,	offsetof( CycloneShaderTuning, glow ) },
		{ "CycloneGrowTime",		INI::parseReal,			nullptr,	offsetof( CycloneShaderTuning, growTime ) },
		{ "CycloneStartSize",		INI::parseReal,			nullptr,	offsetof( CycloneShaderTuning, startSize ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	return cycloneFieldParse;
}
