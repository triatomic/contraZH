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

// FILE: CycloneShader.h //////////////////////////////////////////////////////////////////////////

#pragma once

#include "Lib/BaseType.h"

struct FieldParse;

// Cyclone shading settings of a model.
struct CycloneShaderTuning
{
	RGBColor color;
	Real brightness;
	Real size;			///< radius as a multiple of the mesh's, so the wind can reach past it
	Real spin;			///< turns a second the arms make, anticlockwise seen from above
	Int arms;
	Real tilt;			///< radians the disc leans off level
	Real coreSize;	///< size of the ball in the eye, 1 for the shader's own
	Real glow;			///< how bright the glow around the ball is, 0 for none
	Real growTime;	///< seconds the cyclone takes to spin up or down
	Real startSize;	///< size at no strength, as a fraction of full size

	CycloneShaderTuning();

	/// The setting keys, stored relative to a CycloneShaderTuning.
	static const FieldParse *getFieldParse();
};

// What one mesh hands the cyclone shader. The draw module that owns the model keeps it current.
struct CycloneShaderDraw
{
	const CycloneShaderTuning *tuning;
	Real center[3];	///< middle of the mesh, in its own space
	Real radius;		///< of the mesh about that middle
	Real strength;	///< 0 to 1
};
