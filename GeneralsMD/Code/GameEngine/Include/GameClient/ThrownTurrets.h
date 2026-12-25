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

// FILE: ThrownTurrets.h //////////////////////////////////////////////////////////////////////////
// Desc: Turrets that break off exploding land vehicles. They exist on the client only: the logic
//       never reads them, so each player's machine may throw a different way.
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "Common/AsciiString.h"
#include "Common/GameType.h"
#include "GameClient/ParticleSys.h"
#include "WWMath/matrix3d.h"
#include "WWMath/vector3.h"

class DamageInfo;
class Drawable;
class Object;
class RenderObjClass;

/// What a draw module reports about one turret of its model.
struct ThrownTurretShape
{
	ThrownTurretShape() : model(nullptr), modelOffset(true), transform(true), halfExtent(0.0f, 0.0f, 0.0f), radius(0.0f) {}

	RenderObjClass *model;							///< copy of the model that shows only the turret; the receiver owns the reference
	Matrix3D modelOffset;								///< places the model relative to transform
	Matrix3D transform;									///< world position of the center of mass, with the turret's axes
	std::vector<Vector3> corners;				///< corners of the mesh boxes, relative to transform
	Vector3 halfExtent;
	Real radius;												///< distance to the farthest corner
	std::vector<AsciiString> boneNames;	///< bones a wreck may share with the turret
};

class ThrownTurretManager
{
public:

	void reset();
	void update(Real timeScale);	///< timeScale is the part of a logic frame that this client frame covers

	void onVehicleDie(const Object *obj, const DamageInfo *damageInfo);	///< call before the die modules, which create the wreck
	void onWreckCreated(const Object *vehicle, Object *wreck);
	Bool onDebrisCreated(const Object *vehicle, Object *debris);	///< call once the debris has its model; TRUE if it was hidden

private:

	struct Piece
	{
		DrawableID drawableID;
		ParticleSystemID trailID;
		Matrix3D transform;
		std::vector<Vector3> corners;
		Vector3 velocity;					///< distance per second
		Vector3 spin;							///< radians per second, world axes
		Vector3 inverseInertia;		///< per unit of mass, turret axes
		Real radius;
		Real age;									///< seconds
		Real stillTime;						///< seconds spent nearly motionless on the ground
		Real restTime;						///< seconds since the turret came to rest
		Real soundDelay;					///< seconds until the next bounce may sound
		Bool resting;
	};

	/// The bones to hide on the wreck of a vehicle that lost a turret.
	struct Wreck
	{
		ObjectID vehicleID;
		std::vector<AsciiString> boneNames;
	};

	const Wreck *findWreck(const Object *vehicle) const;
	void launch(const Object *obj, const ThrownTurretShape &shape, Real height);
	void move(Piece &piece, Real seconds);
	void collide(Piece &piece, Real seconds);
	void stopTrail(Piece &piece);

	std::vector<Piece> m_pieces;
	std::vector<Wreck> m_wrecks;
};

Bool isTurretPartName(const AsciiString &name);	///< tells by the usual names of turret and barrel meshes and bones

extern ThrownTurretManager *TheThrownTurrets;
