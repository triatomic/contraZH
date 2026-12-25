# Shadow mapping

Sun shadows from a shadow map replace stencil volumes on vehicles and buildings and blob decals
under infantry. Shadows match their object's shape, alpha cutouts included, fall on everything, and
have soft edges. Needs the Direct3D 9 build and a shader model 2 card.

* `ShadowMap = Yes` - (No restores stencil volumes and blob decals. Also `Shadow mapping` on the
Graphics page, applied on Accept. Needs `CheckShadowMap` in `OptionsMenu.wnd` for the menu control.)
* `ShadowMapResolution = 4096` - (The shadow map's width and height: 512, 1024, 2048 or 4096. Other
values round up to the next of these. Also `Shadows` on the Graphics page of the Options menu, applied
on Accept without a restart. Larger gives sharper edges and uses more video memory, 64 MB at 4096.
The map stretches to the shape of the ground in view, so every size spends its texels on what the
camera sees.
Needs `ButtonShaders` and `WinShaders` in `OptionsMenu.wnd`, which `build/add_shaders_wnd.py` adds;
`build/move_shader_checks_wnd.py` moves the shader checkboxes onto that page. Both are local scripts that are not in the repository.)

`3D Shadows` and `2D Shadows` still pick the casters: 3D for volume-shadow objects (vehicles,
buildings, trees), 2D for decal-shadow objects (mostly infantry). Both off means no shadows.

* `ShadowsAlwaysOn = No` - (Yes lets objects with no `Shadow` in their Draw module, such as chain
link fences, cast into the shadow map. Needs `3D Shadows`. With shadow mapping off they stay
shadowless. Set in the mod's `GameData.ini`, read at launch.)

Models that only have alpha or translucent meshes, or too many vertices for a stencil volume, now
cast into the shadow map instead of casting nothing.

Notes:
* Only decals whose texture name starts with `shadow` are replaced; other shadow-type decals keep
drawing.
* Shrouded and stealthed units cast no shadow.
* Additive and glow passes cast nothing. Opaque meshes cast solid even with an alpha channel.
* The map follows the ground in view, so detail drops when zoomed out. When the
camera tilts toward the horizon, the map keeps the ground nearest the camera and distant shadows
fade.
* The sun is kept at least `ShadowMapMinSunElevation` degrees high (default 30, set in the mod's
`GameData.ini`; 0 disables). At 30 degrees shadows reach at most about 1.7 times the caster's height.
* Terrain casts too, but only terrain loaded around the camera, and not in flat terrain mode.
* Bridges cast as well as receive, with railings and trusses cut out by their texture.
* Objects whose shadow cannot reach the screen are left out of the map.
* Units and buildings also darken under the drifting cloud shadows, like the ground beneath them.
This follows the cloud map setting and is off at night.

# Specular highlights

Vehicles, structures and bridges get a per-pixel sun highlight, following the map's sun, brighter on bright
texture areas, and hidden in shadow when shadow mapping is on. Infantry stay matte. Needs the
Direct3D 9 build and a shader model 2 card.

* `Specular = Yes` - (No turns highlights and the terrain glint off. Also `Specular highlights` on the
Graphics page, applied on Accept. Needs `CheckSpecular` in `OptionsMenu.wnd` for the menu
control.)

Tuned in the mod's `GameData.ini`:

* `UnitSpecularIntensity = 0.8500` - (How bright the highlight is. 0 turns it off.)
* `UnitSpecularPower = 24` - (How tight it is. Higher values give a smaller, sharper highlight.
Around 4 to 128 is useful; past that the highlight shrinks to nothing.)

`SpecularDebug = Yes` in `Options.ini` tints covered surfaces magenta and shows the highlight 8x
brighter. Also `Specular debug view` on the Graphics page, which needs `CheckSpecularDebug` in
`OptionsMenu.wnd`. Cheat builds only: a release build hides the checkbox and ignores the key.

# Terrain glint

The ground glints where it mirrors the sun towards the camera, so it lights up when the view faces
the sun. The glint takes the map's sun colour, so night maps glint faintly, and shadows and clouds
hide it. Roads and the third texture where three meet glint with the terrain, and terrain normal
maps break it up. Needs the Direct3D 9 build and shader model 2.0a.

* Follows `Specular` above. No turns both off.

Tuned in the mod's `GameData.ini`:

* `TerrainGlintIntensity = 0.25` - (How bright the glint is. 0 turns it off.)
* `TerrainGlintGloss = 12` - (How tight it is. Higher values give a smaller, sharper glint, and 1
spreads it over all ground facing the sun.)
* `TerrainGlintAlbedo = 0.5` - (How far the glint follows the ground's brightness. 0 glints dark and
bright ground alike, and 1 leaves dark ground almost dull.)

Each terrain texture can set its own in `Terrain.ini`, and where two textures blend, their glints
blend too:

```
Terrain SnowFlatType1
  Texture = TSSnow01a.tga
  Class = SNOW_FLAT
  GlintStrength = 2.0
  GlintGloss = 10
End
```

* `GlintStrength = 1.0` - (Multiplies `TerrainGlintIntensity` for this texture. 0 leaves it dull.)
* `GlintGloss` - (This texture's gloss. Left out, it takes `TerrainGlintGloss`.)

| Ground | GlintStrength | GlintGloss |
|---|---|---|
| Grass, field | 0.3 | 4 |
| Sand, desert | 0.8 | 6 |
| Rock | 0.6 | 10 |
| Snow | 2.0 | 10 |
| Asphalt, concrete | 1.0 | 16 |
| Metal | 3.0 | 48 |

Notes:
* Flat terrain mode and water reflections do not glint. Ground under standing water loses it below
the waterline.
* Roads glint by the `GameData.ini` keys alone.
* `Terrain.ini` changes apply when a map loads. Executables and WorldBuilders from before these keys
reject a `Terrain.ini` that has them.
* Launch with `CONTRA_TERRAINGLINT=0` to turn it off.

# Surface detail (normal mapping)

Bump detail in sunlight on vehicles, structures, bridges, terrain and roads. On units, structures
and bridges it shades both diffuse light and the specular highlight, fades in shadow, and costs no
extra draw. Infantry stay flat. Needs the Direct3D 9 build and shader model 2.0a; other cards get plain highlights and
flat terrain.

* `NormalMaps = No` - (Yes turns the detail on. Also `Surface detail` on the Graphics
page, applied on Accept. Needs `CheckNormalMaps` in `OptionsMenu.wnd` for the menu control.)

Units, structures and bridges use a normal map when one exists and otherwise derive bumps from
texture brightness (light = raised, so painted markings emboss too). A normal map sits beside its texture in
`Art\Textures` with `_nrm` added, e.g. `avtank_nrm.dds` for `avtank.tga`:

* Tangent space, in the DirectX convention (green points down the texture).
* DDS only, DXT5 or uncompressed. Other formats are not looked for.
* Laid out on the same UVs as the texture it belongs to.

Tuned in the mod's `GameData.ini`:

* `UnitBumpHeight = 0.15` - (How far, in world units, full brightness rises on unit and structure
textures without a normal map. Bridges take `RoadBumpHeight` below instead. 0 leaves them flat,
so only textures with normal maps get detail. The bumps come from a slightly blurred copy of the
texture and stay smooth up close, and sharp brightness edges such as paint lines and team colour
borders emboss only softly.)
* `UnitNormalMapStrength = 1.0` - (Scales the tilt of authored normal maps. Above 1 exaggerates
them, below 1 softens them.)

Terrain uses normal maps only, never derived bumps:

* Named after the `Terrain.ini` texture, e.g. `NTGrass1_nrm.dds` for `NTGrass1.tga`.
* In `Art\Textures`, not `Art\Terrain` beside the texture.
* At least as large as the part of the texture the game reads; simplest is the same size.
* Terrain without one stays flat.
* The third texture where three meet bumps with the rest.
* Flat regardless: flat terrain mode, water reflections.

Roads use a normal map when one exists and otherwise derive bumps from brightness, as units do:

* Named after the `TerrainRoads.ini` texture, e.g. `TRStreet_nrm.dds` for `TRStreet.tga`.
* In `Art\Textures`, laid out on the road texture's UVs, in the units' format above.
* Normal map strength follows `TerrainNormalMapStrength`, and `NormalMapDebug` shows both kinds.
* Derived bumps read the texture's green channel, which tracks brightness on grey roads.
* Flat in water reflections.

* `RoadBumpHeight = 1.1` - (How far, in world units, full brightness rises on road and bridge
textures without a normal map. 0 leaves them flat. Lane markings emboss softly, as paint does on
units.)

* `TerrainNormalMapStrength = 2.0` - (Scales the tilt of terrain normal maps. Terrain is seen
from further away than units, so it defaults stronger.)

`NormalMapDebug = Yes` in `Options.ini` paints terrain flat grey with only the bump shading, 4x
stronger. Also `Normal map debug view` on the Graphics page, which needs `CheckNormalMapDebug` in
`OptionsMenu.wnd`. Cheat builds only: a release build hides the checkbox and ignores the key.

# Glow masks

Vehicles and structures can have lit windows, lamps and exhausts that ignore sunlight, shadow and
cloud, and shine brighter at night. With bloom on, the glowing parts also bloom. Needs the Direct3D
9 build and a shader model 2 card. They draw with the specular pass, so `Specular = No` turns them off too.

A glow mask sits beside its texture in `Art\Textures` with `_emi` added, e.g. `abbarracks_emi.dds`
for `abbarracks.tga`:

* Black where nothing glows; the colour is the light added on top of the lit texture.
* DDS only, laid out on the same UVs as the texture it belongs to.
* Textures without one cost nothing.

Tuned in the mod's `GameData.ini`:

* `UnitEmissiveIntensity = 0.5` - (How bright the masks are by day. 0 turns them off by day.)
* `UnitEmissiveNightIntensity = 1.5` - (The same at night.)

Terrain textures also load `<texture>_emi.dds` from `Art\Textures`. For example,
`NTGrass1.tga` uses `Art\Textures\NTGrass1_emi.dds`. The mask must cover at least the part
of the terrain texture the game reads; using the same dimensions is simplest. Masks follow
terrain UVs, two-way and three-way blends, and stochastic texture shifts. Terrain glow needs
shader model 2.0a and ignores sunlight, shadows and clouds, as unit glow does.

Each `Terrain` entry in `Terrain.ini` can set `UnitEmissiveIntensity = 1.0`. This multiplies
GameData's day or night glow brightness for that terrain texture. Zero disables its glow;
values above one brighten it. Missing keys use 1.0. Changes apply when a map loads.

Notes:
* Terrain masks glow but do not feed bloom. Flat terrain mode and water reflections omit terrain glow.
* Terrain glow finishes before shader cleanup, so roads, shorelines and later objects draw with their own shaders.
* Skinned meshes glow but do not bloom.
* Meshes with a glow mask are not hardware instanced while bloom is on.

# Per-pixel dynamic lights

Explosion flashes, muzzle flashes, laser glow and other dynamic lights are drawn per pixel, so they
light the ground in smooth circles and follow its bumps. Each light fades out softly at its edge,
with no visible rim. Roads, bridges, vehicles, structures and infantry near them are lit the same
way. Needs the Direct3D 9 build and shader model 2.0a; other
cards keep the old lighting.

* `DynamicLights = Yes` - (No turns off every dynamic light: explosion and muzzle-flash pulses, laser
ground glow, the police car's lights and the flash of map lightning. Also `Dynamic lights` on the Graphics page.
Needs `CheckDynamicLights` in `OptionsMenu.wnd` for the menu control.)
* `PixelLights = Yes` - (No keeps dynamic lights on the old per-vertex lighting. Also `Per-pixel
lights` on the Graphics page, greyed out while dynamic lights are off. Needs
`CheckPixelLights` in `OptionsMenu.wnd` for the menu control.)

Notes:
* Every draw picks its own lights, so a busy battle can light the whole screen per pixel:
  * The terrain draws in patches of 32 by 32 cells, each taking eight lights, or two with standing water.
  * Each vehicle, structure or soldier takes the eight brightest where it stands.
  * Each bridge takes eight.
  * Roads take the eight lights nearest the middle of the view.
* The lights nearest the middle of the view go first, up to 64 at once. A light whose reach covers
the middle counts as nearest.
* A light that would overfill a terrain patch stays on the old lighting, which lights the terrain
by its corners, so large ones look blocky. Objects light those past their eight the old way too.
* Infantry and other units without a sun highlight stay matte. They take only the lights.
* Roads, bridges, the third texture where three meet, and flat terrain mode had no dynamic lighting
before, so they show none without shader model 2.0a.
* Launch with `CONTRA_PIXELLIGHTS=1` to limit per-pixel lights to the ground, or `0` to turn them off.

`DynamicLightsDebug = Yes` in `Options.ini` paints the terrain, roads, bridges and units black and
draws only the per-pixel lights on them, so each light's shape and reach shows. Also `Lights debug
view` on the Graphics page, greyed out while per-pixel lights are off. Needs `CheckDynamicLightsDebug`
in `OptionsMenu.wnd` for the menu control. Cheat builds only: a release build hides the checkbox and
ignores the key. Notes:
* Applies at once, and needs `PixelLights = Yes`.
* Lights left on the old lighting do not show.
* Water, sky, trees, particles and shroud draw as usual.

# Ambient occlusion

Creases, corners, and the ground where units and buildings stand fall into soft shade, so objects sit
on the terrain instead of floating over it. The shade is slightly warm and never takes more than about
a third of the light, and open ground keeps its full brightness at any zoom. Needs the Direct3D 9
build, shader model 2.0a and MSAA off. [SMAA](dx9-Performance.md#smaa) and supersampling work with it.

* `AmbientOcclusion = No` - (Yes turns the shade on. Also `Ambient occlusion` on the Graphics
page, greyed out while MSAA is on. Needs `CheckAmbientOcclusion` in `OptionsMenu.wnd` for
the menu control.)

Tuned in the mod's `GameData.ini`:

* `AmbientOcclusionRadius = 12` - (How far, in world units, geometry shades what is near it. Larger
values spread the shade wider and soften it.)
* `AmbientOcclusionStrength = 1.0` - (How fast the shade builds up in creases. It levels off at 35%, so
higher values widen it more than they darken it. 0 turns it off.)

`AmbientOcclusionDebug = Yes` in `Options.ini` shows the shade alone in place of the terrain, units
and buildings. Water, decals, particles and the interface still draw over it. Also `Occlusion debug
view` on the Graphics page, which needs `CheckAmbientOcclusionDebug` in `OptionsMenu.wnd`. Cheat
builds only: a release build hides the checkbox and ignores the key.

Notes:
* The shade reads the scene's depth, which a multisampled depth buffer hides, so it is off whenever
MSAA is on.
* It falls on the terrain, units, buildings and trees. Water, decals, particles and translucent models
draw over it unshaded.
* Leaves and other ragged surfaces take less of the shade.
* It darkens the whole colour, lit or not, including glow masks and highlights.
* Launch with `CONTRA_SSAO=0` to turn it off. `CONTRA_SOFTPARTICLES` other than 1 turns it off too,
since that also removes the readable scene depth.

