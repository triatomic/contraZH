# Electric shading

Arcs take the sprite's own colour most of the way to white, so blue, green and red effects keep their hue.

## Styles

![A plain flare and the four styles, in three colours](images/electric-overview.png)

`ElectricStyle` picks how the arcs look. Set it in `GameData.ini` for the whole game, and in a
`ParticleSystem`, a `W3DLaserDraw` or a `W3DModelDraw` to give that one effect a style of its own.

* `ElectricStyle = Forked` - (Default. A few large forked bolts with a coloured glow, which dim until
the next crackle.)
* `ElectricStyle = Subtle` - (Closest to the plain sprite. The sprite's own bright parts surge, and
faint bolts show only near them.)
* `ElectricStyle = Storm` - (`Forked` with a second layer of finer bolts across it.)
* `ElectricStyle = Classic` - (Thin loops all over the sprite, the look before styles existed.)

Every other key on this page works with every style. A card without shader model 2.0a draws `Classic`
whatever the key says.

## Arcs

![ElectricArcs, ElectricArcSharpness and ElectricNoiseSize](images/electric-arcs.png)

* `ElectricArcs = 1.5` - (Arc brightness. 0 turns the arcs off, leaving jitter and flicker. Past 4
the arcs wash the sprite white.)
* `ElectricArcSharpness = 10` - (Arc thickness. Low values give broad glowing bands, high values thin
threads. Past 30, `Classic`'s threads break into dots.)
* `ElectricNoiseSize = 40` - (World units across one tile of arc noise. Smaller gives more, closer
arcs. It is measured in the world, not per sprite, so a big effect carries more arcs than a small
spark.)

## Jitter and flicker

![ElectricJitter and ElectricFlicker, with arcs off](images/electric-jitter-flicker.png)

* `ElectricJitter = 0.03` - (How far the texture jumps each crackle, in texture widths. It bends the
flare's rays and edges.)
* `ElectricFlicker = 0.6` - (How far brightness swings, as a fraction. It varies across the sprite
and from crackle to crackle. Past 2 the dim patches go black.)

## Crackle rate

Each crackle moves the noise to a fresh spot, so arcs, jitter and flicker all change at once.

![Four consecutive crackles](images/electric-crackles.png)

![ElectricRate 5, 15 and 30, one second](images/electric-rate.gif)

* `ElectricRate = 15` - (Crackles per second. 0 freezes the arcs in place. Above the frame rate
every frame crackles, so higher values look the same.)

## Distance

The pitched camera sees the top of the screen from much further away than the bottom, and zooming
out moves everything further still. Past the default camera's distance, `CameraHeight` over the
sine of `CameraPitch`, arcs widen with distance so they stay at least a pixel or two wide. Without
that they would thin to broken, shimmering dots.

![Arcs at 1, 2 and 4 times the default distance](images/electric-distance.png)

There is no key for this. It follows `CameraHeight` and `CameraPitch`.

