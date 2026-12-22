# WorldBuilder Qt

A port of the Zero Hour WorldBuilder map editor from MFC to Qt. It keeps the classic workflow and
adds a dark theme, faster search and repair tools for maps made against other mods, and editors
for `map.ini` and other INI files. It builds from this repository, so it reads the same game data
and draws the same Direct3D 9 effects as the Contra game build.

It builds on Adriane's WorldBuilder, whose additions are listed in [Adriane's
changelog](https://github.com/triatomic/contraZH/blob/main/GeneralsMD/Code/Tools/WorldBuilder/docs/ChangeLog%20-%20Adriane.txt).

## Pages

* [Selection & Objects](WorldBuilder-Qt-Objects.md) - selection, object placement and the build list
* [Terrain Brushes](WorldBuilder-Qt-Terrain-Brushes.md) - brush files, new textures and Terrain.ini keys
* [Viewing & D3D9 Effects](WorldBuilder-Qt-Viewing.md) - model display options and the Direct3D 9 effects
* [Scripts & INI](WorldBuilder-Qt-Scripts-and-INI.md) - the script editor and the map.ini and INI editors
* [Map Generator & MCP](WorldBuilder-Qt-Map-Generator.md) - the map generator and the MCP server
* [MCP Server](WorldBuilder-Qt-MCP.md) - setup, tools, conventions and limits of the MCP server

## Running

WorldBuilder loads game data from its own folder, so it must sit inside a Zero Hour install. Copy
the exe and the Qt DLLs next to it into the game folder and run it from there. The Qt runtime ships
with the build; no separate Qt install is needed to run it.

WorldBuilder and the game use separate instance identifiers, so either can start while the
other is running. WorldBuilder does not consume a game instance number or make the game load
an `Options_InstanceXX.ini` file.

| Exe | Renderer |
|---|---|
| `WorldBuilderZH_Qt.exe` | Direct3D 8 |
| `WorldBuilderZH_Qt_D3D9.exe` | Direct3D 9, draws the D3D9 effects |
| `WorldBuilderZH_Qt_D3D9_x64.exe` | Direct3D 9, 64-bit |

The Direct3D 9 exe has its shaders built in and needs no shader files. A file of the same name in the
game folder's `shaders\` folder overrides the built-in shader. Shaders from a different build of the
source tree load but draw terrain, roads and water wrong, so delete them if that happens.

## Interface

* Theme - (Dark, light, or following Windows. Stored in `WorldBuilder.ini`.)
* Tool windows remember their size and position, and stay on screen. Window > Reset Window Positions
puts them back. A window follows the cursor onto another monitor when dragged there. A window with
no saved position opens centered on the main window, and a saved position that is no longer on any
monitor is pulled back into view.
* Undo history depth is a setting; the default is 64 steps.
* Long combo boxes filter as you type when "Search in combo boxes" is ticked in the Entity Finder.
The NewSearch box beside it turns on live filtering in the tree pickers.
* Shift+F5 resets the Direct3D device.
* Brush size has hotkeys, and the brush panels accept values past the slider's cap.
* Open Map shows a preview for every map, including maps packed in a `.big`. A map with no `.tga`
gets a generated one.

## Building

WorldBuilder builds as a 32-bit or a 64-bit program. The 32-bit build needs Qt 5.15.2 for 32-bit
MSVC (`msvc2019`). Run inside an x86 MSVC environment:

```
cmake --preset win32-qt-d3d9 -DCMAKE_PREFIX_PATH="C:/Qt/5.15.2/msvc2019"
cmake --build --preset win32-qt-d3d9 --target z_worldbuilder
cmake --build --preset win32-qt-d3d9 --target rts_shaders
```

Use the `win32-qt` preset for the Direct3D 8 exe.

### 64-bit build

The CMake option `RTS_BUILD_64BIT` builds the Zero Hour game, WorldBuilder and
[W3DView](contraZH-W3DView.md) as 64-bit programs. It is off by default, and the `win64` presets turn
it on. The presets take OpenAL Soft and FFmpeg from [vcpkg](https://github.com/microsoft/vcpkg), so set
`VCPKG_ROOT` to a vcpkg checkout. The first configure builds both libraries. Run inside an x64 MSVC
environment with the 64-bit Qt (`msvc2019_64`):

```
set VCPKG_ROOT=C:\vcpkg
cmake --preset win64-qt -DCMAKE_PREFIX_PATH="C:/Qt/5.15.2/msvc2019_64"
cmake --build --preset win64-qt --target z_generals z_worldbuilder z_w3dview
```

| Preset | Builds |
|---|---|
| `win64` | The game, the MFC WorldBuilder and W3DView. It needs no Qt. |
| `win64-qt` | The game, the Qt WorldBuilder and W3DView. |
| `win64-debug` | The debug version of `win64`. |

* The exe names end in `_x64`. The game is `generalszh_x64.exe`.
* GUIEdit and the other tools stay 32-bit.
* It always draws with Direct3D 9, because Windows has no 64-bit Direct3D 8.
* The game and WorldBuilder play sound through OpenAL Soft, and the game plays its Bink movies through FFmpeg, because `mss32.dll` and `binkw32.dll` are 32-bit. Both libraries are linked into the exe.
* The game maps its `.big` archives into memory and reads the files in place. Tools that show the working set report more memory for it, but Windows can drop these pages at any time. While the game runs, no other program can shorten or replace an archive. The game reads archives the usual way on Windows 7 and on network or removable drives. `CONTRA_MAPARCHIVES=0` turns the mapping off for one run.
* W3DView plays no sound.
* The 64-bit game cannot share a LAN game or a replay with the 32-bit game. Both run the same match differently after a while, because their floating-point code differs. A LAN game refuses a player with the other build.
* `-DRTS_BUILD_OPTION_MODERN_MEDIA=OFF` builds without sound and movies, and without the two libraries.
* 32-bit and 64-bit Qt DLLs have the same names, so the two Qt builds need separate folders unless Qt is linked statically.
* With `RTS_BUILD_GENERALS_ONLINE` it builds the [64-bit online game](contraZH-Generals-Online.md#64-bit-build) without WorldBuilder and W3DView.
* It cannot be combined with `RTS_BUILD_OPTION_PROFILE`.

The [Qt build
guide](https://github.com/triatomic/contraZH/blob/main/GeneralsMD/Code/Tools/WorldBuilder/docs/QT-BUILD.md)
covers the Qt install and the debugging switches.
