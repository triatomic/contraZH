# GameData.ini

## Fanatic training upgrade

Set `FanaticExperienceUpgrade` inside the `GameData` block to choose the upgrade
required by every [weapon that grants fanatic experience](contraZH-Weapons.md#fanatic-training).

```ini
  FanaticExperienceUpgrade = Upgrade_FanaticTraining
```

Define the named upgrade in `Upgrade.ini`. For a player upgrade, the witnessing
unit's owner must have completed it. For an object upgrade, the witnessing unit
must have it. The setting defaults to empty, which disables the experience reward.


## Building sales

Set `SellDelay` and `SellDuration` in `GameData.ini` or override either field in an `Object` definition. Both fields use milliseconds.

| Field | Default | Effect |
| --- | ---: | --- |
| `SellDelay` | 0 | A building must reach this age before it can be sold. Every ownership change restarts the timer. |
| `SellDuration` | 6000 | The time from starting the sale to receiving the refund. A value of 0 completes the sale on the next logic update. |

A building cannot start a sale during capture or while an enemy sticky charge is attached. The owner's own or allied attachments, such as a booby trap, do not block the sale. Skirmish AI keeps captured structures unless its scripts order a sale.

A building can only be sold while its command set has a `SELL` button that the match allows. This applies to players, the AI and scripts.

### Selling in campaign and challenge

These keys decide whether [NEEDS_SELL_RULE](contraZH-CommandButtons.md#needs_sell_rule) sell buttons work in single player missions. Skirmish and multiplayer use the [Sell Buildings](contraZH-Maps-and-Setup.md#sell-buildings) lobby rule and ignore them.

```ini
GameData
  CampaignSellBuildings_Easy    = No   ; (default = No)
  CampaignSellBuildings_Normal  = No   ; (default = No)
  CampaignSellBuildings_Hard    = No   ; (default = No)
  ChallengeSellBuildings_Easy   = No   ; (default = No; campaigns with IsChallengeCampaign)
  ChallengeSellBuildings_Normal = No   ; (default = No)
  ChallengeSellBuildings_Hard   = No   ; (default = No)
End
```

* A `GameData` block in a mission's `map.ini` can set any of the keys for that map.
* The setting applies to the player, the AI and mission scripts.
* Changes the simulation.

## Super weapon and super unit limits in challenge

These keys limit how many super weapons and super units the player can have in Generals' Challenge
missions (campaigns with `IsChallengeCampaign`). `0` means unlimited.

```ini
GameData
  ChallengeSuperweaponLimit_Easy   = 0   ; (default = 0)
  ChallengeSuperweaponLimit_Normal = 0   ; (default = 0)
  ChallengeSuperweaponLimit_Hard   = 0   ; (default = 0)
  ChallengeSuperUnitLimit_Easy     = 0   ; (default = 0)
  ChallengeSuperUnitLimit_Normal   = 0   ; (default = 0)
  ChallengeSuperUnitLimit_Hard     = 0   ; (default = 0)
End
```

* The limits apply to objects with `MaxSimultaneousOfType = DeterminedBySuperweaponRestriction`. Those with the `STRUCTURE` KindOf use the super weapon limit and all others use the super unit limit.
* Each type is counted on its own, so a limit of 5 allows 5 of each super unit. Types that share a `MaxSimultaneousLinkKey` are counted together. Queued units and structures under construction count too.
* The AI is not limited.
* A `GameData` block in a mission's `map.ini` can set any of the keys for that map.
* Changes the simulation.

## Veterancy experience defaults

Set `ExperienceValueBonus_<rank>` for kill rewards and `ExperienceRequiredBonus_<rank>` for
promotion thresholds in the `GameData` block. Both accept the suffixes `Veteran`, `Elite`,
`Heroic`, `Four` and `Five`. The bonuses accept decimals such as `45.5%` and default to disabled. A negative setting disables
a bonus and `0%` repeats the previous rank's number.

```ini
  ExperienceValueBonus_Veteran = 45%
  ExperienceValueBonus_Elite   = 45%
  ExperienceValueBonus_Heroic  = 45%
  ExperienceRequiredBonus_Elite  = 45%
  ExperienceRequiredBonus_Heroic = 45%
```

With these defaults, `ExperienceValue = 56` fills Veteran through Heroic, and
`ExperienceRequired = 0 167` fills Elite and Heroic. Each bonus increases the previous rank's
integer value and rounds to the nearest whole point. An omitted promotion threshold stays
unreachable if the previous threshold is unreachable. The Veteran requirement bonus needs
a positive Regular requirement as its base.

The game applies bonuses when it reads the corresponding object field. Absolute numbers
and [object percentages](contraZH-Objects-and-Modules.md#veterancy-experience) take precedence.

## Guard target visibility

`GuardRequiresVisibility` defaults to `No`, preserving guard mode's ability to acquire
unseen targets. Set it to `Yes` inside the `GameData` block in `GameData.ini` to require
new guard targets to be visible to the guarding player, including through shared vision.
Fogged and unexplored targets are excluded, including shared team targets.

```ini
  GuardRequiresVisibility = Yes
```

The setting applies to guard-position, guard-object, guard-area and tunnel network guard
target searches.
Existing attacks and retaliation keep their normal behavior. Enabling this setting changes
the simulation, so multiplayer clients and replay playback need matching values.

## Headlight aim

`HeadlightPerConeAim` defaults to `Yes`, so each cone of a `HEADLIGHT` mesh aims in its own direction.
Set it to `No` to use the mesh's shared direction. The game reads this setting at launch.
See [Headlights](dx9-Environment.md#headlights) for the other headlight settings.

## Path tracing light radius, brightness and softness

These settings control the light cast by particles, lasers and emissive meshes while
the Graphics menu's `Path tracing` option is enabled. They affect drawing only.

| Key | Default | Effect |
| --- | --- | --- |
| `PathTracingLightMaxRadius` | `25.0` | Caps light radius in world units. Smaller lights keep their original radius; `0` means no cap. |
| `PathTracingLightBrightness` | `0.75` | Multiplies emitted light. `0.25` gives one quarter of the brightness. |
| `PathTracingLightSoftness` | `0.4` | Size of the glowing patch each light shines from, as a fraction of its radius, up to `1`. Higher spreads the light evenly and lowers its peak. `0` lights from a point, with a bright spot next to each lamp. `Fast` path tracing always does. |

Zero or negative brightness disables this light spill. A negative radius cap means no cap.
The cap, brightness and softness are independent. These keys do not change the emitting sprites,
lit windows or the legacy laser ground glow itself.

Start with these values to limit large light pools and reduce brightness. Add the keys inside the
existing `GameData` block in `GameData.ini`.

```ini
  PathTracingLightMaxRadius = 30.0
  PathTracingLightBrightness = 0.25
```

Cheat builds reload changes to these keys while a map runs. Other builds read them
at launch. A radius cap of `0`, brightness of `1.0` and softness of `0` preserve the original appearance.

## Fluid defaults

`FluidLevel`, `FluidMurkiness`, `FluidFlow`, `FluidRipples`, `FluidBubbling`, `FluidFoam`,
`FluidGloss`, `FluidLight` and `FluidParticle` set the defaults for particle systems with
`FluidShader = Yes` or `Radiation`. Each system can override them. A key left out, or below 0, keeps
toxin and radiation on values of their own. See
[Fluid shading](contraZH-ParticleSystems.md#fluid-shading) for those values and what each key does.

## Storm defaults

`SandStorm...` keys set defaults for `Type = SAND`; `SnowStorm...` keys set defaults for
`Type = SNOW`. For example, `SnowStormGrainCount` supplies an omitted `GrainCount` in an object's
`W3DStormDraw` module or an FXList's `Storm` block. Explicit block values override these defaults.
See [Storms](dx9-Environment.md#key-names-and-overrides) for all 19 keys and examples.

## Tree sway

The breeze sways shrubbery that has a [SwayClientUpdate](contraZH-Objects-and-Modules.md#swayclientupdate)
and trees drawn by `W3DTreeDraw`. It rolls over the map in waves along the wind.

```ini
GameData
  TreeSwayDirection = 60     ; degrees the breeze blows towards; 0 is the map's +X and 90 is +Y
  TreeSwayAngle = 3.15       ; degrees plants sway back and forth
  TreeSwayLean = 3.15        ; degrees plants lean with the breeze
  TreeSwayTime = 5000        ; ms one sway takes
  TreeSwayRandomness = 20%   ; how much plants differ in strength and timing
  TreeSwayWaveLength = 600   ; world units from one wave to the next
  TreeSwayGusts = 30%        ; how much the sway swells and drops as gusts pass
  TreeLeafBend = 100%        ; how far leaves bend past the plant's lean
  TreeLeafFlutter = 100%     ; strength of the leaves' flutter
End
```

These are the defaults. Set them for every map in `GameData.ini`, or for one map in a `GameData` block
of its `map.ini`. A map needs only the keys it changes.

The script action `Set wind sway amount and direction` overrides the first five keys from the moment it
runs until the map ends. Its time is in frames, 30 to a second, and its randomness runs from 0 to 1.
The other four keys have no script action and always apply.

- `TreeSwayAngle = 0` and `TreeSwayLean = 0` together turn the breeze off.
- `TreeSwayWaveLength = 0` sways everything at the same time. One wave passes in `TreeSwayTime`, so a
  longer wave also travels faster.
- `TreeSwayRandomness`, `TreeSwayGusts` and the `TreeLeaf` keys do not apply to `W3DTreeDraw` trees.
- Leaves keep still, and only lean with the plant, while it fades, is shrouded or is lit by a point light.
- Cheat builds reload these keys when `GameData.ini` is saved while a map runs. The saved values then
  replace the map's own until the map is loaded again.

## Map brightness limits

`GameData.ini` limits how dark or bright the map can get while something changes its light. This covers
[Dynamic Time](contraZH-Maps-and-Setup.md#dynamic-time), `TornadoUpdate`, a fading
`TimeOfDayOverrideUpdate` and `GlobalLightingModifierUpdate`, alone or together.

```ini
GameData
  MapBrightnessMin = 30%   ; (default = 30%; darkest flat ground can get; 0% removes the limit)
  MapBrightnessMax = 85%   ; (default = 85%; brightest flat ground can get; 100% stops at full brightness)
End
```

* The percentage is the light on flat, open ground, where 100% is full brightness. The stock night is
about 28% and most day maps are around 70%.
* A map whose own light is outside the limits keeps it, and its own light becomes the limit.
* Only the sun and ambient light change. Per-pixel dynamic lights, path tracing lights and glowing ground
textures keep their full brightness, so lamps stand out in the dark.
* Maps without any of these effects look the same as before.
* `map.ini` can set both keys for one map.
* Client-side; does not affect replays.

## Thrown turrets

A land vehicle that explodes can lose its turret. The unit's own turret, barrel included, breaks off at
the angle it was aiming, tumbles through the air, bounces and comes to rest on the ground. It lies there
for a while, then sinks. The wreck is left without a turret.

```ini
GameData
  TurretThrowChance = 50%       ; chance that a turret flies; 0% turns the feature off
  TurretThrowHeight = 40        ; how high the strongest throw goes
  TurretThrowDistance = 40      ; how far the strongest throw goes
  TurretThrowSpin = 360         ; fastest tumble, in degrees per second
  TurretThrowLifetime = 6000    ; ms a turret lies before it sinks
  TurretThrowDeathTypes = ALL -NONE -CRUSHED -SPLATTED -FLOODED -POISONED -POISONED_BETA -POISONED_GAMMA -EXTRA_6 -CHRONO -BLACK_HOLE
  TurretThrowParticleSystem = SmallFlamingDebris   ; follows the turret until it rests
  TurretThrowBounceSound = VehicleDebris
End
```

These are the defaults. Single units can change the chance and the height, and wrecks can name bones to
hide. See [Thrown turrets](contraZH-Objects-and-Modules.md#thrown-turrets) for those keys.

* It works on every `VEHICLE` that is not an `AIRCRAFT`, `BOAT` or `SHIP` and whose draw module names a
turret bone. Vehicles in the air, in water, inside a transport or hidden from the player keep theirs.
* Each turret of a vehicle with several rolls its own chance. A turret mounted on another flies with it.
* Additive meshes on the turret, such as laser glows and barrel flashes, are turned off when it flies. So
are meshes that the vehicle was hiding at that moment.
* Crew on the turret do not fly with it. The game takes as crew every mesh that an `UNMANNED` condition
state hides and the same state without `UNMANNED` does not, and every
mesh attached below one.
* Backface culling is off on a flying turret, so the sides that its model leaves open show the inside of the
other faces. The vehicle keeps its culling.
* Turret debris from the unit's own death effect is hidden when the real turret flies, so there are never
two. The game tells it by mesh names that start with `TUR`, `BARREL` or `BRL`.
* Turrets land on the ground and on bridges. They pass through buildings and units.
* The object `GenericDebris` with its `W3DDebrisDraw` must exist, as it does in the stock game.
* Client-side. Thrown turrets hurt nothing, block nothing and do not affect replays or online play. They
are not saved, and each player sees them fly a different way.

## Unknown keys and blocks are skipped

An INI key or block the game does not know is logged to `DebugLogFile.txt` (player builds need `-log`) and skipped instead of
crashing the game or WorldBuilder. Retail asserted on an unknown key in debug builds and threw on
an unknown block in every build, so a mod INI written for a newer exe could not load on an older
one. An unknown block is skipped up to its `End`, which also covers a new key that opens a nested
block. A known key with a bad value still fails the load.

## Subdual Damage Defaults

Global defaults for the subdual, jamming, frozen and chrono values that otherwise repeat on every
ActiveBody. Any number of blocks may appear; each one can be restricted to a KindOf and can
exclude a KindOf.

```
SubdualDamageDefaults
  SubdualDamageCap        = MaxHealth * 2
  SubdualDamageHealRate   = 500
  SubdualDamageHealAmount = MaxHealth / 16.25
  JammingDamageCap        = MaxHealth * 2
  JammingDamageHealRate   = 500
  JammingDamageHealAmount = MaxHealth / 16.25
  FrozenDamageCap         = MaxHealth * 2
  FrozenDamageHealRate    = 500
  FrozenDamageHealAmount  = MaxHealth / 16.25
  ChronoDamageHealRate    = 500
  ChronoDamageHealAmount  = MaxHealth * 0.1
End

SubdualDamageDefaults
  KindOf                  = PROJECTILE
  SubdualDamageCap        = MaxHealth
  SubdualDamageHealRate   = 1000
End

SubdualDamageDefaults
  KindOf                  = VEHICLE
  ForbiddenKindOf         = AIRCRAFT DRONE
  FrozenDamageCap         = MaxHealth * 3
End
```

Every key is optional. `KindOf` takes a list of KindOf bits and matches an object that has any of
them; a block without `KindOf` matches every object. `ForbiddenKindOf` takes the same list and
skips the block for any object that has any of those bits, whatever `KindOf` says. Both may be
omitted. Blocks are searched from last to first, so
put general blocks first and specific ones after them. A map's own `GameData` block appends its
`SubdualDamageDefaults` after the global ones and therefore wins.

Cap and HealAmount values take one of these forms:

* `1000` - (A fixed value.)
* `MaxHealth` - (The unit's max health.)
* `MaxHealth * 2` - (A multiple of max health.)
* `MaxHealth / 16.25` - (A fraction of max health.)

`MaxHealth` is the unit's max health at the moment it is used, so a cap written as `MaxHealth * 2`
grows with veterancy health bonuses just as the subdue threshold does. HealRate values are
durations in milliseconds as before.

Precedence for each value on each unit:

1. The value written on the unit's ActiveBody, if present. An explicit `SubdualDamageCap = 0`
   still means immune.
2. The last matching `SubdualDamageDefaults` block that sets that value.
3. Zero for subdual, jamming and frozen. For chrono, `ChronoDamageHealRate` and
   `ChronoDamageHealAmountPercent` from GameData.

The same value forms are accepted on ActiveBody itself, and ActiveBody also accepts
`ChronoDamageHealRate` and `ChronoDamageHealAmount`; see the [jamming](contraZH-Objects-and-Modules.md#jamming-activebody-fields) and [frozen](contraZH-Objects-and-Modules.md#frozen-activebody-fields) ActiveBody fields.

## InfantryPoisonDefaults

Put `InfantryPoisonDefaults` inside `GameData` to change the [poison profile](contraZH-Objects-and-Modules.md#poisonedbehavior) for infantry without an explicit module. The game uses the following values even if you omit the block.

```ini
GameData
  InfantryPoisonDefaults
    PoisonDamageInterval = 100
    PoisonDuration = 3000
  End
End
```

Both timings use milliseconds. The interval must be positive. The duration runs from the last dose. Infantry with an explicit module use these timings for any omitted plain fields. The block accepts the same Beta and Gamma keys as `PoisonedBehavior`. Both tiers start disabled until you set their upgrade triggers.

## Subdual Overlay Textures

A texture can be drawn over units taking jamming or frozen damage, or protected by an iron curtain. Each overlay has its own key
set; the effect is off until a texture is named.

Visible contained objects, including Overlord add-ons and carrier passengers, inherit their
container's overlay intensity. This only changes rendering; replays are unaffected.

```
JammingOverlayTexture  = JammingFX.tga
JammingOverlayScrollU  = 0.5
JammingOverlayScrollV  = 0.0
JammingOverlayScale    = 1.0
JammingOverlayColor    = R:255 G:255 B:255
JammingOverlayAdditive = Yes

FrozenOverlayTexture   = FrostFX.tga
FrozenOverlayScrollU   = 0.0
FrozenOverlayScrollV   = 0.0
FrozenOverlayScale     = 1.0
FrozenOverlayColor     = R:255 G:255 B:255
FrozenOverlayAdditive  = No

IronCurtainOverlayTexture  = CurtainFX.tga
IronCurtainOverlayScrollU  = 0.0
IronCurtainOverlayScrollV  = 0.0
IronCurtainOverlayScale    = 1.0
IronCurtainOverlayColor    = R:255 G:255 B:255
IronCurtainOverlayAdditive = Yes
```

The values shown are the defaults apart from the texture names. See
[Subdual Jamming](contraZH-Objects-and-Modules.md#subdual-jamming),
[Subdual Frozen](contraZH-Objects-and-Modules.md#subdual-frozen)
and [Iron Curtain](contraZH-Objects-and-Modules.md#iron-curtain)
for what each key does and how the overlays stack.

## BatchParticles

* `BatchParticles = No` - (Default. `Yes` draws consecutive particle systems that share a texture,
blend mode and billboard mode in a single call.)

Batches plain particle systems into one 512-point buffer, 15 to 30 percent cheaper per
TheSuperHackers. Streak, volume and terrain-conforming systems are never batched.

Notes:
* Particle systems with nothing on screen are now skipped regardless of the option.
* Ported from TheSuperHackers commit `de20ae0cb` (Ronin and Mauller).

## TextureAtlas

* `TextureAtlas = No` - (Default. `Yes` packs particle textures into shared atlas pages, so alpha
and additive systems with different textures batch into the same draws.)

Plain alpha and additive particle systems draw from 2304x2304 pages with premultiplied blending.
One blend state covers both modes, and the translucency sorter merges neighbouring triangles that
share a page into one draw. Batches no longer break on texture or blend changes.
Alpha-test and multiply systems also share pages, keeping their original texels and blend modes.

Notes:
* Implies batching for the systems it covers, whatever `BatchParticles` says.
* Additive particles now depth-sort with smoke instead of drawing after it, so smoke in front of
a fire covers it.
* Textures are packed the first time they draw, at most two per frame, and the pages are cleared between maps. Up to four
pages per map; when they fill up, the oldest page is emptied and its textures pack again as they draw.
* The key was named `ParticleAtlas` before; an exe reads only the name it was built with.
* Not covered: streak, volume and terrain-conforming systems, systems with
the flame, cryo, electric or disruption shaders, non power-of-two textures and ones smaller than
16 pixels. The glow pass also keeps the old path.
* Each texture keeps five mip levels, so very distant sprites alias a little more.
* Adapted from stephanmeesters' [texture atlas work for TheSuperHackers](https://github.com/TheSuperHackers/GeneralsGameCode/pull/3557).

## SkipTranslucencySort

* `SkipTranslucencySort = No` - (Default. `Yes` draws translucent triangles in submission order
instead of depth-sorting them every frame.)

Skips the per-frame CPU sort of every translucent triangle, which is costly with many particles.
The cost is layering errors where translucent effects overlap. Opaque and alpha-tested geometry is
unaffected.

Notes:
* Also settable per detail level in GameLOD.ini (`StaticGameLOD` blocks). Sorting is skipped when
either the GameData key or the active level says `Yes`.
* No Options menu checkbox.

## BackToFront

* `BackToFront = No` - (Default. `Yes` draws whole particle systems farthest first when
`SkipTranslucencySort = Yes`.)

Orders whole particle systems by distance, which removes most layering errors between effects.
Particles within one system, streaks, tank tracks and water are not reordered.

Notes:
* Does nothing while `SkipTranslucencySort = No`.
* `BatchParticles` batches get slightly smaller.

## ForceFireAllWeapons

* `ForceFireAllWeapons = No` - (Default. `Yes` makes an attack ground order fire every weapon that
can hit the ground, on every turret, instead of only the primary weapon.) Goes in the `AIUpdate`
block next to `TurretsLinked`.

Unlike `TurretsLinked`, this only affects attack ground and skips weapons that cannot hit ground.
Each turret aims and fires its own ground weapon when ready and in range.
The active weapon set can attack ground even when its `PRIMARY` slot is empty.

Notes:
* Attacking a unit or building still picks the single best weapon.
* Synced slots still follow their lead; a locked weapon (attack ground special powers) fires alone.
* Weapons beyond the lead skip `PreAttackDelay`, as with linked turrets.
* Slots whose `AutoChooseSources` excludes `FROM_PLAYER` are skipped for player orders.

## NoOccupantFriendlyFire

* `NoOccupantFriendlyFire = No` - (Default. `Yes` spares the container a passenger is riding in from
that passenger's own splash damage.)

Stops e.g. a Tank Hunter in a bunker knocking down its own bunker.

Notes:
* Covers the whole containment chain (infantry in a bunker on an Overlord spare both).
* `RadiusDamageAffects = SELF` weapons (suicide attacks) still destroy the container.
* A direct order to attack the container still damages it.
* Changes the simulation; replays must use the same setting.

## OccupantsGrantExperience

* `OccupantsGrantExperience = No` - (Default. `Yes` makes units that die inside a destroyed container
give experience to whoever destroyed it.)

Without it, the killer of a full transport is only rewarded for the transport.

```
GameData
  OccupantsGrantExperience = Yes
End
```

A container's own `OccupantsGrantExperience` replaces this setting, see
[OccupantsGrantExperience](contraZH-Objects-and-Modules.md#occupantsgrantexperience).

Notes:
* The killer gains each occupant's `ExperienceValue`, and its owner gains the `SkillPointValue`.
Cash bounty and the score screen's kill count do not change.
* Only occupants that die with the container count. Passengers that escape alive give nothing.
* Covers a transport inside a transport, infantry in an Overlord's bunker, the rider of a combat bike,
and passengers killed when a Battle Bus is first disabled.
* Units inside a tunnel or cave network count when its last entrance is destroyed. That entrance's
setting decides.
* Add-ons with the `PORTABLE_STRUCTURE` KindOf, such as an Overlord's Gatling Cannon, give nothing.
* Occupants killed by a neutron blast still give nothing, as with infantry it kills in the open.
* Changes the simulation; replays must use the same setting.

## Transport load slowdown

* `TransportLoadSpeedPenalty = 0%` - (Default. The fraction of its `Speed` a container loses when it
is completely full.)
* `TransportLoadTurnRatePenalty = 0%` - (Default. The same for `TurnRate`.)
* `TransportLoadAccelerationPenalty = 0%` - (Default. The same for `Acceleration`.)
* `TransportLoadLiftPenalty = 0%` - (Default. The same for `Lift`.)
* `TransportLoadPenaltyKindOf` - (Default: every kind. Only occupants with at least one of these
`KindOf` bits count toward the load.)
* `TransportLoadPenaltyForbidKindOf` - (Default: none. Occupants with any of these `KindOf` bits
never count toward the load.)

A container loses the penalty in proportion to how full it is, counted in slots, and regains it as
passengers leave.

```
GameData
  TransportLoadSpeedPenalty        = 40%
  TransportLoadAccelerationPenalty = 25%
End
```

A container's own `LoadPenaltyKindOf` and `LoadPenaltyForbidKindOf` replace the global `KindOf`
keys. Per-container overrides and opt-outs: see
[Load slowdown from occupants](contraZH-Objects-and-Modules.md#load-slowdown-from-occupants).

Notes:
* Damaged values (`SpeedDamaged`) scale by the same amount; no double penalty.
* Survives locomotor changes (`SET_NORMAL_UPGRADED`, `SET_PANIC`).
* Immobile containers (garrisoned buildings) are unaffected.
* A loaded transport slows its group like any slow unit.
* Changes the simulation; replays must use the same setting. At `0%` nothing changes.

## AdditionalCapturerSpeedBonus

* `AdditionalCapturerSpeedBonus = 0%` - (Default. Capture speed gained for each additional unit that
captures the same building.)

```
GameData
  AdditionalCapturerSpeedBonus = 50%
End
```

With `50%`, two Rangers capture at 150% speed and three at 200%. A capture that takes 20 seconds alone
takes about 13.3 seconds with two Rangers and 10 seconds with three.

Notes:
* Applies to infantry capture and Black Lotus capture. Both count toward the bonus.
* Only units of the same player count, and only while they are raising the flag or hacking. Units that
are still walking up, unpacking or disabled do not count.
* The speed changes as soon as a unit joins or stops. Each unit keeps its own progress, and
the unit with the least time left finishes the capture.
* Combines with the target's [CaptureTimePercent](contraZH-Objects-and-Modules.md#capturetimepercent).
* The flag animation follows the changed speed.
* Changes the simulation; replays must use the same setting. At `0%` nothing changes.

## IdleScanNeedsClearView

* `IdleScanNeedsClearView = No` - (Default. `Yes` makes a player's idle units and turrets skip targets
that an obstacle hides from their weapon.)

```
GameData
  IdleScanNeedsClearView = Yes
End
```

Without it, an idle unit keeps choosing an enemy in range behind a building. It cannot fire and does
not drive around the building by itself, so its turret never turns back.

Notes:
* Buildings and terrain only hide targets from units with `KindOf = ATTACK_NEEDS_LINE_OF_SIGHT`. A bridge
deck hides targets from every ground unit.
* Needs `AttackUsesLineOfSight = Yes` in `AIData.ini`.
* Attack move, direct orders and computer players are unaffected.
* Changes the simulation; replays must use the same setting.

## Distance fog

The D3D9 game can blend distant scenery into a haze tinted by the map's current sun and ambient
light. Nearby surfaces stay clear, and a smooth fade reaches full strength around the end distance.
Fog draws before colour grading and the interface. Black shroud stays black, and fog over ground out
of sight dims with it. A visible sky box takes the fog's colour as well.

The fog lies thickest at the map's usual ground height and below, and thins over hills, tall
buildings and aircraft. Slow banks and wisps drift through it, so the fade has no straight edge. It
takes on some of the sun's colour on the sun's side of the view.

WorldBuilder Qt exposes the same map settings under File > Map.ini > Water tuning > Fog, with a
live viewport preview.

Put these keys in `GameData.ini`, or override them in a `GameData` block in the map's `map.ini`.
`DistanceFog = Yes` activates the effect. It defaults to `No`. Map overrides use the normal
GameData override lifetime, so the next map returns to the mod's settings.

| Key | Default | Effect |
| --- | --- | --- |
| `DistanceFog` | `No` | Activates distance fog. |
| `DistanceFogPreset` | `Sun` | Chooses `Sun`, `Desert`, `Futuristic`, `DarkHorse`, `Apocalyptic`, or `Custom`. |
| `DistanceFogColor` | `R:166 G:184 B:191` | Sets the base colour when the preset is `Custom`. |
| `DistanceFogStart` | `500` | Starts the fade at this distance from the camera, in world units. Negative values become zero. |
| `DistanceFogEnd` | `1800` | Reaches full strength at about this distance from the camera, farther over high ground. A value at or below the start disables fog. |
| `DistanceFogStrength` | `0.65` | Sets the maximum blend, clamped from 0 to 1. |
| `DistanceFogSunInfluence` | `0.5` | Blends the preset or custom colour toward the map's current sun plus ambient light, from 0 to 1. `Sun` always takes the full light colour. It also scales the glow on the sun's side. |

`Desert` gives a sandy tan, `Futuristic` a blue-green haze, `DarkHorse` a dark blue-grey haze,
and `Apocalyptic` a dusty olive haze. Setting sun influence to zero keeps the chosen hue
fixed. The fog shows its colour at about 65 to 85% brightness, brightest toward the sun and in the
thick banks.

For example, a desert map's `map.ini` can contain

```ini
GameData
  DistanceFog = Yes
  DistanceFogPreset = Desert
  DistanceFogStart = 500
  DistanceFogEnd = 1800
  DistanceFogStrength = 0.65
  DistanceFogSunInfluence = 0.5
End
```

For a colour of your own, use `DistanceFogPreset = Custom` and, for example,
`DistanceFogColor = R:100 G:150 B:145`. A map can explicitly turn global fog off with
`DistanceFog = No`. Cheat builds also reload these keys from the mod's `GameData.ini` while running.

The pass needs pixel shader 2.a and a readable INTZ depth buffer. It is inactive with MSAA
or when readable depth is unavailable. Supersampling works. Translucent effects take the depth of
the opaque surface behind them.
Health bars, icons and captions draw over the fog.

## Map override cleanup

Maps with a `GameData` block no longer hang the game during exit or a map change. Reset removes
each override from the current list head and restores the original settings. Each override owns
its weapon bonus table, so removing an override leaves the original table intact.
