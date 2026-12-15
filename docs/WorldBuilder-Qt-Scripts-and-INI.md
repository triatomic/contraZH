# Script editor

* The tree filters as you type (with NewSearch on) and matches names, comments and every
parameter.
* Find Next and Find Prev step through the matches in either direction. Enter in the search box
finds the next match and Shift+Enter the previous one.
* Show chips narrow the tree to warnings, active or inactive, and difficulty.
* F2 renames, Ctrl+D duplicates and Delete deletes, after a confirmation that can be turned off.
* Ctrl+C and Ctrl+V copy conditions and actions between scripts.
* A coordinate parameter takes a position copied from Object Properties or Waypoint Options. Paste,
or Ctrl+V in any of its fields, fills X and Y and keeps Z. Text with three numbers fills Z too.
* The detail pane links to the scripts a script calls and is called by. Clicking a unit or waypoint
selects it in the 3D view and centres the camera on it.
* Ctrl+H opens find and replace for parameter values across all scripts, or only the selected one.
Script names, folders and comments are never touched.
* F4 toggles the editor. Clear All empties the script list and can be undone.
* Command keys - (Alt+F New Folder, Alt+N New Script, Alt+E Edit, Alt+C Copy, Alt+D Delete,
Alt+V Verify, Ctrl+Z Undo, Ctrl+Y or Ctrl+Shift+Z Redo, Ctrl+S Save. The More button, Alt+M,
opens on hover and holds the debug, Patch "GC_", Replace Missing, Clear All, export and import
commands.)
* Save commits the scripts and saves the map. OK commits the scripts to the map and closes the
editor without saving the map file. The window's X hides the editor like F4 and keeps its edits.
* The editor has no minimize button. While it is open it follows player, team and build list
edits made elsewhere, and saving scripts leaves them untouched.
* In a name picker, a click or an arrow key takes the highlighted match. Enter completes the name
when one match is left, and a second Enter accepts it. The OK button stores the text as typed.

A map made against another mod can name objects your game data lacks. Such a script shows them on
a [Missing] line. Clicking a name opens the Edit dialog on the row that uses it, and the object
picker preselects the closest existing name. F3 and Shift+F3 step through other close matches.

Replace Missing Unit and the Team Builder and Build List repairs use the same name matching.
Replace All shows a report of every swap, which can be corrected before applying.

## Nearest object for command abilities

The Team menu offers three versions of **Use command ability -- all** for a specified
object type or named object-type list.

| Action | Eligible owners |
|---|---|
| Nearest object type | Any player, including neutral |
| Nearest enemy object type | Enemies of the acting team's player |
| Nearest own or allied object type | The acting team's player and its allies |

The actions choose the closest valid target to the centre of the acting team. The
existing action keeps its saved ID and now also considers targets owned by other allies.

## Team Builder

The original Team Builder layout has Edit, Undo, Redo and Save Now buttons. Undo and Redo step
through the edits made since the window opened. Save Now commits the teams and saves the map
without closing the window.

| Key | Command |
|---|---|
| Alt+S | Select Team Members |
| Alt+N | New Team |
| Alt+E | Edit |
| Alt+C | Copy |
| Alt+D | Delete |
| Alt+U, Alt+W | Move Up, Move Down |
| Alt+F | Fix Missing Units |
| Alt+X, Alt+I | Export Teams, Import Teams |
| Ctrl+Z | Undo |
| Ctrl+Y, Ctrl+Shift+Z | Redo |
| Ctrl+S | Save Now |

## Scripts as JSON

* Export Scripts saves `.json` as well as `.scb`; pick **Script JSON** in the save dialog.
* Import Scripts opens either kind. A `.json` file imports exactly like the `.scb` it came from, so
scripts can be edited in a text editor and brought back.
* The classic editor can import files that remove script groups or replace players without crashing.
* An unedited `.json` converts back to the original `.scb` byte for byte, so `SkirmishScripts.scb`
and other script files survive the round trip.

## Editing a script file

Import Scripts asks whether to edit the file or merge it into the map.

* Edit - (Replaces the map's players, teams and scripts with the file's, as one step Undo reverses.
Every player the file names is created, with the faction its name implies, such as
`SkirmishAmerica` to `FactionAmerica`. Export Scripts then offers to save straight back to the
file, in its own format.)
* Merge - (Adds the scripts to the map's players. A team whose owner player is missing asks for a
new owner.)

Edit works best on an empty map, because objects on the map keep their old teams.

Every import ends with a report of the players it created and each team whose owner player was
missing, with where that team went.

Editing the JSON:
* Each script holds `or`, a list of OR clauses. The conditions inside one clause are AND-ed, as in
the editor.
* A new condition or action needs only `name` and `parameters`, for example
`{"name": "QUICK_GAME_ENABLED", "parameters": []}`. The game matches it by name.
* A comparison parameter's `comparison` name (`GREATER_EQUAL` and the like) wins over its `int`.
* Leave `nameTable` alone; new names are added to it on import.
* A file that fails to convert shows why, with the line for a JSON syntax error, and imports
nothing.

# map.ini and INI editing

File > Map.ini:

* Open map.ini (internal) - (Edits the file inside WorldBuilder. Object names the game data does not
know are underlined, and right-click offers the closest matches.)
* Reload map.ini and Check map.ini - (Apply or check the file without reopening the map. The report
lists every block that failed to parse; only those blocks are dropped.)
* Auto-reload map.ini on change - (Reloads when the file is saved outside WorldBuilder.)
* Water tuning - (Lists the map's water keys like the Render Tuner's Water page, with a slider and a
number for each, in the sections Colour, Waves, Light, Foam, and Other. Changes show in the 3D view
at once. A ring marks a key `map.ini` leaves out, an amber dot one that differs from `Water.ini`,
and the tick under a slider the `Water.ini` value. Point at a key to read what it does. Presets sets
the Lagoon, Deep sea, or Lake look. Advanced keys, or the link under a section, shows the rest.
The keys are explained in [Water](Water.md).)
* Water tuning > Undo and reset - (The curved arrow on a row takes back its last change, and Ctrl+Z
the last change on any tab. The round arrow removes the key from `map.ini`, so the map follows
`Water.ini` again.)
* Water tuning > Filter - (Shows the keys of every tab whose name or help holds the words you type.
Ctrl+F goes to it.)
* Water tuning > Save - (Click Save to write the changes to `map.ini`, or tick Save while changing to
save by itself on every tab. Unsaved changes stay when the window closes and are dropped when you
switch maps. Water keys go to the `WaterTransparency` block. WorldBuilder offers to create
`map.ini` when the map has none.)
* Water tuning > Old water - (`AdditiveBlending` switches between the old additive water and shader
water. The `ShaderWater` keys are off while `AdditiveBlending` is Yes or `IsWater` is No.)
* Water tuning > Glint, Ground, Blend, Sky, and Colour grade - (Tune the `TerrainGlint`,
`GroundNoise`, `TerrainHeightBlend`, `SkyCloud`, and `ColorLut` keys of
[Direct3D 9 Features](dx9feat.md) the same way. A changed key is saved to the `GameData` block of
`map.ini`, which the game reads per map; reset returns the map to `GameData.ini`. An effect that is
off under Level Of Detail > FX Shaders shows no change.)

* Water tuning > Fog - (Enables distance fog for the map and previews it in the 3D view.
Choose Sun, Desert, Futuristic, DarkHorse, Apocalyptic, or Custom. Set the custom colour, start
and end depths, maximum strength, and sun influence. Changes save to the `GameData` block of
`map.ini`; reset removes the override and restores the mod's value. The preview needs D3D9 and
readable depth, so MSAA disables it. See [Distance fog](contraZH-GameData.md#distance-fog).)

* Water tuning > Weather - (Previews falling snow with the game's weather renderer.
Enable snow and tune its texture, density, fall speed, sway, and flake size. Point sprites and
textured quads use the same settings as the game. Changes save to the `Weather` block of
`map.ini`; reset removes a key and restores its `Weather.ini` value. Weather also loads when
opening or reloading a map and clears when switching maps. Box dimensions must be at least 1;
invalid values are rejected when loading the INI.)

The same editor opens any INI file from its own File menu. It completes names from the game's INI
data, narrowed to the values each key takes, and Ctrl+Space opens a searchable picker. It also
checks the file's structure.

