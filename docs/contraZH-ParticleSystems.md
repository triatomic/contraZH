# ParticleSystem.ini

## Reloading while the game runs

Cheat builds reload the particle systems within a second of saving `Data\INI\ParticleSystem.ini` or
an `.ini` file in `Data\INI\ParticleSystem`. Adding or deleting such a file counts too. A message in
the top left corner confirms the reload.

* Only loose files are watched, not ones inside a `.big` archive.
* Effects created after the save use the new values. Running effects keep most of their old ones.
* An error changes nothing, and `d3d9render.txt` names its block, line and key.
* Changes a map's `map.ini` makes to the reloaded systems are lost until the map loads again.
* Nothing reloads during a multiplayer match. A save made then takes effect after it.

## Muzzle smoke attached to barrels

Draw modules can use `WeaponFireParticleSys` to create smoke on each shot and keep its
emitter attached to the firing muzzle. See [Weapon fire particles](contraZH-Objects-and-Modules.md#weapon-fire-particles)
for the syntax, lifetime requirements and migration from smoke-only condition transitions.

## Priority at the particle cap

At `MaxParticleCount`, a new particle replaces the oldest one from the lowest priority below
its own. Retail removed the old particle but often refused the new one as well, so even
`CRITICAL` effects had gaps. This changes only what is drawn.
If too few lower-priority particles exist, the new one is still refused.

`Priority = ALWAYS_RENDER` ignores the cap and the detail level. Use it for ground fields that
mark a danger area. These particles still count toward the cap, so many of them leave less
room for other effects.

## Stealth visibility

Particle systems attached to an object or its drawable stop emitting while the object is
undetected and stealthed to the viewing player. Emission resumes when the object becomes visible.
This covers `TransitionDamageFX`, model `ParticleSysBone` effects and automatic damage smoke
created by `ActiveBody` from model bones and the `AutoSmokeParticle*` settings in `GameData.ini`.
Allies, detected objects and observers use the existing object visibility rules.
Particles already emitted finish their normal lifetime.

## Attached particle trails

`PerParticleAttachedSystem` samples its controlling particle at the end of each movement step.
This keeps trails aligned with effects that offset their initial position to account for that step,
such as `ShotgunProjectileObjects` with both line endpoints at `X:-16 Y:0 Z:0`.
The controlling particle still moves smoothly between updates.

## FXList offsets

FXList `ParticleSystem` entries default to `OrientOffset = Yes`, matching vanilla offset rotation.
Effects such as the ICBM detonation spread their offsets with the missile's rotation.
Set `OrientOffset = No` to keep offsets in world axes when `OrientToObject` and `OrientXY` are also `No`.
This controls the spawn offset; `OrientToObject` controls the particle system's orientation.

## Bloom

`Bloom = Yes` is the default. Set `Bloom = No` on a particle system to exclude its particles
from the bloom pass while keeping their normal appearance.
The FX tuner's INI entries mode exposes `Bloom` under each particle system's `System` controls.

```ini
ParticleSystem MyBeamEffect
  Shader = ADDITIVE
  Bloom = No
  ; Other particle settings go here.
End
```

The global `Bloom` setting must be enabled for particles or objects to glow. Only additive
particles feed bloom; alpha-blended effects and smudges do not. The flag applies to sprites,
streaks and other additive particle types supported by the existing bloom renderer.
`ParticleSystemExtend` inherits the parent's flag and can override it with `Bloom = Yes` or `No`.
FX lists that spawn the particle system use its flag; there is no separate FXList key.

`BloomZoomCompensation = No` is the default. Set it to `Yes` on a particle system to keep its
glowing sprites and streak widths at their default-camera screen size when zoomed out.
The system must use `Shader = ADDITIVE` and `Bloom = Yes`, and global bloom must be on.
Streak paths still follow their world positions. `ParticleSystemExtend` inherits the setting
and can override it. The FX tuner exposes the flag under each particle system's `System` controls.

```ini
ParticleSystem MyGlowEffect
  Shader = ADDITIVE
  Bloom = Yes
  BloomZoomCompensation = Yes
End
```

## Fluid shading

`FluidShader` draws a ground particle system as a thin film of liquid on wet ground. The bright parts
of the particle texture drift in it as glowing specks in the particle's colour, and some scatter past
its edge. The ground shows through, darkened, bent by slow ripples and tinted by depth, and stays damp
a little way around the ragged shoreline. Bubbles rise and pop, froth gathers along parts of the shore,
and the sky and sun glint on the surface.

* `FluidShader = No` - (Default. Draws the plain particles.)
* `FluidShader = Yes` - (Toxin, acid, oil and the like.)
* `FluidShader = Radiation` - (A clearer, brighter liquid that glows and flashes at single points.)

The system needs `IsGroundAligned = Yes` or `Conforming`, `Type = PARTICLE`, a texture, and
`Shader = ADDITIVE` or `ALPHA`. Any other system draws as if `FluidShader` were `No`. A pool takes
precedence over cryo, flame and electric shading.

These keys work in a `ParticleSystem` block and in `GameData.ini`. A key the system leaves out takes
the `GameData.ini` value, for both liquids alike. A key that neither sets takes the value of the
liquid below. Cheat builds reload changes to the `GameData.ini` keys while a map runs.

| Key | `Yes` | `Radiation` | Effect |
| --- | --- | --- | --- |
| `FluidLevel` | `0.8` | `0.8` | How much of the particle's outline the pool fills, from 0 to 1. |
| `FluidMurkiness` | `0.5` | `0.32` | How little of the ground shows through, from 0 to 1. |
| `FluidFlow` | `0.5` | `0.45` | How fast the liquid moves. 0 leaves it almost still. |
| `FluidRipples` | `0.55` | `0.5` | Height of the ripples. 0 is a flat surface. |
| `FluidBubbling` | `0.45` | `0.2` | How many bubbles rise and pop. 0 draws none. |
| `FluidFoam` | `0.45` | `0.15` | Froth along the shoreline. 0 draws none. |
| `FluidGloss` | `0.7` | `0.6` | Strength of the sky and sun on the surface. |
| `FluidLight` | `0.35` | `0.4` | Light the liquid gives off. It does not light the terrain around it. |
| `FluidParticle` | `0.58` | `0.6` | How much of the particle texture's own look shows, from 0 to 1. |

```ini
ParticleSystemExtend MyRadiationPool ExistingPool
  IsGroundAligned = Yes
  FluidShader = Radiation
  FluidFlow = 0.8
  FluidLight = 0.6
End
```

Notes:
* The hue comes from the particle texture and colour keys. Brighter colour keys make stronger specks.
* Overlapping particles add up to one pool with one shoreline. Systems also run together when they
draw the same liquid with the same settings. Others draw over each other.
* Colour keys that fade to black and falling alpha drain the pool.
* The liquid lies on the terrain, with or without `ConformToTerrain`. A system that does not conform
and lies more than 12 units above the terrain, as on a bridge, keeps its plain particles.
* A negative value counts as left out.
* `ParticleSystemExtend` inherits the switch and the keys.
* Bloom takes its glow from the plain particles.
* It requires the D3D9 build, shader model 3 and a card that blends into float targets. Others draw the
plain particles, as do `FluidShaders = No` in `Options.ini` and `CONTRA_FLUIDSHADER=0` before launch.
* The keys of the first fluid shader are still accepted but do nothing. They are `FluidWarp`,
`FluidNoiseSize`, `FluidSpeed`, `FluidBody`, `FluidBubbles`, `FluidBubbleSize`, `FluidEdge` and `FluidGlow`.

## D3D9 billboard rendering

* The game builds camera-facing particle quads on the GPU when shader model 3 hardware is available.
* Texture atlases, particle colours, rotation, soft fading and shader effects keep their existing settings.
* Instancing works with `SkipTranslucencySort = No` and preserves triangle sorting with other translucent geometry.
* Each half of a sorted particle quad keeps its place in the sorted order; bloom, haze and disruption passes can instance independently.
* Streaks, volume particles, and ground-aligned particles use the existing renderer.
* Set the environment variable `CONTRA_PARTICLE_INSTANCING=0` before starting the game to compare with CPU-built quads.

## ConformToTerrain

* `ConformToTerrain = No` - (Default. `Yes` opts a single effect into terrain conforming.)

Ground aligned, non-billboarded, flat particles are built as a mesh from the terrain heightmap, like
decals, instead of a flat quad that cuts through hills.

Notes:
* Opt-in per effect; retail effects are unchanged.
* Requires `IsGroundAligned = Yes` on the same effect; billboarded and multi-layer volume particles do not conform.
* `IsGroundAligned = Conforming` (TheSuperHackers' form) turns terrain conforming on without `ConformToTerrain`.
* `GroundAlignment` is another name for `IsGroundAligned`. Both keys take `Billboard` (same as `No`), `Flat` (same as `Yes`) and `Conforming`.
* Flat ground becomes one quad; only uneven ground is meshed cell by cell.
* Only the part on screen is meshed. Past 160 cells per side the mesh stops at coarser cells.
* Flame, electric and cryo shaders shade the terrain mesh, and fluid pools always follow the ground. Flame heat haze and disruption
also follow the mesh, and cryo and electric particle-scale settings change its footprint.
* Ground meshes retain their surface coverage instead of soft-fading against the terrain they follow.
* Flame and electric terrain shaders require shader model 2.0a and keep warped edges inside the
original particle footprint. Other particle shaders keep their existing hardware requirements.

## OrbitRate

* `OrbitRate = 0` - (Default. Degrees per second the particles circle the emitter's vertical axis.)

Each particle turns around the place its emitter had when the particle appeared, while its own
velocity carries it in, out, up or down, so debris and dust can swirl around a tornado or a vortex.
A positive rate turns counter-clockwise seen from above, and a negative rate clockwise.

Notes:
* Particles of one system turn at 70% to 130% of the rate, so they pass each other.
* The velocity turns with the particle. With `VelocityType = OUTWARD` an inward speed stays inward.
* A moving emitter leaves its particles circling where they appeared, as a swirling wake.
* Put the system on the object's origin, since a system on an offset bone circles that bone.

## Snow move effects

A vehicle showing its `SNOW` model state swaps its move particles for the system of the same name
ending in `Snow`.

```
ParticleSystem RocketBuggyDust      ; Dust = RocketBuggyDust in the draw module
ParticleSystem RocketBuggyDustSnow  ; used instead on snow
```

* `W3DTankDraw` - (`TreadDebrisLeft` and `TreadDebrisRight`. The defaults become
`TrackDebrisDirtLeftSnow` and `TrackDebrisDirtRightSnow`.)
* `W3DTruckDraw` - (`Dust`, `DirtSpray` and `PowerslideSpray`.)
* `W3DTankTruckDraw` - (All five keys above.)

Notes:
* A name without a `Snow` system keeps its normal effect, so nothing has to be defined.
* Follows the unit's own snow state, including a per-object weather override set in WorldBuilder.

## ParticleSystemExtend

See [Extend Blocks](contraZH-Extend.md#particlesystemini).
