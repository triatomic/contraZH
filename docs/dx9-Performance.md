# Supersampling

`Supersampling` on the Graphics page offers `150%`, `200%` and [`16K`](#16k). The world renders to a target that
many percent of the screen's size each way and is filtered down to the screen with a box filter,
which smooths edges, alpha-tested cutouts, particles and shader output alike. The interface and
the mouse draw after that at the screen's own size, so text stays sharp. Unlike MSAA the larger
target is single sampled, so the scene's depth stays readable and ambient occlusion, soft
particles, the storm haze and every other depth-reading effect keep working, now supersampled too.

Notes:
* 200% draws four times the pixels. Zoomed in on a big fight it costs about what MSAA 8x does.
* Supersampling takes MSAA's place; the Anti-aliasing box greys out while it is on.
* `Options.ini` stores it as `SuperSampling = 150` or `200`.
* The `CONTRA_SSAA` environment variable set to a percent overrides the option for one run.

## 16K

The `16K` entry is for screenshots, not for play. It renders the world 15360 pixels wide on any
screen, which is 600% at 2560x1440 and 400% at 4K, and the frame rate drops to match.

* While it is on, both screenshot keys save the world at its full size as a PNG, 15360x8640 on a
16:9 screen. The shot has no interface and no mouse, because those draw after the world is
shrunk to the screen.
* The game pauses for several seconds while the file is written. A shot is often over 100 MB.
* The colour grade runs at the full size in this mode, so the saved picture carries it.
* The world's colour and depth take about 1 GB of video memory, and every effect that copies the
scene takes another 0.5 GB. If the card cannot make the target, supersampling turns itself off.
* A card that cannot make textures 15360 wide gets the largest scene it can make.
* It lasts for one run. `Options.ini` keeps the percent saved before, so the next launch returns to
it, and a `SuperSampling` value typed into the file never turns 16K on.
* `CONTRA_SSAA=15360` starts a run in 16K.
* The combo's fourth entry reads its label from `GUI:SuperSampling3` in `Generals.str`.
* The combo needs a layout with the `ComboBoxSuperSampling` row, which `build/add_ssaa_wnd.py`, a
local script that is not in the repository, adds to a loose `OptionsMenu.wnd`.

# SMAA

`SMAA` in the `Anti-aliasing` list smooths jagged edges with Enhanced Subpixel Morphological
Antialiasing ([SMAA 1x](https://github.com/iryoku/smaa), High preset). It finds edges by colour in the
finished 3D scene, works out the shape of each one and blends the pixels along it. The scene's depth
stays readable, so ambient occlusion, soft particles and every other depth-reading effect keep working.

Notes:
* It runs before health bars, icons, captions and the interface draw, so those stay sharp.
* It also smooths alpha-tested edges such as fences and trees, which MSAA leaves jagged. It cannot
recover detail thinner than a pixel, which supersampling can.
* The GPU cost on an RTX 4070 is about 0.13 ms at 1920x1080, 0.2 to 0.3 ms at 2560x1440 and 0.6 ms at
4K. A picture with more edges costs more.
* MSAA and supersampling take its place while either is on.
* `Options.ini` stores it as `SMAA = yes`.
* The list entry reads its label from `GUI:AntiAliasing4` in `Generals.str` and shows `SMAA` without it.
* Needs the Direct3D 9 build and shader model 3. On older cards the entry does nothing.

# Repeated state calls

The renderer skips Direct3D calls that would set what is already set:
* Vertex shaders, vertex formats, the instance stream and stream frequencies are bound only when they change.
* Path tracing's extra light passes switch only the blend states that differ from the model's own pass, and put back only those.

Notes:
* The `CONTRA_BINDCACHE` environment variable set to `0` sends every bind again.

# Unseen model pieces

A model piece is skipped when it cannot show on screen, before any of its draws:
* A flat one-sided piece, such as a poster or a wall panel, seen from behind.
* A piece whose own turned box lies outside the view, even though its larger map-aligned box reaches it.

Notes:
* Pieces facing away from the sun still cast shadows.
* Two-sided pieces, skinned meshes and camera-facing sprites are never skipped for facing away.
* The `CONTRA_UNSEEN_CULL` environment variable set to `0` turns both checks off.

# Hardware instancing

Copies of the same vehicle, structure or prop draw together in one call per mesh piece, in the
shadow map and in the main view along with their shadow and highlight passes. Needs the Direct3D 9
build and a shader model 3 card; other cards draw as before.

Notes:
* These still draw one at a time: infantry and other skinned meshes, fading units, camera-facing
sprites, objects lit by point lights or by more dynamic lights than they draw per pixel, and
objects under shroud, jamming, frozen or heat vision overlays.
* With [Path tracing](contraZH-Options.md#path-tracing) on, objects under its lamp lights draw
together too, each mesh piece with the lights reaching it.
* The `CONTRA_INSTANCING` environment variable helps track down rendering faults: `0` turns it off,
`1` limits it to the shadow map, `2` adds main view objects without shadow or highlight passes, and
`3` (the default) covers everything.

# Solid shadow casters

Model pieces without cut-out or see-through textures go into the shadow map without their textures
and materials. All copies of a piece draw together there, even when they differ by texture scrolling
such as tank treads, and a piece split by texture usually draws as one. Shadows look the same. Needs the
Direct3D 9 build and a shader model 3 card; other cards draw as before.

Notes:
* These still draw with their textures: fences, leaves and other cut-outs, infantry and other
skinned meshes, and camera-facing sprites.
* The `CONTRA_SOLIDCASTERS` environment variable set to `0` draws them with their textures again.

# GPU light grid

With [Path tracing](contraZH-Options.md#path-tracing) on Quality, the graphics card finds the lamp
lights reaching each pixel of an instanced model. Each frame the lights are sorted into a map grid
and handed to the card, and each group of copies draws its lights in one pass. Before, the CPU
picked lights for every mesh piece and drew them twelve at a time. Needs the Direct3D 9 build and a
shader model 3 card; other cards draw as before.

Terrain and roads have a grid of their own. Each road and terrain tile that lamps reach draws once more
for all of them. Before, they drew once more for every eight lights, or every two under standing water.
The picture is the same.

Notes:
* Models drawn one at a time, such as infantry, still take their lights from the CPU. So do bridges, flat terrain and the ground in water reflections.
* Cards that cannot read shadow depth directly light the ground as before.
* A grid cell holds at most 64 lights, the most important ones.
* The `CONTRA_GPULIGHTS` environment variable, or the `-gpulights` command-line option, set to `0`
returns to the CPU's lights, and `2` shades the ground by how many lights reach each cell.

# GPU skinning

Infantry and other skinned meshes bend on the graphics card instead of the CPU, in the shadow map
and in the main view along with their shadow and highlight passes. Needs the Direct3D 9 build and a
shader model 2 card; other cards skin on the CPU as before.

Notes:
* These still skin on the CPU: meshes following more than 70 bones, camera-facing or sorted meshes,
objects lit by point lights or by more dynamic lights than they draw per pixel, and objects under
shroud, jamming, frozen or heat vision overlays.
* The `CONTRA_GPU_SKINNING` environment variable helps track down rendering faults: `0` turns it
off, `1` limits it to the shadow map, `2` adds main view skins without shadow or highlight passes,
and `3` (the default) covers everything.

# Faster translucent effects

Additive effects such as fire, glows, lasers and muzzle flashes skip depth sorting and draw in
batches after the sorted smoke and other alpha blended effects. Sorted effects that share a texture
and shader draw together instead of one draw per overlapping piece. Models with alpha blended
materials (soft texture alpha, glass, canopies) sort back to front as whole objects and draw
straight from video memory, between the sorted effects. Heavy battles with lots of smoke, fire and
translucent models keep a higher frame rate. Direct3D 9 build only.

Notes:
* Fire and glows now always show on top of smoke, even smoke in front of them.
* A translucent model's own triangles draw in file order, so a complex one seen through itself
may layer wrongly.
* Skinned translucent models and alpha tested models draw as before.
* Multiply and screen blended effects still sort with the alpha blended ones.
* The `CONTRA_BLENDSORT` environment variable helps track down rendering faults: `0` sorts every
translucent triangle and draws each piece on its own, `1` adds the additive batches and shared
draws, and `2` (the default) also sorts translucent models as whole objects.

# Screen-space shadow receiving

Units and buildings take the sun's shadow in one full-screen draw instead of each drawing a second
time. The pass finds each object pixel's position from the scene's depth and reads the shadow map
there. Scenes with many objects issue far fewer draw calls. Direct3D 9 build only.

Notes:
* Terrain, roads, bridges and water still shade themselves.
* Needs a readable scene depth, so MSAA and drivers without INTZ depth textures keep the per-object
shadow draws.
* The coloured outline of a unit hidden behind a building darkens where the building's face is in
shade.
* The `CONTRA_SCREENSHADOW` environment variable set to `0` returns to the per-object shadow draws.

# Flip model presentation

The Direct3D 9 build runs on a Direct3D 9Ex device. Windowed and borderless modes present through a
flip model swap chain, which skips the desktop compositor's copy and lets a borderless window at
desktop resolution flip straight to the screen. MSAA still works; the scene renders to a
multisampled target that resolves into the swap chain each frame.

Notes:
* Fullscreen keeps the classic swap chain.
* Terrain and tree textures ignore the texture reduction setting.
* The `-d3d9` command-line option, or the `CONTRA_D3D9EX` environment variable set to `0`, returns to a plain Direct3D 9 device.

# Threads

The game spreads part of each frame over several processor cores.

* Direct3D 9Ex builds make their Direct3D calls on a render thread. The game records each call and
goes on, and the thread runs the calls in order. The game waits only when a call has to answer, or
when the thread is a whole frame behind.
* With `LowLatency = yes` the game also waits for the frame it just drew before it reads the mouse
and keyboard for the next one, so the thread adds no delay between input and picture. The simulation
runs while that frame is shown.
* Particles, the lights that units, buildings and effects cast, and the skeletons of units and
buildings near the view update on several threads.
* The same threads find which model pieces the camera and the shadow map can see, so the game only
draws the lists they return.
* The simulation still runs on one thread, except that map-wide searches for a target measure their
distances on several. Their results come back in the same order, so replays and network matches do
not change.
* Processors with fewer than four threads, and plain Direct3D 9 devices (`-d3d9`),
have no render thread.
* `CONTRA_RENDERTHREAD=0` turns the render thread off for one run, and `WB_PARALLEL=0` the rest.
