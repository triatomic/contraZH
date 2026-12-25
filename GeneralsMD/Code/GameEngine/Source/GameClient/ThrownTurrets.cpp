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

// FILE: ThrownTurrets.cpp ////////////////////////////////////////////////////////////////////////
// Desc: Turrets that break off exploding land vehicles
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/ThrownTurrets.h"

#include "Common/AudioEventRTS.h"
#include "Common/DrawModule.h"
#include "Common/GameAudio.h"
#include "Common/GameUtility.h"
#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/ClientRandomValue.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/Shadow.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "WW3D2/rendobj.h"

ThrownTurretManager *TheThrownTurrets = nullptr;

namespace
{
	const char *const PIECE_TEMPLATE = "GenericDebris";

	const size_t MAX_PIECES = 48;
	const Int CONTACT_PASSES = 4;
	const Real MAX_STEP = 1.0f / 30.0f;				// seconds
	const Real MAX_AIRTIME = 15.0f;						// seconds until a turret that never settles is taken as resting
	const Real BOUNCE = 0.35f;
	const Real FRICTION = 0.6f;
	const Real MIN_BOUNCE_SPEED = 10.0f;			// distance per second
	const Real STILL_SPEED = 4.0f;						// distance per second
	const Real STILL_SPIN = 0.6f;							// radians per second
	const Real STILL_TIME = 0.3f;							// seconds
	const Real ROLL_DAMPING = 3.0f;						// share of the spin lost per second on the ground
	const Real WATER_DRAG = 4.0f;							// share of the speed lost per second under water
	const Real SOUND_DELAY = 0.2f;						// seconds
	const Real SINK_SPEED = 4.0f;							// distance per second

	const RGBColor CHAR_TINT = { -0.12f, -0.12f, -0.12f };

	Real gravityPerSecond()
	{
		const Real perFrame = fabs(TheGlobalData->m_gravity);
		return max(perFrame * (Real)LOGICFRAMES_PER_SECOND * (Real)LOGICFRAMES_PER_SECOND, 1.0f);
	}

	Vector3 cross(const Vector3 &a, const Vector3 &b)
	{
		Vector3 result;
		Vector3::Cross_Product(a, b, &result);
		return result;
	}

	// The inertia is diagonal in the turret's axes, so the torque goes there and back.
	Vector3 spinFromTorque(const Matrix3D &transform, const Vector3 &inverseInertia, const Vector3 &torque)
	{
		Vector3 local = transform.Inverse_Rotate_Vector(torque);
		local.X *= inverseInertia.X;
		local.Y *= inverseInertia.Y;
		local.Z *= inverseInertia.Z;
		return transform.Rotate_Vector(local);
	}

	/// The speed change that one unit of impulse along direction gives the point at arm.
	Real resistance(const Matrix3D &transform, const Vector3 &inverseInertia, const Vector3 &arm, const Vector3 &direction)
	{
		const Vector3 spin = spinFromTorque(transform, inverseInertia, cross(arm, direction));
		return 1.0f + Vector3::Dot_Product(cross(spin, arm), direction);
	}

	Bool isHiddenFromLocalPlayer(const Vector3 &position)
	{
		Coord3D pos;
		pos.set(position.X, position.Y, position.Z);
		return ThePartitionManager->getShroudStatusForPlayer(rts::getObservedOrLocalPlayer()->getPlayerIndex(), &pos) != CELLSHROUD_CLEAR;
	}
}

//-------------------------------------------------------------------------------------------------
Bool isTurretPartName(const AsciiString &name)
{
	return name.startsWithNoCase("tur") || name.startsWithNoCase("barrel") || name.startsWithNoCase("brl");
}

//-------------------------------------------------------------------------------------------------
void ThrownTurretManager::reset()
{
	m_pieces.clear();
	m_wrecks.clear();
}

//-------------------------------------------------------------------------------------------------
void ThrownTurretManager::onVehicleDie(const Object *obj, const DamageInfo *damageInfo)
{
	if (TheGlobalData->m_headless || !obj->isKindOf(KINDOF_VEHICLE) || obj->isKindOf(KINDOF_AIRCRAFT) ||
		obj->isKindOf(KINDOF_BOAT) || obj->isKindOf(KINDOF_SHIP))
	{
		return;
	}
	if (!getDeathTypeFlag(TheGlobalData->m_turretThrowDeathTypes, damageInfo->in.m_deathType) ||
		obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || obj->testStatus(OBJECT_STATUS_SCUTTLING))
	{
		return;
	}

	const ThingTemplate *tmplate = obj->getTemplate();
	const Real chance = tmplate->getTurretThrowChance() >= 0.0f ? tmplate->getTurretThrowChance() : TheGlobalData->m_turretThrowChance;
	const Real height = tmplate->getTurretThrowHeight() >= 0.0f ? tmplate->getTurretThrowHeight() : TheGlobalData->m_turretThrowHeight;
	if (chance <= 0.0f || height <= 0.0f)
	{
		return;
	}

	Drawable *draw = obj->getDrawable();
	if (draw == nullptr || draw->isDrawableEffectivelyHidden() || draw->getFullyObscuredByShroud() ||
		obj->isContained() || obj->isSignificantlyAboveTerrain() ||
		(obj->getLayer() == LAYER_GROUND && TheTerrainLogic->isUnderwater(obj->getPosition()->x, obj->getPosition()->y)))
	{
		return;
	}

	Wreck wreck;
	wreck.vehicleID = obj->getID();

	for (DrawModule **dm = draw->getDrawModules(); *dm; ++dm)
	{
		ObjectDrawInterface *di = (*dm)->getObjectDrawInterface();
		if (di == nullptr)
		{
			continue;
		}
		for (Int turret = 0; turret < MAX_TURRETS; ++turret)
		{
			ThrownTurretShape shape;
			if (GameClientRandomValueReal(0.0f, 1.0f) >= chance || !di->clientOnly_copyTurret(turret, &shape))
			{
				continue;
			}
			launch(obj, shape, height);
			di->clientOnly_hideBones(shape.boneNames);
			wreck.boneNames.insert(wreck.boneNames.end(), shape.boneNames.begin(), shape.boneNames.end());
		}
	}

	if (!wreck.boneNames.empty())
	{
		m_wrecks.push_back(wreck);
	}
}

//-------------------------------------------------------------------------------------------------
const ThrownTurretManager::Wreck *ThrownTurretManager::findWreck(const Object *vehicle) const
{
	for (size_t i = 0; i < m_wrecks.size(); ++i)
	{
		if (m_wrecks[i].vehicleID == vehicle->getID())
		{
			return &m_wrecks[i];
		}
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
void ThrownTurretManager::onWreckCreated(const Object *vehicle, Object *wreck)
{
	const Wreck *record = findWreck(vehicle);
	Drawable *draw = wreck->getDrawable();
	if (record == nullptr || draw == nullptr || !wreck->isKindOf(KINDOF_HULK))
	{
		return;
	}

	for (DrawModule **dm = draw->getDrawModules(); *dm; ++dm)
	{
		ObjectDrawInterface *di = (*dm)->getObjectDrawInterface();
		if (di != nullptr)
		{
			di->clientOnly_hideBones(record->boneNames);
			di->clientOnly_hideBones(wreck->getTemplate()->getWreckTurretBones());
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** Many death effects throw a stock turret of their own, which would be the vehicle's second one.
	* The logic keeps that debris, so only its drawable goes. */
//-------------------------------------------------------------------------------------------------
Bool ThrownTurretManager::onDebrisCreated(const Object *vehicle, Object *debris)
{
	Drawable *draw = debris->getDrawable();
	if (draw == nullptr || findWreck(vehicle) == nullptr)
	{
		return FALSE;
	}

	for (DrawModule **dm = draw->getDrawModules(); *dm; ++dm)
	{
		const DebrisDrawInterface *di = (*dm)->getDebrisDrawInterface();
		if (di != nullptr && di->isTurretPart())
		{
			draw->setShadowsEnabled(FALSE);
			draw->setDrawableHidden(TRUE);
			return TRUE;
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void ThrownTurretManager::launch(const Object *obj, const ThrownTurretShape &shape, Real height)
{
	const ThingTemplate *tmplate = TheThingFactory->findTemplate(PIECE_TEMPLATE, FALSE);
	Drawable *draw = tmplate != nullptr ? TheThingFactory->newDrawable(tmplate, DRAWABLE_STATUS_NO_SAVE) : nullptr;
	DebrisDrawInterface *di = nullptr;
	if (draw != nullptr)
	{
		for (DrawModule **dm = draw->getDrawModules(); *dm && di == nullptr; ++dm)
		{
			di = (*dm)->getDebrisDrawInterface();
		}
	}
	if (di == nullptr)
	{
		DEBUG_CRASH(("A thrown turret needs the object %s with a W3DDebrisDraw", PIECE_TEMPLATE));
		if (draw != nullptr)
		{
			TheGameClient->destroyDrawable(draw);
		}
		shape.model->Release_Ref();
		return;
	}

	draw->setTransformMatrix(&shape.transform);
	di->setModel(shape.model, shape.modelOffset, SHADOW_VOLUME);
	draw->colorTint(&CHAR_TINT);

	// The key gives the peak of the strongest throw, and a ballistic arc turns that into speeds.
	const Real gravity = gravityPerSecond();
	const Real upSpeed = sqrt(2.0f * gravity * height * GameClientRandomValueReal(0.5f, 1.0f));
	const Real sideSpeed = TheGlobalData->m_turretThrowDistance * GameClientRandomValueReal(0.35f, 1.0f) * gravity / (2.0f * upSpeed);
	const Real direction = GameClientRandomValueReal(0.0f, 2.0f * PI);

	Piece piece;
	piece.drawableID = draw->getID();
	piece.trailID = INVALID_PARTICLE_SYSTEM_ID;
	piece.transform = shape.transform;
	piece.corners = shape.corners;
	piece.velocity.Set(cos(direction) * sideSpeed, sin(direction) * sideSpeed, upSpeed);

	// A turret tips over its side of travel, and only wobbles about the other axes.
	const Real spin = TheGlobalData->m_turretThrowSpin * GameClientRandomValueReal(0.4f, 1.0f);
	piece.spin.Set(-sin(direction) * spin, cos(direction) * spin, 0.0f);
	piece.spin.X += GameClientRandomValueReal(-0.25f, 0.25f) * spin;
	piece.spin.Y += GameClientRandomValueReal(-0.25f, 0.25f) * spin;
	piece.spin.Z += GameClientRandomValueReal(-0.5f, 0.5f) * spin;

	const Vector3 &half = shape.halfExtent;
	piece.inverseInertia.X = 3.0f / max(half.Y * half.Y + half.Z * half.Z, 1.0f);
	piece.inverseInertia.Y = 3.0f / max(half.X * half.X + half.Z * half.Z, 1.0f);
	piece.inverseInertia.Z = 3.0f / max(half.X * half.X + half.Y * half.Y, 1.0f);

	piece.radius = shape.radius;
	piece.age = 0.0f;
	piece.stillTime = 0.0f;
	piece.restTime = 0.0f;
	piece.soundDelay = 0.0f;
	piece.resting = FALSE;

	const PhysicsBehavior *physics = obj->getPhysics();
	if (physics != nullptr)
	{
		const Coord3D *velocity = physics->getVelocity();
		piece.velocity.X += velocity->x * (Real)LOGICFRAMES_PER_SECOND;
		piece.velocity.Y += velocity->y * (Real)LOGICFRAMES_PER_SECOND;
	}

	if (TheGlobalData->m_turretThrowParticleSystem.isNotEmpty())
	{
		const ParticleSystemTemplate *trail = TheParticleSystemManager->findTemplate(TheGlobalData->m_turretThrowParticleSystem);
		ParticleSystem *system = trail != nullptr ? TheParticleSystemManager->createParticleSystem(trail) : nullptr;
		if (system != nullptr)
		{
			system->attachToDrawable(draw);
			piece.trailID = system->getSystemID();
		}
	}

	if (m_pieces.size() >= MAX_PIECES)
	{
		Drawable *oldest = TheGameClient->findDrawableByID(m_pieces.front().drawableID);
		if (oldest != nullptr)
		{
			TheGameClient->destroyDrawable(oldest);
		}
		m_pieces.erase(m_pieces.begin());
	}
	m_pieces.push_back(piece);
}

//-------------------------------------------------------------------------------------------------
void ThrownTurretManager::update(Real timeScale)
{
	for (size_t i = m_wrecks.size(); i-- > 0; )
	{
		if (TheGameLogic->findObjectByID(m_wrecks[i].vehicleID) == nullptr)
		{
			m_wrecks.erase(m_wrecks.begin() + i);
		}
	}

	const Real seconds = timeScale * SECONDS_PER_LOGICFRAME_REAL;
	if (seconds <= 0.0f)
	{
		return;
	}
	const Int steps = (Int)ceil(seconds / MAX_STEP);

	for (size_t i = m_pieces.size(); i-- > 0; )
	{
		Piece &piece = m_pieces[i];
		Drawable *draw = TheGameClient->findDrawableByID(piece.drawableID);
		if (draw == nullptr)
		{
			m_pieces.erase(m_pieces.begin() + i);
			continue;
		}

		if (!piece.resting)
		{
			for (Int step = 0; step < steps; ++step)
			{
				move(piece, seconds / steps);
			}
		}
		else
		{
			piece.restTime += seconds;
			const Real sinkTime = piece.restTime - TheGlobalData->m_turretThrowLifetime * SECONDS_PER_LOGICFRAME_REAL;
			if (sinkTime * SINK_SPEED > 2.0f * piece.radius)
			{
				TheGameClient->destroyDrawable(draw);
				m_pieces.erase(m_pieces.begin() + i);
				continue;
			}
			if (sinkTime > 0.0f)
			{
				piece.transform.Adjust_Z_Translation(-SINK_SPEED * seconds);
			}
		}

		draw->setTransformMatrix(&piece.transform);
		draw->setFullyObscuredByShroud(isHiddenFromLocalPlayer(piece.transform.Get_Translation()));
	}
}

//-------------------------------------------------------------------------------------------------
void ThrownTurretManager::move(Piece &piece, Real seconds)
{
	piece.age += seconds;
	piece.soundDelay -= seconds;
	piece.velocity.Z -= gravityPerSecond() * seconds;

	Vector3 position = piece.transform.Get_Translation() + piece.velocity * seconds;

	const Real spin = piece.spin.Length();
	if (spin > WWMATH_EPSILON)
	{
		piece.transform.Set_Translation(Vector3(0.0f, 0.0f, 0.0f));
		Matrix3D rotated;
		Matrix3D::Multiply(Matrix3D(piece.spin / spin, spin * seconds), piece.transform, &rotated);
		rotated.Re_Orthogonalize();
		piece.transform = rotated;
	}
	piece.transform.Set_Translation(position);

	collide(piece, seconds);

	if (piece.stillTime >= STILL_TIME || piece.age >= MAX_AIRTIME)
	{
		piece.resting = TRUE;
		stopTrail(piece);
	}
}

//-------------------------------------------------------------------------------------------------
/** Pushes the turret out of the ground and applies the impulses of the corners that touch it. */
//-------------------------------------------------------------------------------------------------
void ThrownTurretManager::collide(Piece &piece, Real seconds)
{
	struct Contact
	{
		Vector3 arm;
		Vector3 normal;
	};
	static std::vector<Contact> contacts;
	contacts.clear();

	Vector3 position = piece.transform.Get_Translation();
	Coord3D center;
	center.set(position.X, position.Y, position.Z);
	const PathfindLayerEnum layer = TheTerrainLogic->getHighestLayerForDestination(&center);

	Real deepest = 0.0f;
	for (size_t i = 0; i < piece.corners.size(); ++i)
	{
		Contact contact;
		contact.arm = piece.transform.Rotate_Vector(piece.corners[i]);
		const Vector3 corner = position + contact.arm;
		Coord3D normal;
		const Real depth = TheTerrainLogic->getLayerHeight(corner.X, corner.Y, layer, &normal) - corner.Z;
		if (depth > 0.0f)
		{
			contact.normal.Set(normal.x, normal.y, normal.z);
			contacts.push_back(contact);
			deepest = max(deepest, depth);
		}
	}

	Real waterZ = 0.0f;
	if (layer == LAYER_GROUND && TheTerrainLogic->isUnderwater(position.X, position.Y, &waterZ) && position.Z < waterZ)
	{
		const Real kept = max(1.0f - WATER_DRAG * seconds, 0.0f);
		piece.velocity *= kept;
		piece.spin *= kept;
		stopTrail(piece);
	}

	if (contacts.empty())
	{
		piece.stillTime = 0.0f;
		return;
	}

	position.Z += deepest;
	piece.transform.Set_Translation(position);

	Real hardest = 0.0f;
	for (Int pass = 0; pass < CONTACT_PASSES; ++pass)
	{
		for (size_t i = 0; i < contacts.size(); ++i)
		{
			const Vector3 &arm = contacts[i].arm;
			const Vector3 &normal = contacts[i].normal;
			const Vector3 velocity = piece.velocity + cross(piece.spin, arm);
			const Real into = -Vector3::Dot_Product(velocity, normal);
			if (into <= 0.0f)
			{
				continue;
			}
			hardest = max(hardest, into);

			const Real bounce = into > MIN_BOUNCE_SPEED ? BOUNCE : 0.0f;
			const Real push = (1.0f + bounce) * into / resistance(piece.transform, piece.inverseInertia, arm, normal);
			Vector3 impulse = normal * push;

			Vector3 slide = velocity + normal * into;
			const Real slideSpeed = slide.Length();
			if (slideSpeed > WWMATH_EPSILON)
			{
				slide /= slideSpeed;
				impulse -= slide * min(FRICTION * push, slideSpeed / resistance(piece.transform, piece.inverseInertia, arm, slide));
			}

			piece.velocity += impulse;
			piece.spin += spinFromTorque(piece.transform, piece.inverseInertia, cross(arm, impulse));
		}
	}

	piece.spin *= max(1.0f - ROLL_DAMPING * seconds, 0.0f);

	if (hardest > MIN_BOUNCE_SPEED && piece.soundDelay <= 0.0f && TheGlobalData->m_turretThrowBounceSound.isNotEmpty())
	{
		Coord3D soundPosition;
		soundPosition.set(position.X, position.Y, position.Z);
		AudioEventRTS sound(TheGlobalData->m_turretThrowBounceSound, &soundPosition);
		TheAudio->addAudioEvent(&sound);
		piece.soundDelay = SOUND_DELAY;
	}

	if (piece.velocity.Length() < STILL_SPEED && piece.spin.Length() < STILL_SPIN)
	{
		piece.stillTime += seconds;
	}
	else
	{
		piece.stillTime = 0.0f;
	}
}

//-------------------------------------------------------------------------------------------------
void ThrownTurretManager::stopTrail(Piece &piece)
{
	ParticleSystem *system = piece.trailID != INVALID_PARTICLE_SYSTEM_ID ? TheParticleSystemManager->findParticleSystem(piece.trailID) : nullptr;
	if (system != nullptr)
	{
		system->stop();
	}
	piece.trailID = INVALID_PARTICLE_SYSTEM_ID;
}
