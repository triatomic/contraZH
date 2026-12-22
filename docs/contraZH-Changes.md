# contraZH Changes

Changes in [contraZH](https://github.com/triatomic/contraZH), a fork of GeneralsGameCode_Modding.
Everything here is additional to upstream; the rest of these docs still applies.

* Most changes are client-side and read from `Options.ini`; each setting states its default.
* [Gameplay Fixes](contraZH-Gameplay-Fixes.md) are always on and fix retail simulation bugs.
* A few simulation rules are read from the mod's `GameData.ini`; each states its default.
* The [interface style](contraZH-Options.md#display) (`InterfaceStyle`) switches between the classical, Pro bar and Contra control bars from the Options menu, also during a match, without the launcher or a restart.
* The [Day and Night](contraZH-Maps-and-Setup.md#day-and-night) lobby rule runs a map through whole days. The sun crosses the sky, a full moon lights the night, and shadows follow the light.
* NVIDIA cards now load DXT1 textures natively, as AMD and Intel cards do. This halves their memory use and makes one-bit alpha visible.
* DDS textures whose size is not a power of two, such as 510 x 510 or 600 x 600, now load every mip level correctly. Their lower mips drew as coloured block noise from a distance.
* With [Path tracing](contraZH-Options.md#path-tracing) on `Quality`, nearby copies of a building or vehicle under lamp light draw together again, each mesh piece with only the lights reaching it. Each additional light batch on a model now holds twelve lights instead of eight. A base full of lit buildings takes fewer draw calls, and the lighting is unchanged.
* The renderer no longer repeats Direct3D calls that set what is already set, most of them in lamp-lit bases with Path tracing on. See [Repeated state calls](dx9-Performance.md#repeated-state-calls).
* With Path tracing on `Quality`, the graphics card finds the lamp lights reaching each instanced model, so the CPU no longer picks lights per mesh piece and each group draws its lights in one pass. See [GPU light grid](dx9-Performance.md#gpu-light-grid).
* Model pieces that cannot show on screen are skipped before they draw: flat one-sided pieces seen from behind, and pieces just outside the view. See [Unseen model pieces](dx9-Performance.md#unseen-model-pieces).
* A W3D mesh exported without `Optimise Collision Detection` and without collision flags builds its bounding-box tree the first time the cursor, a behind-building check or a decal tests it. Hovering a high-poly model no longer tests every triangle, and the results are unchanged. Meshes of 16 polygons or fewer are still tested directly.
* The map editor has its own page, [WorldBuilder Qt](WorldBuilder-Qt.md).
* WorldBuilder and W3DView can be built as [64-bit programs](WorldBuilder-Qt.md#64-bit-build) with the CMake option `RTS_BUILD_64BIT`. The default stays 32-bit.
* [Shader water](Water.md) has a new look on shader model 3 cards. Wind waves are computed for every pixel, so the surface never repeats and changes shape as it travels. The water runs from turquoise shallows to a deep blue, caustics play on the seabed, the crests glow, and foam lines roll in to the shore. `ShaderWaterShallowColor`, `ShaderWaterCaustics`, `ShaderWaterCrestGlow`, `ShaderWaterWhitecaps` and `ShaderWaterTextureTint` are new in [Water.ini](Water-ini.md); the last tints the water by the hue of the map's water texture, and by its brightness too with `ShaderWaterTextureTintBrightness`. `ShaderWaterFullDepthColor` spreads the shallow and deep colours from the shore down to the map's deepest water. `ShaderWaterMurk` blurs the seabed and covers it in drifting silt as the water deepens, so reefs no longer show pin-sharp. The seabed, foam, ripples and water pattern sway and rise with the waves, by `ShaderWaterWaveStrength`. The mirrored scene does too, by `ShaderWaterPlanarDistortion`. The `ShaderWaterWaveStrength` default rose from 0.2 to 0.95, which also steepens the ripples of shader model 2.0a water where a `Water.ini` leaves the key out.
* Shader model 3 water keeps a map's own water colour. A strongly coloured `StandingWaterColor` or water texture in `map.ini`, such as the green of a toxic lake, now replaces the blue of the [Water.ini](Water-ini.md) colour keys and tints the reflected sky, the seabed, the caustics and the foam. A blue or teal tint leaves the sky's reflection in its own hue. `ShaderWaterShallowColor` colours the seabed and caustics too.
* Shader model 3 water reflects a blurred skybox in more even colours. Blue gaps between warm clouds no longer show as hard-edged blue and orange patches on the waves.
* Special power cursors, delivery markers and the other [radius decals](Water.md#decals-over-water) keep their own colours over water instead of taking on the water's. On Direct3D 9, so do markers an object draws through `Shadow = SHADOW_DECAL` with its own `ShadowTexture`, such as the Spy Satellite's eye. Dark ground and fog still dim those markers.
* The sun glint and sparkles on shader model 3 water fade where the ripples shrink below a pixel, so they flicker less. The sparkles are few and cover all the water in every view, at any zoom, and `ShaderWaterSparkle` now defaults to `1.0`.
* A W3D vertex material with `Specular To Diffuse` ticked now acts as a lamp. With [Path tracing](contraZH-Options.md#path-tracing) on, it lights its surroundings with its emissive colour times its texture, by the [lamp formula](contraZH-Options.md#lamp-formula). The checkbox had no effect before.
* A `W3DModelDraw` module with [TornadoShader](dx9-Effect-Shaders.md#tornado-shading) draws its model as a swaying funnel that grows and fades with the object's `TornadoUpdate`.
* A `W3DModelDraw` module can draw ball meshes as concentrated wind. [CycloneMeshes](dx9-Effect-Shaders.md#cyclone-shading) names them, and each becomes a bright ball in a tilted spiral.
* [TornadoUpdate](contraZH-Objects-and-Modules.md#tornadoupdate) dims the map's light while the tornado runs, by `MapLight` and `MapLightFadeTime`.
* The ParticleSystem key [OrbitRate](contraZH-ParticleSystems.md#orbitrate) makes particles circle their emitter, as the dust and debris around a tornado do.
* The FXList [Shockwave](dx9-Effect-Shaders.md#shockwave-fxlistini) block can ripple water. `Rings` sets how many waves ride in the ring, and `AllowedSurface = WATER` plays it only over water, on the water surface, so a tank shell that lands in a lake bends the water around it.
* `Shockwave` now supports `MinAllowedHeight` and `MaxAllowedHeight` to limit when the ring plays based on the source height.
* An FXList hit more than 2 units above water counts as a hit on land for `AllowedSurface`, in `ParticleSystem`, `Sound` and `Shockwave` blocks. Bullets that hit an aircraft over a lake or a boat on it now play the `LAND` sparks on the unit, and the `WATER` splash and ripple no longer appear on the water below. `Sound` blocks now follow `HeightAboveTerrainIncludesWater` for their height limits, as the other two do.
* W3DView carries the [W3DView+](https://github.com/triatomic/w3dviewerPlus) changes: dark mode, a Material Viewer with a Qt material panel, bone and sub-object overlays, a frame scrubber, a ground plane, MSAA and texture filter menus, folder loading and asset reload. Both viewports also have a view cube at the top right, and the `7` key shows the poly and vertex totals. The asset tree lists one node per object, with its meshes, skeleton, animations and textures inside, and a filter box on the toolbar that also searches mesh and bone names. The Material Viewer draws the light of a material with `Specular To Diffuse` ticked, and it can edit several meshes of a model at once, rename and delete meshes, and add or remove passes and texture stages. W3DView also answers a local MCP server that reads a model's meshes, counts, W3D properties, passes, vertex materials, shaders, textures and texture paths, opens a model, lists its animations and jumps to a frame, searches and hides its meshes, and screenshots it from view cube sides; see [W3DView](contraZH-W3DView.md).
* The Team list of the LAN and Generals Online lobbies has a [Random](contraZH-Maps-and-Setup.md#random-teams) entry. The match start splits the players who picked it into even teams, such as 2v2, 3v3, 4v4 or, online, 6v6.
* The Anti-aliasing option has an [SMAA](dx9-Performance.md#smaa) entry. It smooths edges after the scene is drawn, and ambient occlusion and soft particles keep working with it.
* The Options menu can be [tabbed](contraZH-Options.md#options-menu-tabs): a layout with `Tab<Name>` and `Page<Name>` windows shows one page at a time, with F-key and PageUp/PageDown switching.
* Horizontal sliders show their current value as a number above the arrow. Scroll speed, texture resolution and the skirmish game speed slider do not.
* The [idle unit tracker](contraZH-Options.md) option (`QueueBar`) shows buttons at the top right for idle infantry, vehicles, aircraft and support units, each with a count of the units idle for 2 seconds or more; clicking one selects an idle unit, and Shift + click selects all of them.
* The idle worker button on the control bar shows how many workers are idle, up to 99. The count is drawn from mapped images named `IdleWorkerCount<state><slot><digit>`, each the size of the whole button with one digit already in place. State is `E` enabled, `H` hilite or `P` pushed; slot is `S` for a lone digit, `T` for tens or `O` for ones. A control bar without these images shows no count.
* [Smart selection](contraZH-Options.md#smart-selection) shows the selection as a row of cameos above the command bar, and the [command groups](contraZH-Options.md#command-group-row) as a box of cameos at the top left of the screen.
* The [build queue bar](contraZH-Options.md#build-queue-bar) shows every queued unit and upgrade as cameos above the radar; clicking one selects its building.
* The [Side powers](contraZH-Options.md#side-powers) option shows the Powers Menu powers as buttons on the shortcut bar at the right side of the screen. Each of those powers has its own `Enum` in SpecialPower.ini, and `BehaviorEnum` now also carries the launched and ready EVA defaults, the skirmish AI exceptions and the sneak-attack placement check.
* The [health bar color](contraZH-Options.md) option (`HealthBarColor`) draws health bars in their owner's house color instead of green to red.
* The `=` key gives each of the first ten selected objects its own [command group](contraZH-Options.md#command-group-row), 1 to 9 then 0.
* Special power hotkeys: F1 to F11 fire powers 1 to 11 of the army's Powers Menu without opening it. Powers are numbered in card order. Card buttons with the same name are levels of one power, so they share one number and one key, which fires the first level that is ready. Rebind them under Options > Hotkeys, where each army's GENERAL POWERS card names the power on each key and the GENERAL list has "Special power 1" to "Special power 16". Any command that sat on a bare F1 to F11 moves to Shift + that key, so the camera bookmark jumps are now Shift + F1 to F8 and the control bar toggle is Shift + F9. Powers 12 to 16 start unbound. With the keyboard overlay on, each Powers Menu button shows its key in the corner. Ctrl, Alt and Shift show as !, # and ^ before the key.
* A network mismatch writes `MismatchInfo.txt` to the user data folder (the previous one is kept as `MismatchInfoPrev.txt`): the frame, every player's CRC, separate CRCs for objects, the partition manager, the player list and the AI, and one CRC per object. A diff of two players' files names the objects that differ.
* When more than 128 one-shot sound effects are waiting to play, the oldest are dropped down to 64. Loops, stops, pauses, music and speech are never dropped and do not count toward the limit.
* On laptops with two GPUs, the game, WorldBuilder, GUIEdit and W3DView ask the NVIDIA or AMD driver to run them on the dedicated GPU.
* Synced with TheSuperHackers/GeneralsGameCode as of December 2026 and with GeneralsGameCode_Modding
as of October 2026. The only casualty was the texture filter option, replaced by TheSuperHackers'
version - see [Rendering](contraZH-Options.md#rendering) for the renamed `AnisotropyLevel` key.
* Upstream's WorldBuilder MCP server is not included; contraZH has its own, see
[MCP Server](WorldBuilder-Qt-MCP.md).

## Pages

* [Gameplay Fixes](contraZH-Gameplay-Fixes.md) - always-on fixes for retail simulation bugs
* [Pathfinding Improvements](contraZH-Pathfinding-Improvements.md) - search limits, queue retries, shoreline clearance, group movement and bridges
* [Maps & Game Setup](contraZH-Maps-and-Setup.md) - map features, 30-player maps, CLP_AI scripts, factions, game setup and the Diplomacy, Free Radar and Reveal Map rules
* [Campaign](contraZH-Campaign.md) - the campaign screen, campaign tabs, mission unlocks, mission save names and the challenge screen
* [Options.ini](contraZH-Options.md) - every Options.ini setting: camera, display, hotkeys, selection, input, drag-to-face formations and rendering, including the Path tracing emissive lighting option, plus the Hotkeys screen, Hotkeys.ini and peer to peer voice chat
* [Commandline Options](contraZH-Commandline-Options.md) - all game launch options, arguments and build requirements
* [Objects & Modules](contraZH-Objects-and-Modules.md) - new object keys, module parameters, bone-attached weapon fire particles, behavior modules and reloading draw modules while the game runs in cheat builds
* [GameData.ini](contraZH-GameData.md) - new GameData.ini keys and simulation rules
* [SpecialPower.ini](contraZH-SpecialPowers.md) - enum behavior reference, Contra superweapon enums, INI-defined power identities, EVA events and radius cursors, plus new SpecialPower.ini keys
* [Weapon.ini](contraZH-Weapons.md) - new Weapon.ini keys
* [Locomotors](contraZH-Locomotors.md) - independent tread pods, hover thrusters and strafing, vehicle cornering roll, temporary speed boosts, terrain-following projectiles and slope collision limits
* [CommandButtons & Selection](contraZH-CommandButtons.md) - new command buttons and options, queue reorder, auto queue, structure multi-select, advanced waypoints and dozer smart cast
* [ParticleSystem.ini](contraZH-ParticleSystems.md) - new ParticleSystem.ini keys and reloading the file while the game runs in cheat builds
* [ObjectCreationList.ini](contraZH-Object-Creation-List.md) - new ObjectCreationList.ini nuggets
* [ChatCommands.ini](contraZH-ChatCommands.md) - new chat command fields: health, ownership, EMP, crew kill, player control and typed spawns
* [Extend Blocks](contraZH-Extend.md) - inheriting Armor, CommandSet, Locomotor, Weapon, Object, OCL, FXList and ParticleSystem entries
* [Animation2D.ini](contraZH-Animation2D.md) - direct textures in Animation2D.ini
* [Debug and Cheat Features](contraZH-Debug-and-Cheats.md) - debug overlays, cheat hotkeys, shader editing while the game runs and the debug panel with its Cheats tab in cheat builds
* [Generals Online (experimental)](contraZH-Generals-Online.md) - the experimental Generals Online build
* [Requirements](contraZH-Requirements.md) - the files the Generals Online build adds, and the libraries linked into its exe
