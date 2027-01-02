# Gameplay Fixes

Fixes are on by default unless an entry says otherwise. Each entry says whether
it changes the simulation (older replays no longer play back identically) or only what is drawn.

## Trains stop fighting underground

Each locomotive and wagon stops firing and becomes untargetable while it runs below the terrain
on a `Tunnel` segment. Weapon blasts above the tunnel cannot damage buried cars.
Thermite and bombs already attached to a car can still damage it underground.
Cars can fight again as they emerge. Trains on bridges can fire and be targeted normally.

## Clicks on a rebuilding GLA hole target the scaffold

While a GLA hole rebuilds its structure, an order clicked on the hole goes to the scaffold
around it. Before, the click counted as a ground click, so attack orders became move orders
and object powers such as timed charges showed the invalid cursor. Clicks on your own or an
ally's rebuilding hole still count as ground clicks. This changes how orders are issued.

## Scripted camera moves keep their length at any frame rate

Scripted camera rotate, zoom and pitch moves take as long as the map script sets when
the game draws faster than it simulates, as waypoint moves already did. Before, a two second
rotation took one second at 60 fps and half a second at 120 fps. A camera turning toward an
object also turns at the same pace at any frame rate. A LAN game no longer hangs when a player
lags during a scripted camera move. This changes what is drawn and how long scripts wait for
a camera move to finish.

They also keep pace with the game while a replay plays in fast forward. Water, trees and tints follow the
fast forward speed too.

## Scripted water rises and falls smoothly

Water that a map script raises or lowers over time glides to its new height, and boats and other
floating objects glide with it. Before, it moved in jumps of one height unit, and the game froze at
every jump while it worked out again where units can go on the whole map.

Now only the ground the water has reached or left is checked again, once a second while the water
moves and once more when it stops. Units can take up to a second to notice a shore that is still
moving.

The script action that sets a new height without a time still floods or drains the ground at once,
with a shorter pause. When it moves the water by two units or less, the surface glides to the new
height. Maps that raise their water with a chain of such steps get one steady rise, because each
glide lasts as long as the step before it took to come (one second for the first step). Larger
changes still jump. Which ground counts as flooded still follows whole height units.

Amphibious units such as the GLA BTR-50 change between their land and water models when the water
reaches or leaves them, also while they are parked. Before, a parked unit kept its land model in the
water, and one that the water had left kept its water model on land.

A GLA building that the water destroys on flooded ground no longer leaves a hole, so the GLA cannot
rebuild it under water. Map scripts no longer need to flood the ground again to clear those holes.
Ships can sail over the place where a drowned building stood within a second.

Saves made with this version do not load in older versions.

## Tank bunkers accept orders after a selected rider enters

When a selected rider enters a tank bunker, the bunker becomes the sole selection
and can receive orders immediately. This changes how new orders are issued.

## Aircraft force-fire stays on target near map edges

Aircraft aim at the selected ground point when ordered to force-fire near a map
edge or corner.

This changes the simulation and can change older replay playback.

## Queued units share linked build limits

A unit in any of a player's production queues counts toward the limit for
other units with the same `MaxSimultaneousLinkKey`. For example, with a shared
limit of one, queueing Jarmen Kell on foot blocks queueing his bike variant
until the first order is canceled or the unit dies.

This changes the simulation and can change older replay playback.

## Helicopters land for pilots

When an eligible pilot orders entry, an idle helicopter descends and waits for
the pilot. Over water or a structure, the helicopter moves up to 200 world units to the nearest
passable land with room for its full footprint that the pilot can reach. The pilot can board only if the helicopter
belongs to the same player and can gain the pilot's veterancy. The helicopter
returns to normal flight when the pilot boards or stops approaching.

This changes the simulation and can change older replay playback.

## Team scripts can issue orders after stopping a sequence

Stopping a sequence keeps the team available to later actions in the same script.
For example, an attack script can cancel an old sequence and then give that team
a new approach path. Conditions in a called subroutine also keep the calling team,
so a condition such as `<This Team>` has the same target as the resulting action.

This changes the simulation and can change older replay playback.

## Parallel AI team production

The WorldBuilder action `AI_PLAYER_SET_PARALLEL_TEAM_PRODUCTION` sets the mode for
one AI player. The default uses one factory per team work order. When enabled,
eligible idle factories can train units for the same work order at the same time.
Disabling the mode lets work already assigned to factories finish.

Campaign, challenge, and skirmish scripts can select the mode per player and
difficulty. Enabling it changes the simulation and requires matching engine
versions for multiplayer.

## Aircraft weapon upgrades can require parking

`WeaponSetUpgrade` enforces `NeedsParkedAircraft = Yes` when the player orders an upgrade
and when it completes. If the aircraft leaves its parking spot before an object upgrade
finishes, the game cancels the upgrade and refunds its cost. This changes the simulation.

Switches that use `RemovesUpgrades` now take effect on the first order in either
direction. An `OBJECT_UPGRADE` button with `CHECK_LIKE` stays pressed while the unit
owns that upgrade. Use `GrantUpgradeCreate` to grant the default choice when built.

An upgrade granted while the aircraft is not parked is owned but does not run its
`NeedsParkedAircraft` module. A new aircraft is still taxiing when `GrantUpgradeCreate` fires,
so list the alternate switch module before the default one. The alternate can then remove
the default upgrade on the first order.

## Skirmish AI skips unavailable structures

Skirmish AI checks whether an available builder can construct each candidate before it
selects a build order. A structure missing from the builders' current command sets
stays on the build list and can become eligible after an upgrade. Super Weapon General
can list both power buildings in AIData and build the one unlocked by its branch choice.

This changes the simulation.

## Script control for automatic team reinforcement

- Use **Enable or disable automatic reinforcement** under **Team > AI** to change whether an existing team can receive automatic replacements. The change applies when the AI next looks for a team to reinforce. Replacements already queued can finish.

## AI team hit and run

- Enable **Hit and run** in the WorldBuilder Team Behavior tab. Idle and attack-moving units can join a teammate's attack. The team withdraws along a shared route, and turrets can return fire at enemies in range. Ground units and mobile aircraft such as helicopters can take part. Aircraft with jet AI use their own return-to-airfield behavior.
- **Attack after** resumes the attack when the chosen percentage of attackers have fired and reloaded in the current volley (default 50%), or after a delay from the start of the retreat (default 5 seconds). If fewer units fired than the reload threshold, the team waits for all of those units to reload.
- **Retreat after** withdraws the team when the chosen percentage of attackers have fired (default 50%), or after a delay from the first shot of the current volley (default 5 seconds).
- Use **Enable or disable hit-and-run behavior** under **Team > AI** to change the setting on a team during play.

## AI construction uses legal, reachable sites

AI builders search nearby sites when a planned building overlaps an obstacle, sits on
restricted terrain, or cannot be reached. The search checks every pathfinding cell along
each ring and keeps the first valid site. If no site passes, the AI retries later.

AI dozers and workers stay at their current positions instead of teleporting to unreachable
build sites. Exact-position build orders wait until their specified site becomes legal.
These rules apply in skirmish, multiplayer, campaign and challenge missions.

`AIData.ini` accepts these settings in its `AIData` block. Omitting them uses these defaults.

```ini
AIData
  BuildingSearchDistance = 40
  SkirmishBuildingSearchDistance = 590
End
```

`BuildingSearchDistance` controls non-skirmish AI, normally campaign and challenge missions.
`SkirmishBuildingSearchDistance` controls skirmish AI, including multiplayer computer players.
Each value is the maximum displacement along either axis from the planned building position,
in world units. One WorldBuilder terrain cell spans 10 world units. The search advances in
10-unit steps, so distances round down to a multiple of 10. Zero or negative values restrict
construction to the planned position. Exact-position orders always use only that position.
Map `AIData` overrides can change the distances. Larger searches check more candidate sites.

This changes the simulation and can change older replay playback. Multiplayer clients need
matching engine versions.

## AI builds at valid team positions

The build-nearest-team script action queues construction at the team position when
that position is clear and its terrain allows the building. Otherwise the AI searches
nearby as before.

The skirmish AI's sneak attack follows the same rule. When the spot it picks is clear and
buildable, the attack goes there. Before, the AI fired a sneak attack only when that spot
was blocked and a nearby site was found, so GLA skirmish AI now uses it more often.

This changes the simulation and can change older replay playback. ([#273](https://github.com/triatomic/contraZH/issues/273))

## Black Lotus cash hacking stops when the target is destroyed

Black Lotus stops hacking when the target building is destroyed or reduced to a rebuild hole.
She plays her cash hack completion line after each successful withdrawal.

This changes the simulation and can change older replay playback. ([#252](https://github.com/triatomic/contraZH/issues/252))

## Force fire can target allied stealthed objects

Force fire can target stealthed units and buildings owned by an allied player.
The attack check now recognizes allied stealth visibility as well as ownership.

This changes the simulation and can change older replay playback. Multiplayer clients need
matching engine versions.

## Mines leave docking approach positions clear

Docking units ignore mines when choosing an approach position, matching normal pathfinding.
Adding mines to a China supply center no longer pushes its trucks toward farther docking
positions. This applies to mines owned by any player.

This changes the simulation and can change older replay playback. Multiplayer clients need
matching engine versions.

## Patriots return to normal range after assisting

Patriots and other units using `AssistedTargetingUpdate` release their temporary weapon lock
when the attack ends or a queued attack has lost its target. Destroying the target or giving
a stop command no longer leaves the extended-range assist weapon selected for later attacks.
The target of an assist request can no longer be asked to assist against itself.

This changes the simulation and can change older replay playback. Multiplayer clients need
matching engine versions.

## Disassembling parked jets skips crash effects

`JetSlowDeathBehavior` now checks `DeathTypes` before playing ground crash effects or spawning
wreckage. Air Force jets exclude `EXTRA_8`, so Disassemble skips the flames and hulk.
Ordinary combat deaths still trigger both effects.

This changes the simulation and can change older replay playback.

## Destroyed carrier aircraft fall to the ground

Dead aircraft no longer treat their carrier's deck height as a floor. Aircraft using
`HelicopterSlowDeathBehavior` can reach the ground and finish their crash sequence.
The jet model also stops using the minimum runway height after death, so it follows
the falling object instead of hovering above its particles.

This changes the simulation and can change older replay playback.

## Fast projectiles hit close targets

`DumbProjectileBehavior` projectiles whose flight takes less than one frame now move to their
target before detonating. Previously, these close shots exploded at the barrel. The fix applies
to curved and linear flight paths, including projectiles that tumble or keep a fixed orientation.

Changes the simulation and older replay playback for affected shots.

## Capture orders stop when ownership changes

Infantry and Black Lotus abandon capture orders when the building becomes theirs or an ally's,
even while they are still approaching. Units hunting with a capture ability can then look for
another target.

## AI supply centers count their collectors and queues

`ResourceGatherersEasy`, `ResourceGatherersNormal` and `ResourceGatherersHard` set the target
number of collectors per supply center. The target includes collectors that come with the center.
The AI counts active collectors and queued replacements, moves available collectors to centers
that are short, and fills remaining vacancies at those centers. Mobile supply truck crews count
toward their own workforce.

## Scripted building commands respect prerequisites

Team command-button scripts can use a building's abilities once construction finishes.
Upgrade commands check funds, required sciences and queue space. A command that fails these
checks must be issued again. Special powers still fire regardless of their timer, required
science and cost, as in retail.

## AI anti-air units keep moving between shots

AI units following attack waypoints or attack-moving keep moving past aircraft outside
weapon range. They stop to fire at aircraft in range, and can switch away from a lower
priority ground target. Saved units regain their scripted attack priorities on load.

## Tunnel evacuation requires an open endpoint

AI tunnel guards and evacuation orders use completed, registered tunnel entrances.
An unfinished entrance cannot unload units from the shared network.

## AI supply sites track their warehouse

The standard and rotated supply placement actions can rebuild after their warehouse runs
dry, so the first supply center can keep unlocking prerequisite buildings. Use **Build
near a supply source and rebuild while supplies remain** for expansion centers. Its
standard and rotated versions skip rebuilding when the selected warehouse is empty,
missing, or enemy-owned.

A planned rebuild reserves its warehouse so placement scripts look for another site.
The warehouse and rebuild rule survive save and load. Older saves without a warehouse
association use the planned center's position to check reservations.

## AI supply sources respect allied bases

AI supply construction skips sources already occupied by another player's supply center or
reserved by a scripted supply truck. It also skips sources within `SupplyCenterSafeRadius` of
allied structures, so an ally's base supplies are protected before its supply center exists.

GLA trucks using the [nearest-free-supply actions](contraZH-Maps-and-Setup.md#move-to-a-free-supply-source)
reserve separate sources while travelling and keep valid assignments after arrival.
([#220](https://github.com/triatomic/contraZH/issues/220))

## Supply center orders account for clustered piles

When the AI chooses a supply site, an existing or queued center covers the nearby piles
at that site. Separate permanent docks can each have a supply center.

## GLA supply trucks keep their sources and workers

GLA command centers generate money but do not occupy supply sites. Occupancy checks require an
actual supply-center dock module, so a nearby command center does not exclude a home supply.

GLA trucks reserve permanent docks separately while grouping nearby depleting piles into one
site. The free-source production condition uses the same rule, including after trucks park.
New assignments choose the nearest available source meeting the resource requirement.

New truck destinations exclude sources near enemy base structures. Supply centers placed by the
AI face their chosen source, including when the AI adjusts their placement to avoid obstacles.

An established truck assignment survives nearby construction and the loss of other trucks.
The truck keeps collecting until its source empties or becomes invalid. A replacement truck
claims the freed source without displacing collectors at other sources.

The [mobile supply crew action](contraZH-Maps-and-Setup.md#manage-mobile-supply-crews) trains and
replaces workers at each truck. Workers gather from that truck's source and unload at their
producer truck. Living and queued workers count toward each truck's crew limit. The migrated
GLA scripts use one repeatable truck template per faction instead of four numbered slots.

When no free idle builder is available, GLA AI can recruit a worker from a supply truck
for construction. The original truck fills the vacancy through its normal crew production.

Changes the simulation and requires the matching migrated skirmish scripts.
([#222](https://github.com/triatomic/contraZH/issues/222))

## Team health script condition

The `TEAM_HAS_HEALTHY_OBJECT_TYPE` condition checks a team for a living unit of a specified type or list at or above a minimum health percentage.

## Scripted base emergencies

`AI_PLAYER_SET_BASE_DEFENSE` sets the defended area, the distance to watch outside its edge, and a threshold for the build cost of visible enemy ground forces. The alert clears after five seconds below half the threshold.

`AI_PLAYER_SET_BASE_EVACUATION_POWER` registers a special power, danger radius, and wait for a player and area. Hostile launches that overlap the defended area scatter mobile units toward the base perimeter, outside the danger radius. The units return after the last registered strike expires.

## Scripted construction power placement

`TEAM_PLACE_CONSTRUCTION_POWER_NEAR_ENEMY` finds a legal landing position on the launcher’s side of the enemy perimeter. Placement checks run without drawing red tiles. An idle launcher can move closer when a legal target is outside its firing range.

## Scripted perimeter scouting

`AI_PLAYER_SCOUT_BASE_APPROACHES` can assign scouts to perimeter and forward supply positions. It rotates scan targets and spaces scans from multiple ready vehicles.

## Skirmish structure staffing and secure development

Scripted staffing fills owned garrisons and can replace an inert placeholder rider. AI defenses can rotate to face the enemy when the footprint fits.

Secure development tracks local safety and rechecks cash reserves before construction. Its safety timer and cooldown survive a save and load.

## Supply center footprint checks

Skirmish supply center placement checks finished centers and scaffolds owned by every player. The footprint check also runs when the builder starts construction.

## Area attacks honor nearby target priorities

Skirmish units assigned a priority set by an object-type script can switch to a higher-priority
target outside their attack area. Ordinary area attacks retain their scripted boundaries.

## Scripted supply escorts

A team can guard a moving supply truck. Supply defense orders can share a site across nearby piles and rebuild while their assigned source has supplies.

## Recycled supply centers accept automatic deliveries

Supply centers spawned already complete register as delivery targets during normal gameplay.
Workers can automatically unload at recycled GLA supply stash trucks without a manual delivery
order. Supply centers under construction still register when construction finishes.

Map initialization and saved-game loading keep their existing registration paths. No per-frame
scan is added, and the completion guard prevents duplicate registration.

This changes the simulation and can change older replay playback. Multiplayer clients need
matching engine versions.

## Garrisons stay protected when map borders change

Shrinking or expanding the active map border no longer exposes enclosed occupants to ordinary
area damage. This also covers units that entered a garrison outside the active border and units
inside nested containers, such as infantry in an Overlord bunker.

Enclosed occupants stay out of the spatial partition and the pathfinding map during the border
rebuild. They stay on the radar list, so they show on the minimap again once they leave. Weapons
designed to clear garrisons keep their normal behavior.

This changes the simulation and can change older replay playback after a map border change.

## Healed infantry follow the barracks rally point

Infantry leaving a barracks after healing now follow its rally point. The healing container
reads the rally point from the building's production module when it has no rally point of its own.

Changes the simulation and can change older replay playback.

## Failed saves clean up safely

A save that fails to load can leave update modules with unfinished queue indices. Cleanup now
restores those indices before removing objects, so a rejected save no longer crashes the game
while clearing the partially loaded match.

This only changes cleanup; simulation and replay playback are unaffected.

## Saving keeps the old save until the new one is complete

A save is written to a `.tmp` file in the `Save` folder and replaces the old save once it is
complete. Previously, the old save was emptied first, so a full disk or a crash while saving lost
both. The game also reports an error now when the end of a save does not reach the disk.

Loading a save unpacks its map only to a `.map` file, so it can no longer overwrite another save.

The offline build keeps the income per minute figure after a save. Previously, it dropped to zero.

The save format, the simulation and replay playback are unaffected.

## Damaged replays no longer crash the game

Very long text in a replay header no longer crashes the replay menu. A checksum interval of zero
from a replay, a saved skirmish or a LAN host falls back to the default. Previously, the offline build
crashed when such a match started.

Valid replays play back as before.

## Skirmish menu handles every map path

The skirmish menu remembers the last map when its path contains an underscore. Previously, it
went back to the default map.

Pressing Start with a map that is no longer in the map list shows the error and stays in the menu.
Previously, the game could crash after the message.

## Guard mode holds its ground

* A guarding unit that gets hit finishes its return or its current attack instead of chasing the
attacker and stuttering. It picks up the attacker through its normal enemy scan.
* Deploy-to-fire units (Nuke Cannon) stay deployed when:
  * their target dies and another enemy is inside the guard circle
  * they are ordered to guard the spot they already stand on
  * a target leaves range while they are still unpacking (the unpack reverses)
* Manually deployed units keep their stance.

Changes the simulation. Ported from CookieLandProjects/CLP_AI.

## Weapon bonus no longer restarts the reload

A bonus changing mid-reload (Propaganda, horde, continuous fire, promotion) used to reset the reload
to zero, which could stall a unit or let it skip the reload (Nuke Cannon plus Propaganda toggling).
The reload now keeps the fraction already served; only the remaining time scales.

## Snipe survives a weapon set change

Jarmen Kell's snipe wind-up was lost when his weapon set changed (salvage, promotion, bike). The
charge now carries over and finishes on schedule.

Note: dropping out of snipe mode entirely is data - a set change drops the weapon lock unless the
set is marked `WeaponLockSharedAcrossSets`.

## Upgraded angry mobs animate their primary weapon

Mob members in their `PLAYER_UPGRADE` weapon set used to stay in the idle pose, with idle weapon
bones, while firing a primary weapon. Mods had to leave the primary slot empty, which stopped the
mob from force firing at the ground. The primary slot now animates like the other slots.

## Stealth kills no longer reveal the killer

The floating bounty text is shown only to players who can see the killer: its owner, allies, and
replay observers. Stealthed snipers and stealthed transports no longer give themselves away. A
detected stealth unit still shows it.

Presentation only; replays unaffected.

## Solo LAN games respond instantly

A LAN game hosted with no other human player had a noticeable lag between a click and the unit
obeying: a full second at the start, then about a quarter of a second for the rest of the match. The
engine schedules every command a number of frames ahead to cover the network round trip, and it
seeds that round trip with a 200 ms placeholder until real measurements arrive. A solo host has
nobody to measure against, so the placeholder stood for the whole game.

A host who is alone now counts as having zero latency, and starts the match at the minimum run
ahead instead of the one second start-up value. The Generals Online build also now uses the same
latency formula for LAN as the plain build, so both executables give a LAN game the same delay.

This only changes how far ahead commands are scheduled, which the replay records as it happened,
so older replays still play back identically.

## LAN over a VPN stalls less

Players who meet over Radmin or a similar VPN play a "LAN" game at 100 to 500 ms ping with jitter
and the odd lost packet. The engine sizes its command delay (the run ahead) from the measured ping,
but it did so in ways tuned for a real LAN: the first estimate came from a fixed 200 ms placeholder
mixed into the history, the estimate was refreshed only every five seconds, one very slow player was
averaged against the next slowest and so under-provisioned, the delay was lowered as eagerly as it
was raised, and a lost packet was resent only after a fixed two seconds, freezing everyone for that
long.

Now the history holds measured round trips only and the first run ahead waits for one, the mod's
`GameData.ini` refreshes the estimate every half second (`NetworkRunAheadMetricsTime = 500`), the
slowest player alone sets the budget when they are clearly behind the rest, the run ahead rises at
once but drops only after three consecutive lower readings, and a lost packet is resent after one and
a half round trips (50 ms to 2 s). A real LAN keeps its minimum delay; the changes only matter once
pings are long or uneven.

Two modem-era habits are gone as well. Each player used to hold outgoing packets back for half the
command delay to save bandwidth, which spent half the delay budget on waiting; packets now go out at
once. And each player now reports its average ping plus twice its jitter (the standard deviation of
its round trips), so the delay covers the swings of an uneven link instead of only its average. A
steady LAN adds only a few milliseconds. Online Generals Online games keep the official behaviour.

This changes when commands execute, which the replay records, so older replays still play back
identically.

## Larger game packets

Network game packets now carry up to about 1100 bytes instead of the 476 bytes sized for a 512-byte
modem packet, so a burst of orders goes out in one packet instead of several. This applies to every
multiplayer game. An older build cannot share a game with this one. A GameSpy lobby refuses a
player whose executable differs, and a LAN lobby refuses one on another network version.

## LAN games need the same network version

Each build carries a network version, which changes when the packet size or the map file format
changes. A LAN host refuses a joiner on another version, and a joiner leaves a host on another
version. Both see the CRC mismatch message. Previously, Zero Hour let any build join a LAN game,
and the two sides then could not understand each other.

Builds of the same code share a version, so a cheats build can join a normal build.
A Generals Online build has its own version, because its packet size differs.

## Map transfer

Players accept map files only from the host. When a received file differs from the one a player has,
the game first copies the player's file in the same folder to a name such as
`map.ini.1A2B3C4D.bak`. Renaming that copy to `map.ini` brings the old version back. Each version is
kept once. Previously, the transfer overwrote the player's file.

A host whose map cannot be transferred is told when pressing Start, before anyone enters the
transfer screen. The lobby chat names the file and the cause, such as a `.map` over 5 MB. Previously
the whole map was sent, every receiver rejected it silently and all players waited two minutes.

A side file that cannot be sent is left out and the map transfers without it. This applies to the
preview, `map.str`, `assetusage.txt` and `readme.txt`. One is left out when it is empty, over its size
limit or not a valid file of its type, such as a preview without a TGA 2.0 footer. Previously, one
such file failed the whole transfer.

`map.ini` and `solo.ini` change the game data, so a player without them would go out of sync. A map
whose `map.ini` or `solo.ini` cannot be sent (empty, over 2 MB, or containing a zero byte) still
blocks Start.

The cause lines use the labels `GUI:MapTransferFileMissing`, `Empty`, `Unreadable`, `WrongType`,
`TooLarge` and `Invalid`. A translation can supply them, and the game falls back to English text.

The transfer now ends after 60 seconds without progress from any player. Previously, it ended two
minutes after it began, even while a slow link was still delivering.

The host sends only as many pieces at once as the receiver has acknowledged room for. The amount
grows while pieces arrive and halves when one has to be sent again. Previously, the host sent up to
256 packets every frame, most were dropped at the receiver and sent again.

In LAN and GameSpy games every file is compressed for the transfer. Generals Online games send
the files as they are, because other clients there do not expect compressed data.

## Drones stay on their leash

The leash is twice the guard range from the parent. The drone now checks that distance before
attack and scout orders, even when the parent has no target. A drone past the leash clears its
attack state and moves back toward its parent. Previously, the return order could leave the
drone's attack active after the parent lost its target.

Drones without a guard range and Stinger Site stingers keep their existing behavior.

Changes the simulation.

Note: a drone that auto-acquires targets can still start fights after returning; that is data.

## USE_OWNER_OBJECT fires from the owner

`OCLSpecialPower` with `CreateLocation = USE_OWNER_OBJECT` now has the owner carry out the delivery,
as in Generals, instead of spawning a new transport. Only powers using that value are affected.

Changes the simulation for those powers.

## More Generals Challenge personas

* The persona limit is now 24 (`GeneralPersona0` to `GeneralPersona23`). A 13th used to be dropped
along with everything after it.
* Each persona needs a `GeneralPosition<N>` button in ChallengeMenu.wnd to show. Slots without a
button are skipped instead of crashing.
* The retail twelve are untouched.

## Dying infantry do not block or catch clicks

* A dying soldier leaves the pathfind grid immediately instead of blocking non-crushing vehicles
until it sinks. Dying vehicles still block until they become hulks.
* Dead objects no longer catch mouse clicks, unless `ALWAYS_SELECTABLE`.

## Jammed units deselect properly

* Jamming deselects the unit, so the control bar no longer appears stuck.
* Jammed objects reject selection through clicks, hotkeys, idle-worker cycling and command buttons
until the jam ends, including `ALWAYS_SELECTABLE` objects.
* Jamming clears both the UI and simulation selections and hides the object's command buttons.
* `UNSELECTABLE` alone blocks new selection clicks but no longer empties the current selection.
* Deselecting another object preserves temporarily `UNSELECTABLE` selection members, so control
returns when their status clears.
* The jam state is tracked directly, so a promotion or health upgrade can no longer leave a unit
jammed forever.

Changes selection state; affects replays.

## Portable addons no longer block building

Placing a building over your own `PORTABLE_STRUCTURE` carrier (Overlord with Gattling Cannon, etc.)
now shoves it aside like any unit instead of refusing placement. Stuck or enemy carriers still
block.

Changes build legality; affects replays.

## Buildings can be placed on rubble

A building centred on the rubble of a destroyed structure was refused as unreachable, yet the same
building shifted so its centre missed the rubble was allowed and cleared it. Placement on rubble is
now allowed wherever the builder can reach the rubble, and construction clears it.

The pathfinder never linked rubble to the ground around it, so infantry and other units that can
cross rubble were judged unable to reach it. They now path into rubble normally. Amphibious units
no longer treat rubble and broken bridge pieces as reachable.

Changes build legality and pathfinding; affects replays.

## AI construction waits for replacement builders

Campaign and skirmish AI check builder availability once per construction pass. When
no builder remains, the AI can request a replacement without searching for one again
at each abandoned scaffold. Construction resumes when a replacement becomes available.

## AI buildings keep damage taken during construction

Finishing an AI scaffold preserves its current health. Damage taken while the building
is under construction carries over to the completed structure.

## AI construction checks its own scaffold footprints

AI placement checks unfinished buildings owned by the same player, including scaffolds
created earlier in the same frame. The engine checks again before a dozer starts construction.

## Nearest-object movement waits for a target

The unit and team nearest-object actions leave the current orders in place when no object
matches the requested type or list. An empty search no longer sends the units to the map origin.

## Allied scaffolds no longer lure your builders

An ally's unfinished building showed the resume-construction cursor, and a dozer or worker sent
there drove up and stood idle because only the owner can build. Only the owner's builders are
offered it now.

The host can tick **Coop Buildings** in the Skirmish, LAN or Generals Online lobby to let allies
finish each other's buildings. The building stays the owner's. The option is off by default and is
not kept in save games. On Generals Online the host's game turns it on in the first frames of the
match, as with the other Rules tab rules.

Changes the simulation; affects replays.

## Units chasing a moving target now shoot it

* Fast units ordered onto slow moving targets used to twitch forever without firing.
* The approach point and weapon range now measure edge to edge the same way.
* An engaged unit tolerates about one pathfinding cell of drift before chasing again. Starting an
attack still uses exact range, so nothing gains reach.
* A unit that falls behind stops as soon as a shot opens up.
* Turretless units benefit most.

Changes when units fire; affects replays.

## Missiles whose target dies still explode

A guided missile whose target died in flight used to vanish mid-air with no explosion or damage.
Nuke Tank Hunter and Nuke Overlord anti-tank missiles lost the most. The missile now flies straight
to where the target was last seen and detonates there. A missile already out of fuel detonates
where it is. Torpedoes already detonated at the target's last position and are unchanged.

Missiles that retarget when their target dies, like the frog missiles, opt out with
[DetonateOnTargetLost](contraZH-Objects-and-Modules.md#detonateontargetlost) `= No`.

Changes the simulation. Contributed by MayeAmiya.

## Force fire respects line of sight

* A turreted unit with `ATTACK_NEEDS_LINE_OF_SIGHT` used to force fire at the ground through
buildings while its hull drove around them.
* The turret now holds fire until the shot is clear, as it already did for object targets.

Changes when units fire; affects replays.

## Thrown units stand upright again

Units thrown by a weapon shockwave, a tornado or a rift could come to rest tilted and stay that
way until they moved. They now turn upright after settling and slow down as they reach level,
including idle and disabled units, hover units and ships. Aircraft level out smoothly while they
climb and turn back into place. Wrecks keep the angle they land at.

Changes the simulation and affects replays.

## Wheeled units over water draw level

Wheeled amphibious units (Centurion) stayed frozen at the shore slope's tilt while floating on deep
water. They draw level again, as in retail. This one is an upstream regression from TheSuperHackers'
render decoupling, not a retail bug
([TheSuperHackers#3395](https://github.com/TheSuperHackers/GeneralsGameCode/issues/3395)).

Only changes what is drawn.

## Slow aircraft no longer jitter over slopes

Aircraft with `PitchInDirectionOfZVelFactor` (A-10 and other slow jets) shook in straight flight
over sloped ground. Their height control switches lift fully on and off on alternate frames, and the
nose pitch followed every switch; the slower the plane, the bigger the swing. The nose now follows
the averaged climb rate.

Only changes what is drawn.

## Hover units stop at the units they touch

* `HOVER` and `SHIP` locomotors brake slowly, so a unit kept sliding for about two cells after its
move ended. The AI counts it as idle by then and does no blocking, so it slid into nearby units and
stayed inside them.
* An idle hover or ship unit that is still sliding toward a unit it touches now stops there.
* Water units can use `Appearance = HOVER` again instead of `FOUR_WHEELS`
([#125](https://github.com/triatomic/contraZH/issues/125)).

Changes the simulation; affects replays.

## Slow units leave tunnels and transports cleanly

* A tunnel releases everyone at once on one exit point. A transport does too, unless it has several
exit paths or an `ExitDelay`. Each unit ignores collisions for one second while they spread out.
* A unit with low acceleration had barely moved by then, so the stacked units blocked each other
and crawled or stuck at the exit.
* The window now also covers the time the unit's locomotor needs to reach its exit spot, up to five
seconds. Fast units keep about one second
([#96](https://github.com/triatomic/contraZH/issues/96)).

Changes the simulation; affects replays.

## Alt-tab no longer leaves waypoint mode on

Alt-tabbing out hides the alt release from the game, so you came back in waypoint mode and every
click queued another point. Losing or regaining focus now clears every held-key mode (waypoint,
force attack, prefer selection, keypad camera).

Keys pressed in the last frame before the switch also waited in the DirectInput buffer and replayed
when you clicked back in, so a quick alt-tab at low fps still came back with alt held. The game now
drops that buffer when it gets the keyboard back.

Only changes input.

## Rubble and cliff surfaces are honoured

* The coarse route planner only ever looked at ground cells, so units with `RUBBLE` or `CLIFF`
locomotor surfaces were steered around rubble and cliffs whenever a ground detour existed.
* Locomotor sets mixing `RUBBLE` with `CLIFF` or `WATER` could not take a destination on rubble at
all; both combinations now count rubble as connected terrain.
* Climbers paid a heavy toll on nearly every cliff cell. Only cliff cells that are flat (painted
impassable in the map editor) still carry it.

Changes the simulation; affects replays.
([#120](https://github.com/triatomic/contraZH/issues/120))

## Bridges block fire from both sides

Units under a bridge could shoot units on the deck while the deck stopped fire the other way. A
sight line that crosses a bridge deck is now blocked in both directions, for every unit.

Changes when units fire; affects replays.
([#120](https://github.com/triatomic/contraZH/issues/120))

## Scaled objects keep their size under fog

A scaled object that sat in the fog before it was ever on screen was remembered at its unscaled
size, so its fogged ghost looked smaller than the real thing. The ghost now matches the object.

Presentation only; replays unaffected.
([#121](https://github.com/triatomic/contraZH/issues/121))

## AI special powers no longer see through fog

Skirmish and multiplayer AI picks special-power targets that a human in the AI's seat could
pick. Campaign, challenge and other single-player missions use the original targeting behavior
by default. This covers the following script actions.

* `SKIRMISH_FIRE_SPECIAL_POWER_AT_MOST_COST` and its CLP `..._TYPE` variant
* `SKIRMISH_PERFORM_COMMANDBUTTON_ON_MOST_VALUABLE_OBJECT`
* `TEAM_ALL_USE_COMMANDBUTTON_ON_NEAREST_*`

With the restrictions enabled, a valid target is in view or a structure the AI has scouted
(its fogged ghost). Undetected enemy stealth units and buildings are excluded. With nothing
valid, the superweapon holds its fire.

A map's `map.ini` can override either restriction separately in a `MapData` block.

```ini
MapData
  AISpecialPowersRespectFog = No
  AISpecialPowersRespectStealth = No
End
```

* `AISpecialPowersRespectFog = Yes` excludes shrouded targets and fogged mobile units.
* `AISpecialPowersRespectStealth = Yes` excludes undetected stealth targets belonging to
non-allied players.
* Both default to `No` for missions and `Yes` for skirmish and multiplayer. `No` disables
the corresponding restriction. Each setting applies to special powers, superweapons and
the targeted team command-button actions listed above.
* Map loading resets both settings, including saved missions and mission replays.
* Jamming and Hijacker restrictions apply in every mode independently of these settings.

Changes the simulation.
([#115](https://github.com/triatomic/contraZH/issues/115))

## Hijackers cannot take stealthed vehicles

A Hijacker no longer picks or seizes a stealthed vehicle that has not been detected, like capture
and hacking already worked. A disguised vehicle can still be hijacked. This covers hijack-guard,
hunt, scripts and an order given before the target went stealth.

Changes the simulation.
([#115](https://github.com/triatomic/contraZH/issues/115))

## Flying Hijackers skip vehicles they cannot take

A flying Hijacker aims with a `KILL_PILOT` weapon and takes the vehicle when it lands on it. The
weapon ignored the hijack rules, so the Hijacker dived at transports with passengers and failed.
A `KILL_PILOT` weapon on a unit with `ConvertToHijackedVehicleCrateCollide` now only targets
vehicles that the unit can hijack.

* Occupied transports and vehicles with `IMMUNE_TO_CAPTURE` are skipped. Empty transports stay valid.
* The attack stops if passengers board the transport before the Hijacker reaches it.
* This covers automatic targeting and player orders. Other `KILL_PILOT` units such as Jarmen Kell are unaffected.

Changes the simulation.
([#521](https://github.com/triatomic/contraZH/issues/521))

## Hijackers do not pick the same vehicle

A Hijacker that picks its own target skips a vehicle that another Hijacker of the same player or an
ally is already going for. This covers foot and flying Hijackers when they guard, idle or hunt.
Direct orders ignore it, so several Hijackers can still be sent at one vehicle. The vehicle is free
again as soon as the other Hijacker dies or gives up.

Changes the simulation.
([#521](https://github.com/triatomic/contraZH/issues/521))

## Flying Hijackers can guard

A flying Hijacker on a normal guard order dived at a vehicle but did not take it. It now takes the
vehicle, and returns to its guard position if the attack is called off.

* Give the unit a guard button such as `Command_Guard`.
* Leave out `EnterGuard` and `HijackGuard`. They make the unit walk into the vehicle, which only works on the ground.

Changes the simulation.
([#521](https://github.com/triatomic/contraZH/issues/521))

## Jammed AI units wait out the jam

A human cannot order a jammed unit, because jamming makes it unselectable. AI in every mode,
including campaign and challenge missions, now follows the same rule. A jammed unit ignores
script orders, command-button abilities included, and keeps doing what it was doing. The newest order it missed runs when the
jam ends.

Changes the simulation.
([#115](https://github.com/triatomic/contraZH/issues/115))

## Wandering units wander in every direction

Objects with `WanderAIUpdate` picked each new spot to the north east of where they stood, so they
drifted across the map in one direction. Each new spot is now random around the current position
([TheSuperHackers#3544](https://github.com/TheSuperHackers/GeneralsGameCode/pull/3544)).

Changes the simulation; affects replays.

## Longer weapons no longer wait for the shorter one

A unit that cannot move to its target (base defences, Stinger Sites, garrisoned infantry) only
checked the range of the weapon it fired last. A Gatling Cannon that had just shot infantry would
ignore an aircraft inside its anti-air range until the aircraft came within its shorter ground
range, and ordering it onto the aircraft was refused. Every weapon that can hit the target now
counts for range, and the attack cursor agrees.

Changes the simulation; affects replays.
([#66](https://github.com/triatomic/contraZH/issues/66))

## Parked aircraft and nearby units

Jets that are parked, taking off, or landing reject pathfinding requests to make room for nearby
units before those requests can enter the takeoff queue. Boarding and unloading passengers can
move around a parked aircraft without triggering a takeoff.

This changes the simulation. Multiplayer clients need matching engine versions.

## Empty jets fly their move orders

A parked jet with no ammo that was told to move, or to land at another airfield, took off, turned
round and landed again to reload, and the order was lost. Orders that need no ammo are now flown
first; the jet returns to reload once it is idle again. An empty jet flies with its return-for-ammo
locomotor, so an Aurora stays sluggish until it has reloaded.

Orders that fire or guard still need the reload first. A parked empty jet now stays parked until it
has reloaded and then takes off for the order
([TheSuperHackers#2174](https://github.com/TheSuperHackers/GeneralsGameCode/pull/2174), always on
here). An airborne empty jet lands, reloads and takes off for the order instead of flying there
with nothing to fire.

Changes the simulation; affects replays.
([#80](https://github.com/triatomic/contraZH/issues/80))

## Tunnel guards no longer crash the game

A unit guarding a tunnel network could crash the game when its target was gone before the attack
started. It now ends that attack and goes on guarding
([TheSuperHackers#3806](https://github.com/TheSuperHackers/GeneralsGameCode/pull/3806)).

## Restarted matches record the right replay

Restarting a skirmish or challenge match wrote the factions, colors and positions drawn for the first
match into the new replay in place of the random choices. The replay header now has the original choices
([TheSuperHackers#3812](https://github.com/TheSuperHackers/GeneralsGameCode/pull/3812)).

## Script flashes keep the unit's tint

A unit that a map script made flash lost the tint it had before, such as the dark tint of a disabled
vehicle. The tint now comes back after the flash. The flash also lasts the same time at any frame rate,
and tints fade out evenly instead of ending on a wrong color
([TheSuperHackers#3785](https://github.com/TheSuperHackers/GeneralsGameCode/pull/3785)).

## Point defense lasers skip dead targets

Point defense lasers no longer aim at targets that are already dead. Transports filled by a map script
always load units of equal size in the same order
([TheSuperHackers#3820](https://github.com/TheSuperHackers/GeneralsGameCode/pull/3820),
[TheSuperHackers#3825](https://github.com/TheSuperHackers/GeneralsGameCode/pull/3825)).

Changes the simulation; affects replays. Multiplayer clients need matching engine versions.

## Scatter shots pick targets and credit kills correctly

These fixes apply to projectiles with `ScatterShotUpdate`.

* Saving the game while a projectile aimed at the ground was in the air crashed.
* A projectile whose target was destroyed in flight could crash the game or burst in the wrong place.
It now bursts at the target's last position.
* Each search for targets leaked memory.
* `PreferSimilarTargets` could crash or pick the wrong targets.
* `TriggerDistancePercent` triggers when that share of the flight is left, instead of right after launch.
* `AttackGroundWhenNoTargets = No` no longer fires the leftover shots at the ground.
* `AvoidOriginalTargetObject` also holds when `MaxShotsPerTarget` is above 1.
* `TargetMinRadius` is measured from the original target instead of from the projectile.
* `TriggerOnImpact` no longer bursts a projectile that has already burst.

Damage by any projectile launched from another projectile now counts for the unit that fired the first
one, also after the first projectile is gone. That unit gets the kill, experience and bounty, and units
under fire strike back at it.

Changes the simulation; affects replays. Multiplayer clients need matching engine versions.

## Units are safe from their own cluster and EMP missiles

A unit no longer takes splash damage from projectiles that its own projectile launched, directly or through
an object created by an `ObjectCreationList`. EMP bursts (`EMPUpdate`) from its projectiles skip it too.
Before, only the projectile that the unit fired itself was harmless to it, so a cluster weapon fired at a
close target hurt its launcher, and a jet could be killed by its own EMP missile.

Other friendly units are still hit. `SELF` in `RadiusDamageAffects` still lets splash damage hurt the
shooter. Fire, poison and radiation left on the ground also still hurt it.

Changes the simulation; affects replays. Multiplayer clients need matching engine versions.

## Very short sounds end cleanly

A very short sound could finish before the game had listed it as playing, so its end was missed. Sounds
are now listed before they start. This applies to builds with Miles audio.

## Disabled units in the path

Ground units route around vehicles that cannot yield because they are disabled or have lost their pilot.

## Pathfinding

See [Pathfinding Improvements](contraZH-Pathfinding-Improvements.md) for search limits, queue retries,
shoreline clearance, group movement and bridge handling.

## Idle turret scans reach their chosen angles

GO 60 Hz builds no longer end idle scans up to 29 degrees short. Leonidas now turns through
its chosen scan angle, and the Technical gunner stops its turning animation when the turn ends.
The turning animation also stops when a turret holds or goes idle, so a gunner no longer loops
it after losing a target mid-turn.

Changes the simulation in GO 60 Hz builds; affects replays.
([#153](https://github.com/triatomic/contraZH/issues/153))

## Turrets recenter with enemies out of reach

A player's idle unit looked for targets within range of any of its weapons, even one it may not
choose by itself or one that cannot hit the target. It then kept starting attacks it could not make,
and its turret never turned back. MARP did this because of its Tomahawk, and Quad Cannons because
their anti-air guns reach further than their ground guns.

* Only weapons that `AutoChooseSources` allows `FROM_AI` and that can hit the target count now.
* While a weapon is locked, such as one chosen with a weapon switch button, only that weapon counts.
* Enemies in range but behind an obstacle still count, unless
[IdleScanNeedsClearView](contraZH-GameData.md#idlescanneedsclearview) is on.

Changes the simulation and affects replays.

## Skirmish combat orders

Dedicated interceptors can stay on the airfield until a visible enemy aircraft is airborne.
Skirmish hero ability hunts can resume after a blocked approach or a target owner's defeat.

Changes the simulation and affects replays.

## Skirmish construction and hero orders

Unused AIData entries no longer block secure development from placing an extra superweapon, and the script's limit sets how many it places. Hero ability hunts wait for the unit to leave its production building before choosing a target.

## Skirmish factory production and command buttons

Players with parallel team production enabled can use all eligible owned factories, including
those outside their AI build lists. World Builder has separate actions for ready special powers,
proximity weapon toggles, and approach-path traps. A script can also run a subroutine on each
owned object of a type and test named special-power readiness or completed player upgrades.

Factory completions go to the right team when a script turns off parallel production while units
are still in the queue. With parallel production enabled, teams with unlimited build time skip
optional units when they cannot recruit them and have no eligible factory to build them.

## Supply recovery, special abilities and late-game checks

When skirmish AI has lost every working supply center of a type, it can rebuild at the nearest
eligible stocked source even if the source is below the usual expansion threshold. It only
queues a supply-site structure after finding a legal position.
Parallel factory searches use the player's own objects, and the base planner skips safety checks
for buildings it cannot start. Superweapon limits count structures under construction.
The weapon cooldown module keeps the first shot when a rider switch activates a weapon.

### Resolve queued mobile abilities after reaching a point in fog

Shift-clicking ground with an object-targeted mobile ability queues a visible-target search at that point. Shift plus the capture hotkey uses the same path. A hidden area is approached with an ordinary cancellable waypoint. At execution the unit rechecks its configured power, target relationship, detection, shroud, science and normal action rules. An empty area is skipped. Single-point ground powers can also be queued into fog. The saved queue stores the destination without a hidden target ID.
