# Locomotors

## Numbered upgraded locomotor sets

`SET_NORMAL_UPGRADED2` through `SET_NORMAL_UPGRADED16` provide additional sets for
normal movement. Select one with `ExplicitLocomotorType` on a `LocomotorSetUpgrade`.
For example, an elite unit can switch to a faster locomotor.

```ini
  Locomotor = SET_NORMAL_UPGRADED2 EliteFanaticLocomotor
  Behavior = LocomotorSetUpgrade ModuleTag_EliteSpeed
    TriggeredBy = Upgrade_Veterancy_ELITE
    ExplicitLocomotorType = SET_NORMAL_UPGRADED2
  End
```

The selected upgrade applies whenever the unit uses its normal movement set,
including when it returns from a temporary set such as `SET_PANIC`. The most recent
locomotor upgrade selects the set. Each set can define locomotors for multiple
surfaces. `EnableUpgrade = No` switches back to the base normal set.
[Issue #238](https://github.com/triatomic/contraZH/issues/238).


## Fly-off locomotor set

`SET_FLYOFF` is the set a payload transport uses while it climbs away after its last drop. See
[DeliverPayload FlyOffTime](contraZH-Object-Creation-List.md#deliverpayload-flyofftime).

## Independent tread pods

`W3DTankTruckDraw` can move each named tread pod to the terrain under its pivot and align
it to the local slope. The pods use visual suspension, and the chassis still uses its
normal `TREADS` movement. Each bone is optional.

The Omega Cannon's existing pivots can be configured in its draw module.

```ini
  LeftFrontTreadBone  = TIREL01
  RightFrontTreadBone = TIRER01
  LeftRearTreadBone   = TIREL02
  RightRearTreadBone  = TIRER02
```

In `OmegaTankLocomotor`, set `Appearance = TREADS` and `HasSuspension = Yes`. The existing
`MaximumWheelExtension` and `MaximumWheelCompression` settings limit the pods' vertical
travel, and `FrontWheelTurnAngle` sets how far the front pods steer. The front pods reverse
their steering angle when the vehicle backs up, just like tires. Use the tread bone fields
in place of the tire bone fields for these pivots.

A pod can hang from an arm. The arm swings up and down about its own pivot to carry the pod
over the terrain, and only the pod steers and tilts. Each pod's bone must be a direct child
of its arm's bone in the model, and each pod needs its own arm. A pod without an arm moves
up and down by itself.

```ini
  LeftFrontTreadArmBone  = ARML01
  RightFrontTreadArmBone = ARMR01
  LeftRearTreadArmBone   = ARML02
  RightRearTreadArmBone  = ARMR02
```

Place the arm's pivot where the arm joins the hull.
[Issue #464](https://github.com/triatomic/contraZH/issues/464).

## Hover thrusters and strafing

`HOVER` locomotors can bob and rock while stationary or in motion. The existing lift
settings still control the vehicle's physical ride height. The thruster motion moves the
model around that height while the vehicle's movement and collision use its usual position.

| Setting | Default | Effect |
| --- | --- | --- |
| `HoverBobHeight` | `0` | Peak vertical movement in world units above or below the normal ride height. |
| `HoverBobFrequency` | `0` | Bob and rock cycles per second. A positive value enables either effect when its amplitude is positive. |
| `HoverRockAngle` | `0` | Peak pitch and roll in degrees from the thruster motion. |
| `HoverStrafe` | `No` | Lets the vehicle move toward its next waypoint immediately while the hull turns toward it at the configured turn rate. With `CanMoveBackwards`, reverse-move orders turn the rear toward it instead. Other units block the vehicle by the way it travels, whichever way the hull points. |

Strafing uses the vehicle's existing speed, acceleration, and braking. Every player needs
the same strafing setting for multiplayer and replays.

These settings give the Centurion's `HoverTankLocomotor` a subtle bob and let it move broadside
while turning. A negative `LateralVelocityRollFactor` lowers the side the vehicle slides toward.

```ini
  HoverBobHeight = 0.55
  HoverBobFrequency = 0.8
  HoverRockAngle = 1.4
  HoverStrafe = Yes
  LateralVelocityRollFactor = -0.003
```

## Vehicle cornering roll

`FOUR_WHEELS` and `TREADS` locomotors can lean the chassis outward while turning. The lean
increases with forward speed and turn rate. It eases toward the other side through an
S-turn and settles as the vehicle straightens or stops. The effect is visual.

| Setting | Default | Effect |
| --- | --- | --- |
| `TurnRollFactor` | `0` | Degrees of roll per unit of estimated sideways acceleration in world units per second squared. |
| `MaxTurnRoll` | `0` | Maximum added cornering roll in degrees, in either direction. |

Both settings must be positive to enable the effect. The roll adds to the chassis motion
from terrain, recoil, and the existing acceleration settings.

Add these lines to `HumveeLocomotor` in your local `Locomotor.ini` as a starting point.

```ini
  TurnRollFactor = 0.06
  MaxTurnRoll    = 8
```

On flat ground, send the Humvee through alternating left and right turns. The outside edge
should drop on each turn. Repeat at a lower speed to check that the lean decreases.

## Ground-following projectiles

`GroundCollisionAngle` lets a projectile follow terrain while colliding with steep uphill slopes.
Use it with `StickToGround = Yes` on the projectile's locomotor.

| Setting | Default | Effect |
| --- | --- | --- |
| `GroundCollisionAngle` | `0` | Maximum uphill slope in degrees above horizontal. `0` disables this mode. Enabled values must be greater than `0` and less than `90`. |
| `GroundFollowHeight` | `0` | Vertical clearance above the terrain in world units. Requires `StickToGround = Yes` and a positive `GroundCollisionAngle`. |

The projectile maintains its configured clearance on both uphill and downhill paths. Small bumps and ramps
below the angle limit do not trigger ground impacts. A steeper uphill slope triggers the normal
projectile collision at the foot of the slope. Downhill slopes do not block it.
The engine checks the path at intervals of at most one world unit, including when a projectile
crosses a whole cliff face in one frame. The angle is measured along the direction of travel
using the terrain beneath the projectile.

For the sonic wave in [issue #45](https://github.com/triatomic/contraZH/issues/45), add these lines
to `SonicWaveLocomotor`:

```ini
  StickToGround = Yes
  GroundCollisionAngle = 45
  GroundFollowHeight = 2
```

`45` is a starting value for the angle. Choose an angle above the map's ramp slopes and below its
cliff slopes. `2` raises the projectile itself by two world units, which also raises its collision position.
To keep the wave from homing on a moving target, use `TryToFollowTarget = No` in its
`MissileAIUpdate` module.

The mode applies only to projectiles with a current locomotor. Falling and freefall behavior
take precedence. The slope check and height offset also apply during the missile's final
direct move toward its target. Object collisions use the projectile's raised position.
Projectiles configured to collide with water can pass over water if their clearance keeps
them above the water surface.
Omitting `GroundCollisionAngle` preserves existing movement and collision behavior.

Enabling the mode changes the simulation. All players and replays need the same INI definitions
and an executable that supports this setting.

## Temporary locomotor boosts

Add these fields to a `WeaponBonusUpdate` on an ability marker. A targeted `OCLSpecialPower`
can spawn the marker with `CreateLocation = CREATE_AT_LOCATION`. A unit can also run the
update itself to pulse around its own position.

```ini
Behavior = WeaponBonusUpdate ModuleTag_Blitz
  TempLocomotorLevel   = TWO
  TempLocomotorSpeed   = 130%
  BonusDuration       = 5000
  BonusDelay          = 10000
  BonusRange          = 100
  AffectsTargets      = ALLIES
  RequiredAffectKindOf = VEHICLE
  ForbiddenAffectKindOf = AIRCRAFT
End
```

For a single pulse, give the marker a `DeletionUpdate` that removes it after the first
pulse and before `BonusDelay`. The boost lasts for `BonusDuration` milliseconds on
each recipient after the marker disappears.

| Setting | Default | Effect |
| --- | --- | --- |
| `TempLocomotorLevel` | `NONE` | `ONE`, `TWO`, and `THREE` enable the effect in ascending priority. |
| `TempLocomotorSpeed` | `100%` | Scales maximum movement speed. `130%` gives a 30% boost. Other speed modifiers and explicit speed caps still apply. |
| `RequiredAffectKindOf` | Empty | The recipient must have every listed KindOf. |
| `ForbiddenAffectKindOf` | Empty | The recipient is excluded if it has any listed KindOf. |

A higher level replaces the active one. A lower level is ignored while a higher level
is active. Reapplying the same level refreshes its duration and uses the new percentage.
When the boost expires, the unit moves at the speed of its current permanent locomotor.
Upgrades and terrain changes can still switch locomotors during the boost.

The active level sets `TEMP_LOCOMOTOR_ONE`, `TEMP_LOCOMOTOR_TWO`, or
`TEMP_LOCOMOTOR_THREE` for draw modules. Omit `BonusConditionType` for a speed-only
marker. Set it to apply a weapon bonus alongside the speed boost.
