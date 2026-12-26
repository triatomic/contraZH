# Water.ini

The water colour and texture still come from `StandingWaterColor`, `StandingWaterTexture` and the
time of day `DiffuseColor`. On shader model 3 cards `ShaderWaterShallowColor` and
`ShaderWaterDeepColor` give the water's colour, and the texture adds only its pattern. A strongly coloured tint, such as a
map's green `StandingWaterColor` or a lava texture under `ShaderWaterTextureTint`, replaces the hue of
those two colours and of the reflected sky, so the map's water keeps its own colour. A blue or teal tint replaces
only the two colours, and the sky reflects in its own hue. The seabed, its caustics and the foam take the
tint's colour as well. Tuned in the `WaterTransparency` block of `Water.ini`, and
per map in `map.ini`. WorldBuilder Qt edits a map's keys live under File > Map.ini > Water tuning.

Cheat builds reload `Data\INI\Water.ini` about half a second after it is saved, so the water can be
tuned with a map running. A key the map's `map.ini` sets keeps the map's value, and every other key
takes the saved one.
A deleted key keeps its value until a restart, skybox textures need a restart, and a file with an
error is skipped until the next save.

## Main keys

These set the look of most maps. The rest are under [Advanced keys](Water-Key-Reference.md#advanced-keys).

* `ShaderWaterOpacity = 0.95` - (Opacity of deep water. 1 hides the seabed.)
* `ShaderWaterClarity = 0.7` - (How deep the seabed shows. Higher sees deeper.)
* `ShaderWaterMurk = 0.05` - (How much silt hangs in the water. It blurs the seabed, so a reef softens
into shapes, and covers it in patches that drift slowly. Both grow with the length of the view
through the water, so the shallows stay clear and a low camera sees less. They follow
`TransparentWaterDepth` and `ShaderWaterClarity`, so clearer water needs more murk for the same look.
1 hides the detail of a reef, 0 leaves the seabed sharp. Rivers get the patches without the blur.
Shader model 3 only.)
* `ShaderWaterDeepColor` - (Colour of deep water, as `R:0-255 G:0-255 B:0-255`. Unset is a deep
blue, `R:7 G:62 B:107`. The map's light and `DiffuseColor` still tint it. Shader model 3 only.)
* `ShaderWaterShallowColor` - (Colour of shallow water, which fades into the deep colour with
depth, and of the glow in the crests. The seabed and its caustics show through the water in this hue.
Unset is a turquoise, `R:30 G:199 B:192`. Shader model 3 only.)
* `ShaderWaterFullDepthColor = Yes` - (Yes runs the shallow colour into the deep colour evenly from
the waterline down to the depth of the map's deepest flat water, so deep channels and shelves show
in the water's colour on every map. A shallower lake on the same map stays lighter, and rivers take
the same depth. No reaches the deep colour by about 25 units of depth, and so does a map with
rivers only. Shader model 3 only.)
* `ShaderWaterCaustics = 0.8` - (Brightness of the light patterns on the seabed in the shallows. 0
turns them off. They fade out by about 30 units of depth and in shadow. Shader model 3 only.)
* `ShaderWaterWaveScale = 450` - (Sets the size of the waves. On shader model 3 cards the longest
wind wave is 0.56 times this, 252 world units by default, and the fine ripples repeat over it.
Larger waves roll slower. The wind waves grow taller with their length, so their steepness stays
with `ShaderWaterWaveStrength`.)
* `ShaderWaterWaveStrength = 0.95` - (Steepness of the waves. Drives glint, reflection and
bending. On shader model 3 cards the wind waves stand this steep at any `ShaderWaterWaveScale`, and
the seabed's image, the mirrored scene, the open-water foam, the fine ripples and the water pattern
sway with them.
Lower values sway less, and 0 holds them still.)
* `ShaderWaterSpecular = 1.0` - (Brightness of the broad sun glint. 0 turns it off.)
* `ShaderWaterSparkle = 1.0` - (Brightness of the small sun specks, times the map's light, sun and
ambient together. 0 turns them off. They light the steep ripples that lean away from the camera, so
they cover all the water in every view, and about the same number show at any
`ShaderWaterWaveStrength`. Shader model 3 only.)
* `ShaderWaterReflection = 1.0` - (Scales the sky reflection. 0 turns it off.)
* `ShaderWaterSwellHeight = 0.0` - (Height of the vertex waves that lift lakes and seas, in world
units. 0 turns them off. Needs a shader model 3 card.)
* `ShaderWaterFoamStrength = 0.15` - (Brightness of the foam. 1 is full white web, 0 turns foam off.)
* `ShaderWaterAutoMeasure = Yes` - (Yes calms ponds, lakes and rivers enclosed by land by their distance
from shore. Water reaching the map's edge is open sea. See [Open water](#open-water).)
* `ShaderWaterEnclosedCalm = 1` - (How much calmer enclosed water is, 0 to 1. At 1 it keeps 40% of
the wave strength and 20% of the swell. Needs `ShaderWaterAutoMeasure = Yes`.)
* `ShaderWaterZoomCompensation = No` - (Keeps the fine ripples and sun specks as they look up close
at any zoom. Zoomed out, the fine ripples double in size each time a pixel covers twice the ground,
so their detail never filters away. No keeps the fine ripples at one size, so the specks shrink with
them. The wind waves keep their true size either way, and the shortest fade out as they shrink below
a few pixels. Shader model 3 only.)

## Advanced keys

### Depth and colour

![Depth, colour and foam](images/water-depth.svg)

* `TransparentWaterDepth = 1.0` - (Depth over which the seabed fades out, and over which the
reflection, glint and foam fade in from the shoreline, so the water meets the ground without a
line. 0 gives a hard shore edge. `ShaderWaterClarity` scales it. Same key as the old water.)
* `TransparentWaterMinOpacity = 1.0` - (Opacity of deep water for the old water, and for shader
water when `ShaderWaterOpacity` is 0.)
* `ShaderWaterTexturePattern = 0.24` - (How much of `StandingWaterTexture`'s pattern shows over the water
colour, 0 to 1. The pattern keeps the water colour as its average. Shader model 3 only.)
* `ShaderWaterTextureTint = 0.46` - (How far the average hue of `StandingWaterTexture` tints the water
colour, 0 to 1, so a map with a green or brown water texture gets greener or browner water. The tint
keeps the water as bright as it was. 0 leaves the colour keys alone. Shader model 3 only.)
* `ShaderWaterTextureTintBrightness = Yes` - (Yes lets the tint carry the texture's brightness too, so a
dark water texture darkens the water and a light one lightens it. A texture of average brightness
0.625 changes nothing. Scaled by `ShaderWaterTextureTint`. Shader model 3 only.)
* `ShaderWaterCrestGlow = 0.35` - (How much of the shallow colour shows in the tall crests, as light
passing through them. They glow most where the sun shines through them towards the camera. 0 turns it
off. Shader model 3 only.)
* `ShaderWaterWhitecaps = 0.9` - (Foam on the highest crests of water more than 6 units deep. It
trails down the back of the wave and lightens the water around it. 0 turns it off, 1 suits a rough sea.
Shader model 3 only.)
* `ShaderWaterFoamDepth = 2` - (Depth where shore foam fades out. 0 turns foam off, crest foam
included. Pier walls, jetties and cliffs rising out of deep water gather foam within 15 world units.)
* `ShaderWaterShoreFoamDepth = 3.0` - (Sets where the shoreline foam lines start. They fade in from
about 3.7 times this depth and a new line follows every 2 times this depth. Gentle shores show them
wider apart than steep ones, and a flat seabed shows none however shallow it lies. Needs `ShorelineFoam`
in Options.ini. Shader model 3 only.)
* `ShaderWaterShoreFoamSurge = 0.4` - (How often a foam line rolls in, 0 to 0.9. 0.4 sends one about
every 9 seconds. 0 holds the lines still.)

### Surface

These keys control the glint and how far the waves bend the seabed. The inset in the swell picture
below shows the ripple pattern.

* `ShaderWaterSpecularSpread = 0.1` - (Widens the sun glint. The glint is the sun's reflection, so it
only shows when the camera looks toward the sun, and most maps light from behind the default view.
A wider glint catches more view angles and turns from a sharp sparkle into a broad sheen. Raise
`ShaderWaterSpecular` with it to keep the glint bright.)
* `ShaderWaterVirtualSun = Yes` - (Yes glints off a sun placed ahead of the camera at the map sun's
height, so the glint shows from every view. The glint then turns with the camera and no longer
matches the direction of shadows and lighting. Only the glint moves.)
* `ShaderWaterRefraction = 0.015` - (How far the waves bend the seabed, as a fraction of the screen.
On shader model 3 cards a model more than about 3.5 units above the seabed, or at the surface of
shallower water, neither bends nor sways, so a swimmer's body stays under the head. This needs the
scene's depth, which MSAA turns off.)
* `ShaderWaterWaveShading = 1.15` - (How much the waves light and shade the water's own colour, so
they show from straight above where the reflection is weak. The long waves carry most of it, so it
stays soft at high values. 0 leaves the colour flat. Shader model 3 only.)

On shader model 3 cards twelve wind waves are summed for every pixel. Each is 1.27 times shorter
and 0.73 times the height of the one before, heads within 63 degrees of the wind, and travels at its
own speed, long waves fastest. They calm to 30% of their height in the last 16 units of depth before
the shore. Two layers of fine ripples ride on them and give the sun its glint and sparkles.

### Open water

Waves grow with the open water the wind crosses, so ponds lie glassy and open sea rolls. With
`ShaderWaterAutoMeasure` the game measures every map cell's distance to dry ground and calms water
enclosed by land near its shore by `ShaderWaterEnclosedCalm`, sway included. Water connected to the
map's edge is open sea everywhere, harbours included, but a river does not connect a lake to it.
The other keys set the open sea's look. Rivers count as enclosed. The distances are measured again when scripts
raise or lower water or the terrain changes. Shader model 3 only, and the distance reading needs
vertex texture support.

* `ShaderWaterOpenReach = 371` - (World units from shore at which water enclosed by land counts as fully
open. The enclosed look fades into the open look over this distance. Distances stop at 2550.)

### Tiling

The foam, the water texture's pattern and the shader model 2.0a ripples repeat on a fixed grid,
which shows as a pattern across a large lake or sea. Stochastic texturing hides it. The wind waves
of shader model 3 cards never repeat and need none. The water is split into hex cells, each cell shifts and turns
the patterns by its own random amount, and every point blends the three nearest cells while keeping
the patterns' contrast. The waves travel the same way in every cell.

* `ShaderWaterStochasticSize = 502` - (World units between neighbouring cells. Smaller breaks the
pattern up more but blends more of the surface. 0 turns it off.)
* `ShaderWaterStochasticSeabed = Yes` - (The same cells also shift and turn the terrain textures under
standing water, fading in below the waterline over `TransparentWaterDepth`. Cliffs keep their own
texturing, and ground under rivers is left as it is. Terrain chunks with standing water draw through
their own shaders, which take two point lights instead of eight. No turns it off. The same tiling can
be painted onto dry ground; see [Stochastic terrain](dx9-Terrain.md#stochastic-terrain).)

### Animation

* `WaterAnimationFps = 30` - (Moves the water as if the game ran at this rate, 30 to 60. 30 gives the
original speed. 0 moves the water every frame, so it speeds up with the frame rate when the game
logic is uncapped.)

### Swell

![Swell and ripples](images/water-swell.svg)

* `ShaderWaterSwellScale = 700` - (World units one swell pattern covers. Higher gives longer swells.)
* `ShaderWaterSwellSpeed = 30` - (World units a second the swell drifts. 0 holds it still.)

The waves reach full height in water twice `ShaderWaterSwellHeight` deep and flatten towards the
shore, so their troughs never sink below the seabed. The swell rides nested square grids centred
under the camera, each with cells twice the size of the one inside it, so it is fine close by and
coarser towards the horizon. Each grid snaps to its own world lattice, so moving the camera never
makes the waves shift or shimmer. The grids cover every flat lake and sea at a level, cut to their
outlines per map cell and one cell wider, so the cut falls on dry land and the shore fades as drawn.
Standing water whose points differ in height by more than a unit keeps its own grid, and rivers stay
flat.

![Swell grid, seen from above](images/water-grid.svg)

### Reflection

![Planar reflection](images/water-reflection.svg)

* `ShaderWaterClearReflections = Yes` - (Unit, building and cliff shadows leave the sky and mirrored
scene in the water as bright as around them, as a shadow takes only the sun's light away. They still
darken the water's own colour and hide the glint and specks. No dims the reflections in shadow too.
Shader model 3 only.)
* `ShaderWaterSoftShadows = Yes` - (Shadows in the water blur with depth, up to 4 world units, and
sway with the ripples, as sunlight scatters through the water. No keeps them as sharp as on the
ground. Shader model 3 only.)

* `ShaderWaterPlanarStrength = 0.3` - (Reflection the mirrored scene adds on top of the sky's. 0
leaves the mirror only at grazing angles. Water at another height than the one under the view fades
to the skybox over 4 world units.)
* `ShaderWaterPlanarDistortion = 0.025` - (How far the waves bend the mirrored scene, as a fraction of
the screen. It follows the wave slopes, so `ShaderWaterWaveStrength` and calmer enclosed water scale
it too. On shader model 3 cards the mirrored scene also sways with the waves, as far as the seabed's
image does from the default up, and less below it. 0 keeps the mirror sharp and still.)

### Retired keys

These keys still load but do nothing, as the water uses fixed values for them:
`ShaderWaterSparkleSize`, `ShaderWaterSparkleSpread`,
`ShaderWaterEnclosedWaves`, `ShaderWaterEnclosedWaveScale`, `ShaderWaterEnclosedSwell`,
`ShaderWaterEnclosedColor`, `ShaderWaterStochasticSharpness`, `ShaderWaterStochasticRandom`,
`ShaderWaterStochasticRotation`, `ShaderWaterFoamReach`, `ShaderWaterFoamScale` and
`ShaderWaterPlanarFade`.

