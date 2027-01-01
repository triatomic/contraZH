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

// ParticleSys.h //////////////////////////////////////////////////////////////////////////////////
// Particle System type definitions
// Author: Michael S. Booth, November 2001
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "Common/AsciiString.h"
#include "Common/GameMemory.h"
#include "Common/GameType.h"
#include "Common/Snapshot.h"
#include "Common/SubsystemInterface.h"
#include "GameClient/ClientRandomValue.h"
#include "GameClient/DisruptionShader.h"

#include "WWMath/matrix3d.h"		///< @todo Replace with our own matrix library
#include "Common/STLTypedefs.h"


/// @todo Once the client framerate is decoupled, the frame counters within will have to become time-based

class Particle;
class ParticleSystem;
class ParticleSystemManager;
class Drawable;
class Object;
struct FieldParse;
class INI;
class DebugWindowDialog;		// really ParticleEditorDialog
class RenderInfoClass;			// ick

enum ParticleSystemID CPP_11(: Int)
{
	INVALID_PARTICLE_SYSTEM_ID = 0
};

constexpr const UnsignedInt INVALID_VOLUME_PARTICLE_DEPTH = 0; //The volume depth is not initialized
constexpr const UnsignedInt DEFAULT_VOLUME_PARTICLE_DEPTH = 1; //The Default is not to do the volume thing!
constexpr const UnsignedInt MIN_VOLUME_PARTICLE_DEPTH = 2;
constexpr const UnsignedInt OPTIMUM_VOLUME_PARTICLE_DEPTH = 6;
constexpr const UnsignedInt MAX_VOLUME_PARTICLE_DEPTH = 16;

// TheSuperHackers @info The X and Y angles are not necessary for particles because there are only 2 placement modes:
// Billboard (always facing camera) and Ground Aligned, which overwrite any rotations on the X and Y axis by design.
// Therefore particles can only be rotated on the Z axis. Zero Hour never had X and Y angles, but Generals did.
#define PARTICLE_USE_XY_ROTATION (0)

//--------------------------------------------------------------------------------------------------------------

enum { MAX_KEYFRAMES=8 };

// How the electric shader draws its arcs, for particle systems, beams and models alike.
enum ElectricStyle CPP_11(: Int)
{
	ELECTRIC_STYLE_CLASSIC = 0,	///< thin loops along the noise
	ELECTRIC_STYLE_FORKED,			///< a few large forked bolts
	ELECTRIC_STYLE_SUBTLE,			///< surges along the sprite's bright parts, with faint bolts near them
	ELECTRIC_STYLE_STORM,				///< the forked bolts under a layer of finer ones

	ELECTRIC_STYLE_COUNT
};

struct Keyframe
{
	Real value;
	UnsignedInt frame;
};

struct RGBColorKeyframe
{
	RGBColor color;
	UnsignedInt frame;
};

enum ParticlePriorityType CPP_11(: Int)
{
	INVALID_PRIORITY = 0,
	PARTICLE_PRIORITY_LOWEST = 1,
//	FLUFF = PARTICLE_PRIORITY_LOWEST,		///< total and absolute fluff
//	DEBRIS,		///< debris related particles
//	NATURE,	///< neato effects we just might see in the world
//	WEAPON,		///< Weapons firing and flying in the air
//	DAMAGE,		///< taking damage/dying explosions
//	SPECIAL,	///< super special top priority like a superweapon

	WEAPON_EXPLOSION = PARTICLE_PRIORITY_LOWEST,
	SCORCHMARK,
	DUST_TRAIL,
	BUILDUP,
	DEBRIS_TRAIL,
	UNIT_DAMAGE_FX,
	DEATH_EXPLOSION,
	SEMI_CONSTANT,
	CONSTANT,
	WEAPON_TRAIL,
	AREA_EFFECT,
	CRITICAL,				///< super special top priority like a superweapon
	ALWAYS_RENDER,	///< used for logically important display (not just fluff), so must never be culled, regardless of particle cap, lod, etc
	// !!! *Noting* goes here ... special is the top priority !!!
	NUM_PARTICLE_PRIORITIES,
	PARTICLE_PRIORITY_HIGHEST = NUM_PARTICLE_PRIORITIES - 1,
};

/**
 * This structure is filled out and passed to the constructor of a Particle to initialize it
 */
class ParticleInfo : public Snapshot
{

public:

	ParticleInfo();

	Coord3D m_vel;															///< initial velocity
	Coord3D m_pos;															///< initial position
	Coord3D m_emitterPos;												///< position of the emitter
	Real m_velDamping;													///< velocity damping coefficient

#if PARTICLE_USE_XY_ROTATION
	Real m_angleX;															///< initial angle around X axis
	Real m_angleY;															///< initial angle around Y axis
#endif
	Real m_angleZ;															///< initial angle around Z axis
#if PARTICLE_USE_XY_ROTATION
	Real m_angularRateX;												///< initial angle around X axis
	Real m_angularRateY;												///< initial angle around Y axis
#endif
	Real m_angularRateZ;												///< initial angle around Z axis
	Real m_angularDamping;											///< angular velocity damping coefficient

	UnsignedInt m_lifetime;											///< lifetime of this particle

	Real m_size;																///< size of the particle
	Real m_sizeRate;														///< rate of change of size
	Real m_sizeRateDamping;											///< damping of size change rate

	Keyframe m_alphaKey[ MAX_KEYFRAMES ];
	RGBColorKeyframe m_colorKey[ MAX_KEYFRAMES ];

	Real m_colorScale;													///< color "scaling" coefficient

	Real m_windRandomness;											///< multiplier for wind randomness per particle

	Bool m_particleUpTowardsEmitter;						///< if this is true, then the 0.0 Z rotation should actually
																							///< correspond to the direction of the emitter.

protected:

	// snapshot methods
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

};


/**
 * An individual particle created by a ParticleSystem.
 * NOTE: Particles cannot exist without a parent particle system.
 */
class Particle : public MemoryPoolObject,
								 public ParticleInfo
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( Particle, "ParticlePool" )

public:

	Particle( ParticleSystem *system, const ParticleInfo *data );

	Bool update(); ///< update this particle's behavior - return false if dead

	void draw( Real timeScale ); ///< render update
	Coord3D computePosition( Real timeScale ) const;
	Real computeOrbitAngle( Real timeScale ) const;

	void applyForce( const Coord3D *force );		///< add the given acceleration

	const Coord3D *getPosition() { return &m_pos; }
	Real getSize() { return m_size; }
	Real getAngle() { return m_angleZ; }
	Real getAlpha() { return m_alpha; }
	const RGBColor *getColor() { return &m_color; }
	void setColor( RGBColor *color ) { m_color = *color; }

	Bool isInvisible();										///< return true if this particle is invisible
	Bool isCulled () {return m_isCulled;}				///< return true if the particle falls off the edge of the screen
	void setIsCulled (Bool enable) { m_isCulled = enable;}		///< set particle to not visible because it's outside view frustum

	void controlParticleSystem( ParticleSystem *sys ) { m_systemUnderControl = sys; }
	void detachControlledParticleSystem() { m_systemUnderControl = nullptr; }
	ParticleSystem *getSystem() const { return m_system; }

	// get priority of this particle ... which is the priority of the system it belongs to
	ParticlePriorityType getPriority();

	UnsignedInt getPersonality() { return m_personality; };
	void setPersonality(UnsignedInt p) { m_personality = p; };

	UnsignedInt getElapsedFrames() const;

protected:

	// snapshot methods
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

	void computeAlphaRate();							///< compute alpha rate to get to next key
	void computeColorRate();							///< compute color change to get to next key

public:
	Particle *				m_systemNext;
	Particle *				m_systemPrev;
	Particle *				m_overallNext;
	Particle *				m_overallPrev;

protected:
	ParticleSystem *	m_system;										///< the particle system this particle belongs to
	UnsignedInt				m_personality;							    ///< each new particle assigned a number one higher than the previous

	// most of the particle data is derived from ParticleInfo

	Coord3D						m_accel;														///< current acceleration
	UnsignedInt				m_lifetimeLeft;									///< lifetime remaining, if zero -> destroy
	UnsignedInt				m_createTimestamp;							///< frame this particle was created

	Real							m_alpha;																///< current alpha of this particle
	Real							m_alphaRate;														///< current rate of alpha change
	Int								m_alphaTargetKey;												///< next index into key array

	RGBColor					m_color;														///< current color of this particle
	RGBColor					m_colorRate;												///< current rate of color change
	Int								m_colorTargetKey;												///< next index into key array


	Bool							m_isCulled;														///< status of particle relative to screen bounds
	Bool							m_xferSystemUnderControl;							///< union tag to signal which field is active for systemUnderControl

public:
	Bool							m_inSystemList;
	Bool							m_inOverallList;

	union
	{
		ParticleSystemID	m_xferSystemUnderControlID;	///< xfer uses IDs to store pointers and looks them up after
		ParticleSystem *	m_systemUnderControl;			///< the particle system attached to this particle (not the system that created us)
	};

};

/**
 * All of the properties of a particle system, used by both ParticleSystemTemplates
 * and ParticleSystem classes.
 */
class ParticleSystemInfo : public Snapshot
{

public:

	ParticleSystemInfo();												///< to set defaults.

	// snapshot methods
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

	void validate();

	Bool m_isOneShot;														///< if true, destroy system after one burst has occurred

	enum ParticleShaderType
	{
		INVALID_SHADER=0, ADDITIVE, ALPHA, ALPHA_TEST, MULTIPLY,
		PARTICLE_SHADER_TYPE_COUNT
	}
	m_shaderType;																///< how this particle is rendered

	enum ParticleType
	{
		INVALID_TYPE=0, PARTICLE, DRAWABLE, STREAK, VOLUME_PARTICLE, SMUDGE, ///< is a particle a 2D-screen-facing particle, or a Drawable, or a Segment in a streak?
		PARTICLE_TYPE_COUNT
	}
	m_particleType;

	AsciiString m_particleTypeName;							///< if PARTICLE, texture filename, if DRAWABLE, Drawable name

#if PARTICLE_USE_XY_ROTATION
	GameClientRandomVariable m_angleX;										///< initial angle around X axis
	GameClientRandomVariable m_angleY;										///< initial angle around Y axis
#endif
	GameClientRandomVariable m_angleZ;										///< initial angle around Z axis
#if PARTICLE_USE_XY_ROTATION
	GameClientRandomVariable m_angularRateX;							///< initial angle around X axis
	GameClientRandomVariable m_angularRateY;							///< initial angle around Y axis
#endif
	GameClientRandomVariable m_angularRateZ;							///< initial angle around Z axis
	GameClientRandomVariable m_angularDamping;						///< angular velocity damping coefficient

	GameClientRandomVariable m_velDamping;								///< velocity damping factor

	GameClientRandomVariable m_lifetime;									///< lifetime of emitted particles
	UnsignedInt m_systemLifetime;								///< lifetime of the particle system

	GameClientRandomVariable m_startSize;									///< initial size of emitted particles
	GameClientRandomVariable m_startSizeRate;							///< change in start size of emitted particles
	GameClientRandomVariable m_sizeRate;									///< rate of change of size
	GameClientRandomVariable m_sizeRateDamping;						///< damping of size change


	UnsignedInt m_volumeParticleDepth;								///< how many layers deep to draw the particle, if >1

	struct RandomKeyframe
	{
		GameClientRandomVariable var;												///< the range of values at this keyframe
		UnsignedInt frame;												///< the frame number
	};


	RandomKeyframe m_alphaKey[ MAX_KEYFRAMES ];	///< alpha of particle
	RGBColorKeyframe m_colorKey[ MAX_KEYFRAMES ];	///< color of particle

	typedef Int Color;

	void tintAllColors( Color tintColor);
	void tintColorsAllFrames( Color tintColor);
	Real getPeakColor() const;	///< the brightest channel of any colour key

	GameClientRandomVariable m_colorScale;								///< color coefficient

	GameClientRandomVariable m_burstDelay;								///< time between particle emissions
	GameClientRandomVariable m_burstCount;								///< number of particles emitted per burst

	GameClientRandomVariable m_initialDelay;							///< delay before particles begin emitting

	Coord3D m_driftVelocity;										///< additional velocity added to all particles
	Real m_gravity;															///< gravity acceleration (global Z) for particles in this system

	AsciiString m_slaveSystemName;							///< if non-empty, create a system whose particles track this system's
	Coord3D m_slavePosOffset;										///< positional offset of slave particles relative to master's

	AsciiString m_attachedSystemName;						///< if non-empty, create a system attached to each particle of this system

	//-------------------------------------------------------
	// The direction and speed at which particles are emitted
	enum EmissionVelocityType
	{
		INVALID_VELOCITY=0, ORTHO, SPHERICAL, HEMISPHERICAL, CYLINDRICAL, OUTWARD,
		EMISSION_VELOCITY_TYPE_COUNT
	}
	m_emissionVelocityType;

	ParticlePriorityType m_priority;

	union
	{
		struct
		{
			GameClientRandomVariable x;												///< initial speed of particle along X axis
			GameClientRandomVariable y;												///< initial speed of particle along Y axis
			GameClientRandomVariable z;												///< initial speed of particle along Z axis
		}
		ortho;

		struct
		{
			GameClientRandomVariable speed;										///< initial speed of particle along random radial direction
		}
		spherical, hemispherical;

		struct
		{
			GameClientRandomVariable radial;									///< initial speed of particle in the disk
			GameClientRandomVariable normal;									///< initial speed of particle perpendicular to disk
		}
		cylindrical;

		struct
		{
			GameClientRandomVariable speed;										///< speed outward from emission volume
			GameClientRandomVariable otherSpeed;							///< speed along "other" axis, such as cylinder length
		}
		outward;
	}
	m_emissionVelocity;

	//----------------------------------------------------------
	// The volume of space where particles are initially created
	// Note that the volume is relative to the system's position and orientation
	enum EmissionVolumeType
	{
		INVALID_VOLUME=0, POINT, LINE, BOX, SPHERE, CYLINDER,
		EMISSION_VOLUME_TYPE_COUNT
	}
	m_emissionVolumeType;												///< the type of volume where particles are created

	union emissionVolumeUnion
	{
		// point just uses system's position

		// line
		struct
		{
			Coord3D start, end;
		}
		line;

		// box
		struct
		{
			Coord3D halfSize;
		}
		box;

		// sphere
		struct
		{
			Real radius;
		}
		sphere;

		// cylinder
		struct
		{
			Real radius;
			Real length;
		}
		cylinder;
	}
	m_emissionVolume;														///< the dimensions of the emission volume

	Bool m_isEmissionVolumeHollow;							///< if true, only create particles at boundary of volume

	enum ParticleAlignmentType CPP_11(: Int)
	{
		PARTICLE_ALIGNMENT_BILLBOARD = 0,		///< Align the particle toward the camera.
		PARTICLE_ALIGNMENT_XYPLANAR,		///< Align the particle on a flat horizontal surface.
		PARTICLE_ALIGNMENT_CONFORMING,		///< Align the particle as projected on the terrain.
		PARTICLE_ALIGNMENT_TYPE_COUNT
	};
	ParticleAlignmentType m_particleAlignment;		///< align particles toward the camera or with the XY plane.
	Bool m_isEmitAboveGroundOnly;								///< if true, only emit particles when the system is above ground.
	// TheSuperHackers @feature If true, each corner of a ground aligned quad takes the terrain
	// height beneath it, so the quad tilts to match the slope rather than lying flat across it.
	// Only meaningful with IsGroundAligned; a billboarded particle is unaffected either way.
	Bool m_conformToTerrain;
	Bool m_isParticleUpTowardsEmitter;					///< if true, align the up direction to be towards the emitter.
	Real m_orbitRate;														///< degrees a particle circles the emitter's vertical axis each second

	// Auto shades the system as flame when it rides a projectile of a FLAME weapon.
	enum FlameShaderMode
	{
		FLAME_SHADER_INVALID = 0,
		FLAME_SHADER_AUTO,
		FLAME_SHADER_YES,
		FLAME_SHADER_NO,

		FLAME_SHADER_COUNT
	};
	FlameShaderMode m_flameShader;

	// Auto shades the system as electricity when its texture is in GameData.ini's ElectricParticleTextures.
	enum ElectricShaderMode
	{
		ELECTRIC_SHADER_INVALID = 0,
		ELECTRIC_SHADER_AUTO,
		ELECTRIC_SHADER_YES,
		ELECTRIC_SHADER_NO,

		ELECTRIC_SHADER_COUNT
	};
	ElectricShaderMode m_electricShader;

	// Auto shades a streak system as a laser when its texture is in GameData.ini's LaserParticleTextures.
	enum LaserShaderMode
	{
		LASER_SHADER_INVALID = 0,
		LASER_SHADER_AUTO,
		LASER_SHADER_YES,
		LASER_SHADER_NO,

		LASER_SHADER_COUNT
	};
	LaserShaderMode m_laserShader;

	// Auto shades the system as ice when its texture is in GameData.ini's CryoParticleTextures.
	enum CryoShaderMode
	{
		CRYO_SHADER_INVALID = 0,
		CRYO_SHADER_AUTO,
		CRYO_SHADER_YES,
		CRYO_SHADER_NO,

		CRYO_SHADER_COUNT
	};
	CryoShaderMode m_cryoShader;

	enum WindMotion
	{
		WIND_MOTION_INVALID = 0,
		WIND_MOTION_NOT_USED,
		WIND_MOTION_PING_PONG,
		WIND_MOTION_CIRCULAR,

		WIND_MOTION_COUNT
	};
	WindMotion m_windMotion;				///< motion of the wind angle updating
	Real m_windAngle;								///< angle of the "wind" associated with this system
	Real m_windAngleChange;					///< current how fast the angle changes (higher=faster change)
	Real m_windAngleChangeMin;			///< min for angle change
	Real m_windAngleChangeMax;			///< max for angle change
	Real m_windMotionStartAngle;						///< (for ping pong) angle 1 of the ping pong
	Real m_windMotionStartAngleMin;					///< (for ping pong) min angle for angle 1
	Real m_windMotionStartAngleMax;					///< (for ping pong) max angle for angle 1
	Real m_windMotionEndAngle;							///< (for ping pong) angle 2 of the ping pong
	Real m_windMotionEndAngleMin;						///< (for ping pong) min angle for angle 2
	Real m_windMotionEndAngleMax;						///< (for ping pong) max angel for angle 2
	Byte m_windMotionMovingToEndAngle;			///< (for ping pong) TRUE if we're moving "towards" the end angle

};

//--------------------------------------------------------------------------------------------------------------

#ifdef DEFINE_PARTICLE_SYSTEM_NAMES

/**** NOTE: These MUST be kept in sync with the enumerations above *****/

static const char *const ParticleShaderTypeNames[] =
{
	"NONE",
	"ADDITIVE",
	"ALPHA",
	"ALPHA_TEST",
	"MULTIPLY",
	nullptr
};
static_assert(ARRAY_SIZE(ParticleShaderTypeNames) == ParticleSystemInfo::PARTICLE_SHADER_TYPE_COUNT + 1, "Incorrect array size");

static const char *const ParticleTypeNames[] =
{
	"NONE",
	"PARTICLE",
	"DRAWABLE",
	"STREAK",
	"VOLUME_PARTICLE",
	"SMUDGE",
	nullptr
};
static_assert(ARRAY_SIZE(ParticleTypeNames) == ParticleSystemInfo::PARTICLE_TYPE_COUNT + 1, "Incorrect array size");

static const char *const EmissionVelocityTypeNames[] =
{
	"NONE",
	"ORTHO",
	"SPHERICAL",
	"HEMISPHERICAL",
	"CYLINDRICAL",
	"OUTWARD",
	nullptr
};
static_assert(ARRAY_SIZE(EmissionVelocityTypeNames) == ParticleSystemInfo::EMISSION_VELOCITY_TYPE_COUNT + 1, "Incorrect array size");

static const char *const EmissionVolumeTypeNames[] =
{
	"NONE",
	"POINT",
	"LINE",
	"BOX",
	"SPHERE",
	"CYLINDER",
	nullptr
};
static_assert(ARRAY_SIZE(EmissionVolumeTypeNames) == ParticleSystemInfo::EMISSION_VOLUME_TYPE_COUNT + 1, "Incorrect array size");

static const char *const ParticlePriorityNames[] =
{
	"NONE",
	"WEAPON_EXPLOSION",
	"SCORCHMARK",
	"DUST_TRAIL",
	"BUILDUP",
	"DEBRIS_TRAIL",
	"UNIT_DAMAGE_FX",
	"DEATH_EXPLOSION",
	"SEMI_CONSTANT",
	"CONSTANT",
	"WEAPON_TRAIL",
	"AREA_EFFECT",
	"CRITICAL",
	"ALWAYS_RENDER",
	nullptr
};
static_assert(ARRAY_SIZE(ParticlePriorityNames) == NUM_PARTICLE_PRIORITIES + 1, "Incorrect array size");

static const char *const GroundAlignmentTypeNames[] =
{
	"Billboard",
	"Flat",
	"Conforming",
	nullptr
};
static_assert(ARRAY_SIZE(GroundAlignmentTypeNames) == ParticleSystemInfo::PARTICLE_ALIGNMENT_TYPE_COUNT + 1, "Incorrect array size");

static const char *const WindMotionNames[] =
{
	"NONE",
	"Unused",
	"PingPong",
	"Circular",
	nullptr
};
static_assert(ARRAY_SIZE(WindMotionNames) == ParticleSystemInfo::WIND_MOTION_COUNT + 1, "Incorrect array size");

static const char *const FlameShaderModeNames[] =
{
	"NONE", "Auto", "Yes", "No", nullptr
};
static_assert(ARRAY_SIZE(FlameShaderModeNames) == ParticleSystemInfo::FLAME_SHADER_COUNT + 1, "Incorrect array size");

static const char *const ElectricShaderModeNames[] =
{
	"NONE", "Auto", "Yes", "No", nullptr
};
static_assert(ARRAY_SIZE(ElectricShaderModeNames) == ParticleSystemInfo::ELECTRIC_SHADER_COUNT + 1, "Incorrect array size");

static const char *const ElectricStyleNames[] =
{
	"Classic", "Forked", "Subtle", "Storm", nullptr
};
static_assert(ARRAY_SIZE(ElectricStyleNames) == ELECTRIC_STYLE_COUNT + 1, "Incorrect array size");

static const char *const LaserShaderModeNames[] =
{
	"NONE", "Auto", "Yes", "No", nullptr
};
static_assert(ARRAY_SIZE(LaserShaderModeNames) == ParticleSystemInfo::LASER_SHADER_COUNT + 1, "Incorrect array size");

static const char *const CryoShaderModeNames[] =
{
	"NONE", "Auto", "Yes", "No", nullptr
};
static_assert(ARRAY_SIZE(CryoShaderModeNames) == ParticleSystemInfo::CRYO_SHADER_COUNT + 1, "Incorrect array size");

#endif

// Flame shading and heat haze settings. In an entry of its own a negative value, the default, takes GameData.ini's.
struct FlameShaderTuning
{
	FlameShaderTuning();
	Real warp;						///< how far the noise pushes the texture lookup, in texture widths
	Real heat;						///< how fast bright texels run to white
	Real flicker;					///< how far brightness swings with the noise, 0 for steady
	Real breakup;					///< how much the faint fringe breaks up, 0 for none
	Real noiseSize;				///< world units across one tile of flame noise
	Real rise;						///< flame noise tiles climbed per second
	Real hazeBend;				///< world units the haze bends the scene, measured at the flame
	Real hazeSize;				///< haze sprite size as a multiple of the flame's
	Real hazeLift;				///< haze sprite rise above the flame, as a multiple of its size
	Real hazeNoiseSize;		///< world units across one tile of haze noise
	Real hazeRise;				///< haze noise tiles climbed per second
	Real hazeMask;				///< how quickly the flame's brightness reaches full haze strength
};

#if RTS_ZEROHOUR
// Which liquid a ground system draws as, or none.
enum FluidShaderType CPP_11(: Int)
{
	FLUID_SHADER_NO,
	FLUID_SHADER_YES,				///< toxin, acid and the like
	FLUID_SHADER_RADIATION,

	FLUID_SHADER_COUNT
};

// Fluid pool settings. A negative value, the default, takes GameData.ini's, then the liquid's own.
struct FluidShaderTuning
{
	FluidShaderTuning();
	Real level;						///< how much of the particle's outline the pool fills
	Real murkiness;				///< how little of the ground shows through
	Real flow;						///< how fast the liquid moves
	Real ripples;					///< height of the ripples
	Real bubbling;				///< how many bubbles rise
	Real foam;						///< froth at the shoreline
	Real gloss;						///< strength of reflected sky and sun
	Real light;						///< light the liquid gives off
	Real particle;				///< how much of the particle texture's own look shows
};
#endif

/**
 * A ParticleSystemTemplate, used by the ParticleSystemManager to instantiate ParticleSystems.
 */
class ParticleSystemTemplate : public MemoryPoolObject, protected ParticleSystemInfo
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( ParticleSystemTemplate, "ParticleSystemTemplatePool" )

public:
	ParticleSystemTemplate( const AsciiString &name );

	void validate();

	/// Takes every setting from other except the name, for ParticleSystemExtend.
	void copyFrom( const ParticleSystemTemplate *other );

	const AsciiString& getName() const { return m_name; }

	// This function was made const because of update modules' module data being all const.
	ParticleSystem *createSlaveSystem( Bool createSlaves = TRUE ) const ;					///< if returns non-null, it is a slave system for use

	const FieldParse *getFieldParse() const { return m_fieldParseTable; }	///< Parsing from INI access
	static void parseRGBColorKeyframe( INI* ini, void *instance, void *store, const void* /*userData*/ );
	static void parseRandomKeyframe( INI* ini, void *instance, void *store, const void* /*userData*/ );
	static void parseRandomRGBColor( INI* ini, void *instance, void *store, const void* /*userData*/ );
	static void parseRandomRGBColorRate( INI* ini, void *instance, void *store, const void* /*userData*/ );

	Bool hasFlameTuning() const;	///< any FlameShaderTuning key is set on this system
	/// GameData.ini's flame settings, with this template's own on top when it is not null.
	static void resolveFlameTuning( const ParticleSystemTemplate *tmpl, FlameShaderTuning &tuning );
	/// The same from bare settings, for the draw modules that take the flame shader.
	static void resolveFlameTuning( const FlameShaderTuning *own, FlameShaderTuning &tuning );
	const FlameShaderTuning *peekFlameTuning() const { return &m_flameTuning; }
	/// FlameWarp to FlameRise, stored relative to a FlameShaderTuning. The haze keys stay with particle systems.
	static const FieldParse *getFlameTuningFieldParse();
	/// How much a cryo-shaded particle is drawn larger or smaller: this template's CryoParticleScale, else GameData.ini's.
	Real getCryoParticleScale() const;
	/// The same for an electric-shaded particle, from ElectricParticleScale.
	Real getElectricParticleScale() const;
	/// This template's own ElectricStyle, or null when it takes GameData.ini's.
	const Real *peekElectricStyle() const { return (m_electricStyle >= 0.0f) ? &m_electricStyle : nullptr; }
	/// Reads an ElectricStyle name into a Real, so it sits among the shader settings whose negative values take GameData.ini's.
	static void parseElectricStyle( INI* ini, void *instance, void *store, const void* userData );
	/// DisruptionShader and its settings, for sprites that bend the scene behind them.
	const DisruptionShaderInfo &getDisruption() const { return m_disruption; }
#if RTS_ZEROHOUR
	FluidShaderType getFluidShader() const { return m_fluidShader; }
	void resolveFluidTuning( FluidShaderTuning &tuning ) const;	///< the liquid's settings, with GameData.ini's and then this template's own on top
	Bool shouldBloom() const { return m_bloom; }
	Bool shouldCompensateBloomZoom() const { return m_bloomZoomCompensation; }
#endif

#if defined(GENONLINE)
	// GenOnline @feature arcticdolphin 29/11/2026 The content probes hash the template fields of loaded particle systems.
	void xferContentFields( Xfer *xfer ) { ParticleSystemInfo::xfer( xfer ); }

#endif
protected:
	friend class ParticleSystemManager;					///< @todo remove this friendship
	friend class ParticleSystem;								///< @todo remove this friendship

	// These friendships are naughty but necessary for particle editing.
	friend class DebugWindowDialog;							///< @todo remove this friendship when no longer editing particles
	friend void _updateAsciiStringParmsToSystem(ParticleSystemTemplate *particleTemplate);
	friend void _updateAsciiStringParmsFromSystem(ParticleSystemTemplate *particleTemplate);
	friend void _writeSingleParticleSystem( File *out, ParticleSystemTemplate *templ );

	static const FieldParse m_fieldParseTable[];			///< the parse table for INI definition

protected:
	AsciiString								m_name;													///< the name of this template

	// This has to be mutable because of the delayed initialization thing in createSlaveSystem
	mutable const ParticleSystemTemplate *m_slaveTemplate;		///< if non-null, use this to create a slave system

	FlameShaderTuning					m_flameTuning;
	Real											m_cryoParticleScale;						///< negative takes GameData.ini's
	Real											m_electricParticleScale;				///< negative takes GameData.ini's
	Real											m_electricStyle;								///< an ElectricStyle, negative takes GameData.ini's
	DisruptionShaderInfo			m_disruption;
#if RTS_ZEROHOUR
	FluidShaderType m_fluidShader;
	FluidShaderTuning m_fluidTuning;
	Bool m_bloom;
	Bool m_bloomZoomCompensation;
#endif

	// template attribute data inherited from ParticleSystemInfo class
};

/**
 * A particle system, responsible for creating Particles.
 * If a particle system has finished, but still has particles "in the air", it must wait
 * before destroying itself in order to ensure everything can be cleaned up if the system
 * is reset.
 */
class ParticleSystem : public MemoryPoolObject,
											 public ParticleSystemInfo
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( ParticleSystem, "ParticleSystemPool" )

public:

	ParticleSystem( const ParticleSystemTemplate *sysTemplate,
									ParticleSystemID id,
									Bool createSlaves );			///< create a particle system from a template and assign it this ID

	ParticleSystemID getSystemID() const { return m_systemID; }	///< get unique system ID

	void setPosition( const Coord3D *pos );			///< set the position of the particle system
	void getPosition( Coord3D *pos );				///< get the position of the particle system
	void setLocalTransform( const Matrix3D *matrix );	///< set the system's local transform
	void rotateLocalTransformX( Real x );				///< rotate local transform matrix
	void rotateLocalTransformY( Real y );				///< rotate local transform matrix
	void rotateLocalTransformZ( Real z );				///< rotate local transform matrix
	void setSkipParentXfrm(Bool enable) { m_skipParentXfrm = enable; } ///<disable transforming particle system with parent matrix.

	const Coord3D *getDriftVelocity() { return &m_driftVelocity; }	///< get the drift velocity of the system
	Real getOrbitRate() const { return m_orbitRate; }

	void attachToDrawable( const Drawable *draw );							///< attach this particle system to a Drawable
	void attachToObject( const Object *obj );									///< attach this particle system to an Object

	virtual Bool update( Int localPlayerIndex );								///< update this particle system, return false if dead
#if defined(GENONLINE)
	void updateHalfStep(); ///< move an attached trail to its parent and emit the first half of its next burst at the logic frame between two particle steps
#endif
	void updateWindMotion();							///< update wind motion

	void draw( Real timeScale ); ///< render update

	void setControlParticle( Particle *p );			///< set control particle

	void start();													///< (re)start a stopped particle system
	void stop();													///< stop a particle system from emitting
	void destroy();												///< stop emitting, and wait for particles to die, then destroy self

	void setVelocityMultiplier( const Coord3D *value ) { m_velCoeff = *value; }	///< set the velocity multiplier coefficient
	const Coord3D *getVelocityMultiplier() { return &m_velCoeff; }					///< get the velocity multiplier coefficient

	void setBurstCountMultiplier( Real value ) { m_countCoeff = value; }
	Real getBurstCountMultiplier() { return m_countCoeff; }

	void setBurstDelayMultiplier( Real value ) { m_delayCoeff = value; }
	Real getBurstDelayMultiplier() { return m_delayCoeff; }

	void setSizeMultiplier( Real value ) { m_sizeCoeff = value; }
	Real getSizeMultiplier() { return m_sizeCoeff; }

	/// Force a burst of particles to be emitted immediately.
	void trigger () { m_burstDelayLeft = 0; m_delayLeft = 0;}

	void setInitialDelay( UnsignedInt delay ) { m_delayLeft = delay; }

	const AsciiString& getParticleTypeName() const { return m_particleTypeName; }	///< return the name of the particles
	Bool isUsingParticles() const { return m_particleType == PARTICLE; }
	Bool isUsingDrawables() const { return m_particleType == DRAWABLE; }
	Bool isUsingStreak() const { return m_particleType == STREAK; }
	Bool isUsingSmudge() const { return m_particleType == SMUDGE; }
	Bool isUsingVolumeParticles() const { return m_particleType == VOLUME_PARTICLE; }
	UnsignedInt getVolumeParticleDepth() const { return m_volumeParticleDepth; }

	ParticleAlignmentType getParticleAlignment() const { return m_particleAlignment; }
	Bool isFieldParticle() const { return m_particleAlignment != PARTICLE_ALIGNMENT_BILLBOARD; }

	// TheSuperHackers @feature see m_conformToTerrain. Named to match the upstream
	// TheSuperHackers option of the same name, so a future port lines up.
	Bool shouldConformToTerrain() const { return m_particleAlignment == PARTICLE_ALIGNMENT_CONFORMING || (m_particleAlignment == PARTICLE_ALIGNMENT_XYPLANAR && m_conformToTerrain); }

	ParticleShaderType getShaderType() const { return m_shaderType; }

	Bool isFlame();		///< draw with the flame shader
	Bool isFlameSet() const { return m_flameShader == FLAME_SHADER_YES; }	///< FlameShader = Yes, which a streak needs since Auto is for sprites
	Bool isElectric();	///< draw with the electric shader
	Bool isLaser();		///< draw streaks with the laser shader
	Bool isCryo();		///< draw with the cryo shader, over any other

	void setSlave( ParticleSystem *slave );			///< set a slave system for us
	ParticleSystem *getSlave() { return m_slaveSystem; }
	void setMaster( ParticleSystem *master );  ///< make this a slave with a master
	ParticleSystem *getMaster() { return m_masterSystem; }
	const Coord3D *getSlavePositionOffset() { return &m_slavePosOffset; }

	void setSystemLifetime( UnsignedInt frames ) { m_systemLifetimeLeft = frames; }; ///< not the particle life, the system!... Lorenzen
	void setLifetimeRange( Real min, Real max );
	Bool isSystemForever() const {return m_isForever;}

	UnsignedInt getStartFrame() { return m_startTimestamp; }	///< return frame when this system was created
	Bool isDestroyed() const { return m_isDestroyed; }

	void setSaveable( Bool b );
	Bool isSaveable() const { return m_isSaveable; }

	/// called when the particle this system is controlled by dies
	void detachControlParticle( Particle *p ) { m_controlParticle = nullptr; }

	/// called to merge two systems info. If slaveNeedsFullPromotion is true, then the slave needs to be aware of how many particles
	/// to generate as well.
	static ParticleInfo mergeRelatedParticleSystems( ParticleSystem *masterParticleSystem, ParticleSystem *slaveParticleSystem, Bool slaveNeedsFullPromotion);

	/// @todo Const this (MSB)
	const ParticleSystemTemplate *getTemplate() { return m_template; }	///< get the template used to create this system

	// @todo Const this jkmcd
	Particle *getFirstParticle() { return m_systemParticlesHead; }

	void addParticle( Particle *particleToAdd );
	/// when a particle dies, it calls this method - ONLY FOR USE BY PARTICLE
	void removeParticle( Particle *p );
	UnsignedInt getParticleCount() const { return m_particleCount; }

	ObjectID getAttachedObject() { return m_attachedToObjectID; }

#if defined(RTS_DEBUG) || defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
	// The cached emitter transform includes its parent's orientation and bone offset.
	Bool getDebugWorldPosition( Coord3D *pos ) const
	{
		if( !m_debugWorldPositionValid )
		{
			return FALSE;
		}

		if( m_isIdentity )
		{
			pos->zero();
		}
		else
		{
			const Vector3 translation = m_transform.Get_Translation();
			pos->set( translation.X, translation.Y, translation.Z );
		}
		return TRUE;
	}

	// TheSuperHackers @feature Name of the FXList that spawned this system, for the debug name
	// overlay. An FXList is a group of particle systems, and nothing in a created system otherwise
	// records which list it came from -- the name exists only as the key in FXListStore's map --
	// so the nugget stamps it here as it creates the system. Empty for systems created directly
	// rather than through an FXList.
	void setFXListName( const AsciiString &name ) { m_fxListName = name; }
	const AsciiString &getFXListName( void ) const { return m_fxListName; }
#endif
	DrawableID getAttachedDrawable() { return m_attachedToDrawableID; }

	// Access to dynamically changing part of a particle system.
	void setEmissionVolumeSphereRadius( Real newRadius ) { if (m_emissionVolumeType == SPHERE) m_emissionVolume.sphere.radius = newRadius; }
	void setEmissionVolumeCylinderRadius( Real newRadius ) { if (m_emissionVolumeType == CYLINDER) m_emissionVolume.cylinder.radius = newRadius; }
	void setEmissionBoxHalfSize(Real newX, Real newY, Real newZ) {
		if (m_emissionVolumeType == BOX) {
			m_emissionVolume.box.halfSize.x = newX;
			m_emissionVolume.box.halfSize.y = newY;
			m_emissionVolume.box.halfSize.z = newZ;
		}
	}
	EmissionVolumeType getEmisionVolumeType() const { return m_emissionVolumeType; }
	ParticlePriorityType getPriority() const { return m_priority; }

	// Access to wind motion
	Real getWindAngle() { return m_windAngle; }
	WindMotion getWindMotion() { return m_windMotion; }

protected:

	struct VisibilityState
	{
		VisibilityState() : isShrouded(false) {}
		Bool isShrouded;
	};

	// snapshot methods
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

	virtual Particle *createParticle( const ParticleInfo *data,
																		ParticlePriorityType priority,
																		Bool forceCreate = FALSE );	///< factory method for particles

	void updateTransform();
	void applyParentTransform(const Matrix3D &parentXfrm);
	void applyLocalTransform();

	VisibilityState updateVisibility( Int localPlayerIndex );

	const ParticleInfo *generateParticleInfo( Int particleNum, Int particleCount );	///< generate a new, random set of ParticleInfo
#if defined(GENONLINE)
	void emitParticleBurst( Int count, ParticlePriorityType priority );	///< create count particles with their attached and slave particles
	Bool emitsOnHalfSteps() const;
#endif
	const Coord3D *computeParticlePosition();		///< compute a position based on emission properties
	const Coord3D *computeParticleVelocity( const Coord3D *pos );	///< compute a velocity vector based on emission properties
	const Coord3D *computePointOnUnitSphere();	///< compute a random point on a unit sphere

protected:
	Particle *				m_systemParticlesHead;
	Particle *				m_systemParticlesTail;

	UnsignedInt				m_particleCount;								///< current count of particles for this system
	ParticleSystemID	m_systemID;											///< unique id given to this system from the particle system manager

	DrawableID				m_attachedToDrawableID;					///< if non-zero, system is parented to this Drawable
	ObjectID					m_attachedToObjectID;						///< if non-zero, system is parented to this Object
#if defined(RTS_DEBUG) || defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
	Bool m_debugWorldPositionValid;
	AsciiString				m_fxListName;										///< FXList that spawned this system, debug overlay only
#endif

	Matrix3D					m_localTransform;								///< local orientation & position of system
	Matrix3D					m_transform;										///< composite transform of parent Drawable and local

	UnsignedInt				m_burstDelayLeft;								///< when zero, emit a particle burst
	UnsignedInt				m_delayLeft;										///< decremented until zero

	UnsignedInt				m_startTimestamp;								///< timestamp when this particle system was (re)started
	UnsignedInt				m_systemLifetimeLeft;						///< lifetime remaining for entire particle system
	UnsignedInt				m_personalityStore;							///< increments each time it is assigned to each new particle
																										///< so that each particle gets an ever greater number

	Real							m_accumulatedSizeBonus;					///< For a system that wants to make particles start bigger and bigger.  StartSizeRate

	Coord3D						m_velCoeff;											///< scalar value multiplied by all velocity parameters
	Real							m_countCoeff;										///< scalar value multiplied by burst count
	Real							m_delayCoeff;										///< scalar value multiplied by burst delay
	Real							m_sizeCoeff;										///< scalar value multiplied by initial size

	Coord3D						m_pos;													///< this is the position to emit at.
	Coord3D						m_lastPos;											///< this is the previous position we emitted at.

	Coord3D						m_posOffset;                                        ///< local (to parent transform) offset for created particles

	ParticleSystem *	m_slaveSystem;									///< if non-NULL, another system this one has control of
	ParticleSystemID	m_slaveSystemID;								///< id of slave system (if present)

	ParticleSystem *	m_masterSystem;									///< if non-null, the system that controls this one
	ParticleSystemID	m_masterSystemID;								///< master system id (if present);

	const ParticleSystemTemplate *	m_template;						///< the template this system was constructed from
	Particle *											m_controlParticle;		///< if non-null, this system is controlled by this particle

	Bool							m_isLocalIdentity;										///< if true, the matrix can be ignored
	Bool							m_isIdentity;													///< if true, the matrix can be ignored
	Bool							m_isForever;													///< System has infinite lifetime
	Bool							m_isStopped;													///< if stopped, do not emit particles
	Bool							m_isDestroyed;												///< are we destroyed and waiting for particles to die
	Bool							m_isFirstPos;													///< true if this system hasn't been drawn before.
	Bool							m_isSaveable;													///< true if this system should be saved/loaded
	Bool							m_skipParentXfrm;											///< true if this system is already in world space.
	Bool							m_flameKnown;													///< the Auto answer is worked out, at first draw once the projectile has launched
	Bool							m_flameAuto;													///< the Auto answer
	Bool							m_electricKnown;											///< the electric Auto answer is worked out
	Bool							m_electricAuto;												///< the electric Auto answer
	Bool							m_laserKnown;													///< the laser Auto answer is worked out
	Bool							m_laserAuto;													///< the laser Auto answer
	Bool							m_cryoKnown;													///< the cryo Auto answer is worked out
	Bool							m_cryoAuto;														///< the cryo Auto answer
#if defined(GENONLINE)
	Int m_halfStepBurstLeft; ///< particles the next step still emits of the burst the half step began, or -1 without one
	Bool m_isShroudedAtStep; ///< shroud state of the last particle step, which the half step reuses
#endif


	// the actual particle system data is inherited from ParticleSystemInfo

};


//--------------------------------------------------------------------------------------------------------------
/**
 * The particle system manager, responsible for maintaining all ParticleSystems
 */
// TheSuperHackers @tweak The particle render update is now decoupled from the logic step.
// The lifetime management and the velocity and rate changes remain coupled to the logic step.
// The render updates integrate exactly one logic time step per logic frame, regardless of how many render updates
// fall into it, so the particles follow the same course as in the original update.
//
class ParticleSystemManager : public SubsystemInterface,
															public Snapshot
{

public:

	typedef std::list<ParticleSystem*> ParticleSystemList;
	typedef ParticleSystemList::iterator ParticleSystemListIt;
	typedef std::hash_map<ParticleSystemID, ParticleSystemListIt, rts::hash<ParticleSystemID>, rts::equal_to<ParticleSystemID>/**/> ParticleSystemIDMap;
	typedef std::hash_map<AsciiString, ParticleSystemTemplate *, rts::hash<AsciiString>, rts::equal_to<AsciiString>/**/> TemplateMap;

	ParticleSystemManager();
	virtual ~ParticleSystemManager() override;

	virtual void init() override;									///< initialize the manager
	virtual void reset() override;									///< reset the manager and all particle systems
	virtual void update() override;								///< logic update for all particle systems
	virtual void draw() override;									///< render update for all particle systems

	void reloadEditedIni();		///< picks up particle system INI files saved while the game runs, in cheat builds

	virtual Bool isDummy() const { return false; }

	virtual Int getOnScreenParticleCount() = 0;   ///< returns the number of particles on screen
  virtual void setOnScreenParticleCount(int count);

	ParticleSystemTemplate *findTemplate( const AsciiString &name ) const;
	ParticleSystemTemplate *findParentTemplate( const AsciiString &name, int parentNum ) const;
	ParticleSystemTemplate *newTemplate( const AsciiString &name );

	/// given a template, instantiate a particle system
#if RETAIL_COMPATIBLE_CRC
	virtual ParticleSystem *createParticleSystem( const ParticleSystemTemplate *sysTemplate, Bool createSlaves = TRUE );
#else
	ParticleSystem* createParticleSystem(const ParticleSystemTemplate* sysTemplate, Bool createSlaves = TRUE);
#endif

	/** given a template, instantiate a particle system.
		if attachTo is not null, attach the particle system to the given object.
		return the particle system's ID, NOT its pointer.
	*/
	ParticleSystemID createAttachedParticleSystemID( const ParticleSystemTemplate *sysTemplate,
																				Object* attachTo,
																				Bool createSlaves = TRUE );

	/// find a particle system given a unique system identifier
	ParticleSystem *findParticleSystem( ParticleSystemID id );

	/// destroy the particle system with the given id (if it still exists)
	void destroyParticleSystemByID(ParticleSystemID id);

	/// return iterators to the particle system template
	TemplateMap::iterator beginParticleSystemTemplate() { return m_templateMap.begin(); }
	TemplateMap::iterator endParticleSystemTemplate() { return m_templateMap.end(); }
	TemplateMap::const_iterator beginParticleSystemTemplate() const { return m_templateMap.begin(); }
	TemplateMap::const_iterator endParticleSystemTemplate() const { return m_templateMap.end(); }

	/// destroy attached systems to object
	void destroyAttachedSystems( Object *obj );

	void setLocalPlayerIndex(Int index)	{m_localPlayerIndex=index;}
	void addParticle( Particle *particleToAdd, ParticlePriorityType priority );
	void removeParticle( Particle *particleToRemove );
	Int removeOldestParticles( UnsignedInt count, ParticlePriorityType priorityCap );
	UnsignedInt getParticleCount() const { return m_particleCount; }

	UnsignedInt getFieldParticleCount()     const { return m_fieldParticleCount; }
	UnsignedInt getUpdateCount()            const { return m_updateCount; }	///< particle updates run so far, which paces what changes once per update
#if defined(GENONLINE)
	UnsignedInt getParticleStepFrame() const { return m_particleBaseFrame - m_skippedBaseFrames; } ///< base frame count of the particle steps actually taken
#endif

	UnsignedInt getParticleSystemCount() const { return m_particleSystemCount; }

	// @todo const this jkmcd
	ParticleSystemList &getAllParticleSystems() { return m_allParticleSystemList; }

	const std::vector<ParticleSystem *> &getParticleSystemArray();	///< the same systems in the same order, for loops over all of them

	virtual void doParticles(RenderInfoClass &rinfo) = 0;
	virtual void queueParticleRender() = 0;

	virtual void preloadAssets( TimeOfDay timeOfDay );

	// these are only for use by particle systems to link and unlink themselves
	void friend_addParticleSystem( ParticleSystem *particleSystemToAdd );
	void friend_removeParticleSystem( ParticleSystem *particleSystemToRemove );

protected:

	// snapshot methods
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

	void completeLogicFrameDrawUpdate(); ///< render update for the rest of the current logic frame
	void drawSystems( Real timeScale ); ///< render update for all particle systems
	void drawUpToPhase( Real logicFramePhase ); ///< integrate the part of the logic frame that is not drawn yet

	Particle *m_allParticlesHead[ NUM_PARTICLE_PRIORITIES ];
	Particle *m_allParticlesTail[ NUM_PARTICLE_PRIORITIES ];

	ParticleSystemID m_uniqueSystemID;					///< unique system ID to assign to each system created

	ParticleSystemList m_allParticleSystemList;

	UnsignedInt m_particleCount;
	UnsignedInt m_fieldParticleCount; ///< this does not need to be xfered, since it is evaluated every frame
	UnsignedInt m_particleSystemCount;
	Int m_onScreenParticleCount;                ///< number of particles displayed on screen per frame
	Int m_localPlayerIndex;	///<used to tell particle systems which particles can be skipped due to player shroud status
	Real m_drawnLogicFramePhase; ///< How far the render updates have integrated the current logic frame, ranging 0 to 1.
	UnsignedInt m_updateCount;
#if defined(GENONLINE)
	UnsignedInt m_particleBaseFrame; ///< logic base frame of the last particle step
	UnsignedInt m_skippedBaseFrames; ///< base frames the logic ran ahead without a particle step
	Bool m_hasParticleBaseFrame;
	Bool m_tookHalfStep; ///< the half step of the current base frame has run
#endif

private:
	TemplateMap m_templateMap;		///< a hash map of all particle system templates
	std::vector<ParticleSystem *> m_systemArray;
	Bool m_systemArrayChanged; ///< the list changed since m_systemArray was filled
	ParticleSystemIDMap m_systemMap; ///< each particle system's place in m_allParticleSystemList, by ID
};


// TheSuperHackers @feature bobtista 31/01/2026
// ParticleSystemManager that does nothing. Used for Headless Mode.
// Does not load particle system templates and does not create particle systems.
class ParticleSystemManagerDummy : public ParticleSystemManager
{
public:
#if RETAIL_COMPATIBLE_CRC
	// The creation of particle systems needs to be handled explicitly,
	// because they're not destroyed in the update function anymore.
	virtual ParticleSystem* createParticleSystem(const ParticleSystemTemplate* sysTemplate, Bool createSlaves = TRUE) override { return nullptr; }

	// Must not overload init to keep loading the particle system templates,
	// which are unfortunately needed to preserve the correct logic crc.
#else
	virtual void init() override {}
	virtual void reset() override {}
#endif
	virtual void update() override {}
	virtual void draw() override {}

	virtual Bool isDummy() const override { return true; }

	virtual Bool isXferEnabled() const override { return FALSE; }

	virtual Int getOnScreenParticleCount() override { return 0; }
	virtual void doParticles(RenderInfoClass &rinfo) override {}
	virtual void queueParticleRender() override {}

protected:
	virtual void crc( Xfer *xfer ) override {}
	virtual void xfer( Xfer *xfer ) override {}
	virtual void loadPostProcess() override {}
};

/// The particle system manager singleton
extern ParticleSystemManager *TheParticleSystemManager;

class DebugDisplayInterface;
extern void ParticleSystemDebugDisplay( DebugDisplayInterface *dd, void *, FILE *fp = nullptr );
