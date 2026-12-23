# Water

Lakes, seas and rivers are shaded per pixel. The seabed ripples through the waves and fades into
the water colour with depth, the surface mirrors the cliffs, trees, units and buildings around it
against the map's skybox, the sun glints off the waves, and foam gathers along the shore and on swell
crests. Unit, building and cliff shadows darken the water when shadow mapping is on. Needs the
Direct3D 9 build and shader model 2.0a; other cards get the old water.

Shader model 3 cards draw the full look. Twelve wind waves are summed for every pixel, each with
its own heading, length and speed, so the surface never repeats and changes shape as it travels. The
water runs from a turquoise shallow colour to a deep blue with depth, caustics play on the seabed in
the shallows, and foam lines roll in to the shore. The lit side of a wave turns towards the shallow
colour, tall crests glow where the sun shines through them, and whitecaps fray into lace down the back
of the wave they broke on. `ShaderWaterSparkle` adds
small sun sparkles beside the broad glint, `ShaderWaterTextureTint` shifts the colour to the hue of
the map's water texture, and `ShaderWaterTexturePattern` brings the texture's pattern back.
`ShaderWaterMurk` sets how much silt softens the seabed and drifts over it. Shader model 2.0a cards
keep the water texture and two wave layers.

## Pages

* [Water.ini](Water-ini.md) - the main and advanced `Water.ini` keys by look
* [Key Reference](Water-Key-Reference.md) - every key with its format, default and range
* [Textures & Notes](Water-Textures.md) - normal, swell and foam textures, and notes

# Decals over water

Radius decals draw after the water, so they keep their own colours over it. They cover special power
cursors, delivery markers and every other `RadiusDecalTemplate`. They still lie on the seabed, under
the mouse, unless [`RadiusDecalsAboveWater`](GameData.md#radius-decals-above-water) lifts them to the
surface.

An object can also draw a marker through `Shadow = SHADOW_DECAL` and a `ShadowTexture` whose name does
not start with `shadow`, as the Spy Satellite's eye does. These markers draw after the water too, with
white as the clear part. They keep their own colours but take the brightness of what lies under them,
so they stay subtle on dark ground and in fog. They need the Direct3D 9 build and shader model 2.0a.
Without them the texture multiplies the ground, so water tints the marker.

# Options.ini

* `ShowSoftWaterEdge = Yes` - (`New Water` in the options menu. On picks shader water, off the
old flat water.)
* `WaterReflections = Yes` - (`Water reflections` in the options menu, applied on Accept. No keeps
only the skybox in the water. The mirror draws the scene a second time at half resolution. Needs
`CheckWaterReflections` in `OptionsMenu.wnd` for the menu control.)
* `ShorelineFoam = Yes` - (`Shoreline foam` in the options menu. Lines of foam roll in to the
shore one after another, out of step along it, and a thin, torn line of foam washes in and out at
the waterline.
It follows `ShaderWaterFoamStrength`, `ShaderWaterShoreFoamDepth` and
`ShaderWaterShoreFoamSurge` shape it, and `ShaderWaterFoamDepth = 0` turns it off.
Shader model 3 lakes and seas only, not rivers. Needs `CheckShorelineFoam` in `OptionsMenu.wnd` for
the menu control.)
