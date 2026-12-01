# Locomotors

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
travel, and `FrontWheelTurnAngle` sets how far the front pods steer. Use the tread bone
fields in place of the tire bone fields for these pivots.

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
