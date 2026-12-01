# Locomotors

## Hover thrusters and strafing

`HOVER` locomotors can bob and rock while stationary or in motion. The existing lift
settings still control the vehicle's physical ride height. The thruster motion moves the
model around that height while the vehicle's movement and collision use its usual position.

| Setting | Default | Effect |
| --- | --- | --- |
| `HoverBobHeight` | `0` | Peak vertical movement in world units above or below the normal ride height. |
| `HoverBobFrequency` | `0` | Bob and rock cycles per second. A positive value enables either effect when its amplitude is positive. |
| `HoverRockAngle` | `0` | Peak pitch and roll in degrees from the thruster motion. |
| `HoverStrafe` | `No` | Lets the vehicle move toward its next waypoint immediately while the hull turns toward it at the configured turn rate. |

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

The projectile stays at ground height on both uphill and downhill paths. Small bumps and ramps
below the angle limit do not trigger ground impacts. A steeper uphill slope triggers the normal
projectile collision at the foot of the slope. Downhill slopes do not block it.
The engine checks the path at intervals of at most one world unit, including when a projectile
crosses a whole cliff face in one frame. The angle is measured along the direction of travel.

For the sonic wave in [issue #45](https://github.com/triatomic/contraZH/issues/45), add these lines
to `SonicWaveLocomotor`:

```ini
  StickToGround = Yes
  GroundCollisionAngle = 45
```

`45` is a starting value. Choose an angle above the map's ramp slopes and below its cliff slopes.
To keep the wave from homing on a moving target, use `TryToFollowTarget = No` in its
`MissileAIUpdate` module.

The mode applies only to projectiles with a current locomotor. Falling and freefall behavior
take precedence. Object collisions and configured water collisions still apply.
The slope check also applies during the missile's final direct move toward its target.
Entering water triggers a configured water collision even while the projectile follows the ground.
Omitting `GroundCollisionAngle` preserves existing movement and collision behavior.

Enabling the mode changes the simulation. All players and replays need the same INI definitions
and an executable that supports this setting.
