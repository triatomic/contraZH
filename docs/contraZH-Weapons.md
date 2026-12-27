# Weapon.ini

## Fanatic training

A weapon can grant experience to surviving, trainable units with the `FANATIC` KindOf
after its impact. Set these fields on each weapon that should grant experience.

```ini
  FanaticExperience = 10
  FanaticExperienceRadius = 60
```

The radius measures horizontal distance from the impact to the unit's center. It is
independent of the damage radius. Each eligible unit gets the configured amount once
per impact. A player upgrade must be complete for the unit's owner. An object upgrade
must be present on the unit itself.

Use `FanaticExperienceSources = OWNER` to count only the witness's own player's
blasts. `ALLIES` counts blasts from other allied players. Use `OWNER ALLIES` to
count both. The default `ANY` allows blasts from any side, and `NONE` disables the
reward. Set this on the blast weapon, independently of `RadiusDamageAffects`.

Both numeric fields default to zero. The effect requires positive values and a valid
[FanaticExperienceUpgrade](contraZH-GameData.md#fanatic-training-upgrade) in `GameData.ini`.
[Issue #238](https://github.com/triatomic/contraZH/issues/238).


## RequiresTransportOccupants

`RequiresTransportOccupants = Yes` makes a weapon usable only while its source contains at least
one passenger. The default is `No`. Works in `WeaponExtend`.

* The weapon button is disabled while the transport is empty.
* Target checks, weapon selection, and firing reject an empty transport.
* Loading a passenger enables the weapon subject to its usual shot and reload delays.
* Pair this with `CreateObject` and `UseTransportOccupants = Yes` in the weapon's `FireOCL`.
* Cargo does not replace clip ammunition. Use `ClipSize = 0` and `AutoReloadsClip = Yes` for cargo-only firing.

Changes simulation when enabled. [Issue #126](https://github.com/triatomic/contraZH/issues/126).

## LineOfSightGraceHeight

* `LineOfSightGraceHeight = 0` - (Default. Terrain that rises this many feet above the firing line
does not block the shot.)

Units with `ATTACK_NEEDS_LINE_OF_SIGHT` only fire when the terrain between them and the target stays
below the firing line. The line runs from the top of the shooter to the target's centre, or to the
ground for a force-attacked spot, so long-range shots graze the terrain near the target and small
bumps block them. The unit then drives closer to fire. A grace height lets terrain rise that far
above the line before it counts as blocking.

```
Weapon EmperorSniperGun
  AttackRange            = 325.0
  LineOfSightGraceHeight = 8.0
End
```

Notes:
* Only units with `ATTACK_NEEDS_LINE_OF_SIGHT` test terrain before an attack, so the key does nothing
for others there. Immobile units skip that test and ignore the key.
* The current weapon's grace also applies when a unit scans for enemies it can see.
* A negative value is an INI error.
* A hill taller than the grace height still blocks the shot.
* Works in `WeaponExtend`.

Changes when units fire; affects replays when set.
([#120](https://github.com/triatomic/contraZH/issues/120))

## RadiusDamageIgnoresHeight

Makes a weapon's radius damage reach a vertical column instead of a sphere, for orbital beams that should also hit
aircraft above their target.

* `RadiusDamageIgnoresHeight = No` - (`Yes` measures `PrimaryDamageRadius` and `SecondaryDamageRadius` sideways only, so
a victim's height does not matter. Damage taper uses the same sideways distance.)

The column has no top or bottom, so it hits units on a bridge and under it.

```ini
Weapon OrbitalLaserWeapon
  PrimaryDamage = 100.0
  PrimaryDamageRadius = 30.0
  RadiusDamageIgnoresHeight = Yes
  RadiusDamageAffects = ALLIES ENEMIES NEUTRALS AIRBORNE   ; only hit what is in the air
End
```

## RadiusDamageAffects AIRBORNE

* `AIRBORNE` - (New `RadiusDamageAffects` value. Radius damage only hits units that count as air targets for anti-air
weapons.)

List it together with the sides to hit, such as `ENEMIES AIRBORNE`. On its own it hits nothing around the target. The
unit the weapon is aimed at always takes damage. A unit counts as an air target while it is higher than the
`AirborneTargetingHeight` of its locomotor, so landed aircraft, ships and units on a bridge are not hit, and neither
are parachutists, missiles or vehicles thrown into the air. Do not combine it with `NOT_AIRBORNE`. Other modules that
take the same list of values, such as `AffectsTargets`, ignore it.

## RadiusDamageAffects NOT_AIRBORNE

Radius damage with `NOT_AIRBORNE` hits hover and amphibious units.

A unit counts as hovering when its current locomotor has `Appearance = HOVER` and no `AIR` in `Surfaces`, and it is no
higher than `AirborneTargetingHeight` above the ground, bridge or water. A locomotor without `AirborneTargetingHeight`
never counts, so set it on every hover unit.

The same units set off mines and demo traps, and are caught by
[spike traps](contraZH-Objects-and-Modules.md#spiketrapupdate). Mines need no extra `GeometryHeight` for this.

## Gradual Clip Reload

Refill a clip one round at a time instead of all at once, so a weapon that fired only part of its clip is back
in action sooner. `AutoReloadsClip` accepts a new value for this; the retail values are unchanged.

* `AutoReloadsClip = YES` - (Retail values: `YES` refills the whole clip in `ClipReloadTime` once it runs empty;
`NO` never refills it; `RETURN_TO_BASE` refills only after landing at an airfield. New: `GRADUAL` loads a single
round every `ClipReloadTime / ClipSize`, up to a full clip.)
* `ClipReloadDelay = 0` - (`GRADUAL` only. Quiet time owed after the last shot before any round starts loading.
Defaults to 0, which still waits out one shot cycle. Ignored by the other reload types.)

With `GRADUAL`, rounds only load while the weapon is not attacking: a round cannot even begin until the weapon has
been quiet for `ClipReloadDelay`, so a weapon working through a target gains nothing between its shots however slow
its rate of fire, and the clip only refills once the firing stops. `ClipReloadDelay` never falls below one shot
cycle, so leaving it out still keeps a burst from feeding itself. When the clip runs empty the weapon waits for one
round and then fires again, rather than waiting out the whole clip, and it keeps waiting one round at a time for as
long as it keeps shooting. There is no return-to-base prerequisite, so aircraft with a `GRADUAL` weapon do not fly
home to rearm. Rate-of-fire bonuses scale the round the same way they scale `ClipReloadTime`, and a bonus that
changes mid-round carries the progress across instead of restarting it.

Notes:
- `AutoReloadWhenIdle` is ignored on a `GRADUAL` weapon. The clip already refills on its own, so a forced idle
reload would only cut the round timer short.
- `ClipSize = 0` means an unlimited clip and has no rounds to count, so `GRADUAL` behaves exactly like `YES`.
- `ClipReloadTime / ClipSize` is the time per round once loading starts, so a clip empties in `ClipSize` shots
whatever the rate of fire, and tops back up in about `ClipReloadDelay` plus `ClipReloadTime` of quiet.
- While the clip is empty and waiting for its first round the weapon reports no ammo, so the reload animation and
the command button clock run for that one round. A partly filled clip shows its real count on the ammo pips.
- `ShareWeaponClip` is not supported with `GRADUAL`: a shared clip is decremented from another weapon slot, which
has no firing object to scale the round with.
- `WeaponReloadSharedAcrossSets` carries the round timer only when both weapon sets use `GRADUAL`; mixing it with a
non-gradual weapon drops the timer, and it restarts on the next shot.
- Modules that derive a shot index from the clip (`FireWeaponAdvancedUpdate`, `KodiakUpdate` scatter patterns)
assume a clip that only drains, so their sequence restarts as rounds come back.

## SuppressContainerFireOrder

Set `SuppressContainerFireOrder = Yes` in a `Weapon` definition to keep explicit fire commands for that weapon from ordering the parent unit’s passengers, riders, and add-ons to attack the same target. For the Immolator, set it on the firewall weapon. The default is `No`. Ordinary attack orders and automatic target acquisition work as before.

## FireFXPenetrates

The tracer and ray effects of a `FireFX` end where the shot is stopped, instead of flying through to the middle of the
target. This is on for every weapon and needs no INI change. It only changes what is drawn, never damage.

* Weapons with a `ProjectileObject` end their FX at the first [shield field](contraZH-Objects-and-Modules.md#shieldfieldbehavior)
or building that stops the projectile. Buildings count by the weapon's `ProjectileCollidesWith`, so by default the FX
passes through the shooter's own buildings, as the bullets do.
* Weapons without one pass through buildings in between, as their damage does, and end at the wall of a targeted building.

`FireFXPenetrates = Yes` in a `Weapon` turns this off, for a railgun or beam that should pierce what it hits. The default
is `No`. An instant-hit weapon still ends its FX at a shield field with `BlockBeams`.

Notes:
- Buildings are tested by their `Geometry`, not their model. FX stop in the air where the geometry is larger than the model.
- `DumbProjectileBehavior` projectiles with a `FirstHeight` or `SecondHeight` above 20 fly an arc, so their FX are left alone.
- An instant-hit weapon fired right against the targeted building keeps its FX aimed at the middle of the building.
- A tracer lives for its distance divided by `Speed`, times `DecayAt`. A tracer drawn by a W3D animation moves at the speed of
that animation, so it overshoots if the animation is faster than `Speed` or `DecayAt` is above `1.0`.

## Extra Damage Types

Twelve more generic `DamageType` values, for any weapon, armor or `DamageFX` entry:

* `THERMITE`
* `TORNADO`
* `EXTRA_1` to `EXTRA_10`

They deal plain health damage and have no special logic, so `THERMITE` does not set anything on fire. An armor without
a line for one of them uses its `Armor = DEFAULT` value, or 100% if it has none.
