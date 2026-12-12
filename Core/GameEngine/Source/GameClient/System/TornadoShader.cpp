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

// FILE: TornadoShader.cpp ////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the Game

#include "GameClient/TornadoShader.h"
#include "Common/INI.h"

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
TornadoShaderTuning::TornadoShaderTuning() :
	baseWidth(0.75f),
	topWidth(3.0f),
	flareCurve(2.0f),
	sway(20.0f),
	swaySpeed(0.45f),
	twist(0.75f),
	chaos(1.0f),
	spin(0.45f),
	rise(0.2f),
	detail(2.0f),
	edgeFade(0.7f),
	brightness(1.0f),
	ringFade(0.15f),
	startSize(0.3f),
	swirlWidth(9.0f),
	swirlOpacity(1.0f),
	grain(1.0f)
{
	color.red = 1.0f;
	color.green = 1.0f;
	color.blue = 1.0f;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
const FieldParse *TornadoShaderTuning::getFieldParse()
{
	static const FieldParse tornadoFieldParse[] =
	{
		{ "TornadoBaseWidth",		INI::parseReal,			nullptr,	offsetof( TornadoShaderTuning, baseWidth ) },
		{ "TornadoTopWidth",		INI::parseReal,			nullptr,	offsetof( TornadoShaderTuning, topWidth ) },
		{ "TornadoFlareCurve",	INI::parseReal,			nullptr,	offsetof( TornadoShaderTuning, flareCurve ) },
		{ "TornadoSway",				INI::parseReal,			nullptr,	offsetof( TornadoShaderTuning, sway ) },
		{ "TornadoSwaySpeed",		INI::parseReal,			nullptr,	offsetof( TornadoShaderTuning, swaySpeed ) },
		{ "TornadoTwist",				INI::parseReal,			nullptr,	offsetof( TornadoShaderTuning, twist ) },
		{ "TornadoChaos",				INI::parseReal,			nullptr,	offsetof( TornadoShaderTuning, chaos ) },
		{ "TornadoSpin",				INI::parseReal,			nullptr,	offsetof( TornadoShaderTuning, spin ) },
		{ "TornadoRise",				INI::parseReal,			nullptr,	offsetof( TornadoShaderTuning, rise ) },
		{ "TornadoDetail",			INI::parseReal,			nullptr,	offsetof( TornadoShaderTuning, detail ) },
		{ "TornadoEdgeFade",		INI::parseReal,			nullptr,	offsetof( TornadoShaderTuning, edgeFade ) },
		{ "TornadoBrightness",	INI::parseReal,			nullptr,	offsetof( TornadoShaderTuning, brightness ) },
		{ "TornadoRingFade",		INI::parseReal,			nullptr,	offsetof( TornadoShaderTuning, ringFade ) },
		{ "TornadoStartSize",		INI::parseReal,			nullptr,	offsetof( TornadoShaderTuning, startSize ) },
		{ "TornadoSwirlWidth",	INI::parseReal,			nullptr,	offsetof( TornadoShaderTuning, swirlWidth ) },
		{ "TornadoSwirlOpacity",	INI::parseReal,			nullptr,	offsetof( TornadoShaderTuning, swirlOpacity ) },
		{ "TornadoGrain",				INI::parseReal,			nullptr,	offsetof( TornadoShaderTuning, grain ) },
		{ "TornadoColor",				INI::parseRGBColor,	nullptr,	offsetof( TornadoShaderTuning, color ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	return tornadoFieldParse;
}
