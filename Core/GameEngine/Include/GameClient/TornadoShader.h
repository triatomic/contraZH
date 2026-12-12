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

// FILE: TornadoShader.h //////////////////////////////////////////////////////////////////////////

#pragma once

#include "Lib/BaseType.h"

struct FieldParse;

// Tornado shading settings of a model.
struct TornadoShaderTuning
{
	Real baseWidth;		///< width at the foot, as a fraction of the model's own
	Real topWidth;		///< width at the top, as a fraction of the model's own
	Real flareCurve;	///< 1 widens evenly with height, more keeps the stem thin and opens late
	Real sway;				///< world units the top leans off the axis
	Real swaySpeed;		///< times a second the lean circles the axis
	Real twist;				///< turns the lean makes from foot to top
	Real chaos;				///< how far the funnel writhes, bulges, leaves the round and tears, 0 for a smooth one
	Real spin;				///< texture tiles a second the streaks run around the axis
	Real rise;				///< texture tiles a second the streaks climb
	Real detail;			///< tiles of the second streak layer per tile of the first
	Real edgeFade;		///< how far in from its outline a wall fades, 0 to 1
	Real brightness;
	Real ringFade;		///< part of the animation loop a ring mesh takes to fade in, and again to fade out
	Real startSize;		///< size at no strength, as a fraction of full size
	Real swirlWidth;	///< width of the swirl on the ground, as a fraction of the model's own, 0 for none
	Real swirlOpacity;	///< how thick the swirl is at the foot, 0 for none
	Real grain;				///< how strong the film grain on the smoke is, 0 for smooth smoke
	RGBColor color;

	TornadoShaderTuning();

	/// The setting keys, stored relative to a TornadoShaderTuning.
	static const FieldParse *getFieldParse();
};

// What one mesh hands the tornado shader. The draw module that owns the model keeps it current.
struct TornadoShaderDraw
{
	const TornadoShaderTuning *tuning;
	Real base[3];		///< the foot of the axis, in the world
	Real height;		///< world units from the foot to the model's top
	Real strength;	///< 0 to 1
	Real fade;			///< a ring mesh's place in its fade, 1 for the rest
	Real turn;			///< radians the mesh stands turned about the axis, anticlockwise seen from above
	Bool turns;			///< whether turn replaces the mesh's own, which it does on a tornado
	Bool ring;			///< a ring mesh, which is loose cloud with no wall behind it
};
