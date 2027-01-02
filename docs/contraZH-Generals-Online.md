# Generals Online (experimental)

Optional build with GenOnline, the Generals Online team's 2026.12 client (`v2026.12.5`)
([community-outpost/genonline-client](https://github.com/community-outpost/genonline-client)).
Sign-in, lobbies, chat, friends and stats run over the GenOnline service
(`api.generals.online`, REST plus a realtime hub). Match traffic runs peer to peer over Valve's
GameNetworkingSockets.

* Off by default; a normal build compiles all of it out.
* `-DRTS_BUILD_GENERALS_ONLINE=ON` builds it. It needs vcpkg. Configure the `win32` preset with vcpkg's toolchain
  file, `-DVCPKG_TARGET_TRIPLET=x86-windows-static-md` and the repository's `triplets` folder as
  `VCPKG_OVERLAY_TRIPLETS`. Online opens GenOnline's sign-in and menus. LAN and skirmish keep working.
* The exe keeps Contra's names, `generalszh.exe` and `generalszh_c.exe` with cheats.
* It builds as a 64-bit program too, see [64-bit build](#64-bit-build).

Notes:
* Untested against the live service. The service checks the exe and INI checksums, and whether it admits Contra's is unknown.
* Contra's builds do not update themselves, send no hardware fingerprint and send no crash reports. The anti-cheat check is a stub.
* Contra's builds never use Easy Anti-Cheat, even when the official launcher has turned it on in the shared `settings.client.json`. They cannot join a lobby that requires it. The official client keeps its setting.
* Contra's builds load only their own GenOnline data pack. They ignore the packs and hidden files (`data.include` and `data.exclude`) that the official launcher lists in the same file. `-mod` still works.
* See `PORT_NOTES.md` beside the sources in `Core/GameEngine/Source/GameNetwork/GenOnline/` for details and deviations.

## Build options

Contra's trees set these CMake options:

* `GENONLINE_ENVIRONMENT = test` - the service: `test` is `api-test.generals.online`, `live` is
  `api.generals.online`. Empty picks from the git tag, test for a `vYYYY.MM.N-rc.N` tag and live otherwise.
* `RTS_GENERALS_ONLINE_DETERMINISTIC_MATH = OFF` - see [Float math](#float-math).
* `RTS_DEBUG_MULTI_INSTANCE = ON` - a second copy of the game can start, with its own options,
  replays and login, for testing a lobby on one PC.
* `GENONLINE_SENTRY_DSN` empty - a crash report address. Empty turns crash reports off.

`network.environment` in `settings.client.json` overrides `GENONLINE_ENVIRONMENT`.

## 64-bit build

Run inside an x64 MSVC environment. The `win64` preset brings its own vcpkg toolchain and triplet:

```
set VCPKG_ROOT=C:\vcpkg
cmake --preset win64 -B build/win64-genonline -DRTS_BUILD_GENERALS_ONLINE=ON
cmake --build build/win64-genonline --config Release --target z_generals
```

* The exe is `generalszh_x64.exe`, or `generalszh_c_x64.exe` with cheats. It can sit in the same game folder as the 32-bit exe and uses the same data pack, login and settings.
* 64-bit and 32-bit players cannot share a match, because the two builds run it differently after a while. Each build sees the other's lobbies as a different version and cannot join them.
* Sound comes from OpenAL Soft and movies from FFmpeg, as in the [64-bit offline build](WorldBuilder-Qt.md#64-bit-build).
* WorldBuilder and W3DView are built by the offline `win64` presets only.

## Data pack and menus

GenOnline's menus, art and fonts come from the data pack `genonline_zerohour@2026.12.5.gpk` next to
the exe. Build it with:

```
python GenOnline/tools/pack_genonline_data.py zerohour 2026.12.5 <exe folder> contra
```

The last argument lays Contra's colour theme over GenOnline's Zero Hour files.

* The pack's shell menus rank above every BIG; only loose layouts in the game folder win over them.
* The `contra` pack leaves out `MainMenu.wnd`, `OptionsMenu.wnd`, `SkirmishGameOptionsMenu.wnd` and
`LanGameOptionsMenu.wnd`, so those come from Contra's BIGs or loose files. The list is
`OVERLAY_OMITS` in `pack_genonline_data.py`.
* It also leaves out GenOnline's wide blue menu border (`ZZ_GenOnline_MainMenuRuler.INI` and its texture), so the menus keep Contra's border.
* It leaves out GenOnline's player colour file (`ZZ_GenOnline_Colors12.INI`) too. The player colours are
the 16 of Contra's `multiplayer.ini`, with Contra's own shades. Every game offers all of them.
The online service holds only the first 12, so in an online lobby the players' clients share the last four
(Lavender, Purple, Cherry and Pink) with each other directly.
* The welcome screen puts Custom Match first. Its Quickmatch button is disabled in Contra's builds.

GenOnline keeps its settings in `%LOCALAPPDATA%\genonline\settings.client.json`, beside its login,
logs and crash dumps.

## Engine differences in the online build

These apply to the whole executable, skirmish and campaign included.

### 60 Hz simulation

Logic runs at 60 Hz in every mode, as GenOnline's client does. Speeds, reloads and millisecond
durations are unchanged. Raw-frame code (turret turn rates, death arcs, particle keyframes, script
timers, deploy animations) keeps retail timing through a 30 Hz base frame counter.

* The online build has its own exe checksum, so it shares LAN games and replays only with itself.
* Offline games keep Contra's pacing. Logic steps at 60 Hz while rendering follows the Render FPS Limit option.
* `v2026.12.3-rc.1` moves more raw-frame code back to retail timing: weapon delays under rate-of-fire
bonuses, turret pitch and idle scan, missile steering, helicopter crashes, friction, braking and fall
damage, toppling, hack times, random delays and script waits. On the client side it covers recoil,
suspension, wheel spin, water drift, tread dust and screen fades.

### Float math

The online build uses the CPU's float math with denormals flushed to zero, like the offline build.

* Every player in a match needs the same exe on Windows.
* GenOnline's own client uses GameMath. A match against it, or against another operating system, needs `-DRTS_GENERALS_ONLINE_DETERMINISTIC_MATH=ON`.

### Desync checks

Players compare a checksum of the game state every 100 logic frames, as GenOnline's release client does.
Previously, the online build did so on every frame. To track down a desync, every player can start the
game with `-NetCRCInterval 1`. Players with different values get a false desync.

### Online match settings

During an online match the frame rate limit, adaptive quality and camera speeds come from the
`render` and `camera` blocks of `settings.client.json`. The lobby sets the highest camera, which scales
with the screen's aspect ratio. `max_height_only_when_lobby_host` in that file is the height for lobbies
you host, as the height for a 4:3 screen; the lobby converts it to the height on yours. After the match Contra's values return. Shell, skirmish and campaign never use them.

### Observer overlay

Spectators get extra player columns (science points, kills, losses, power surplus in red when short,
army name) and a notification feed for promotions, power and superweapon use, rank 3 and 5, 10k/min
income, GLA power gains, and losing all dozers and command centers. The control bar toggle hides
both.

The `observer` block of `settings.client.json` sets them:

| Key | Default | Meaning |
|---|---|---|
| `notification_font_size` | `10` | Feed font size, 0 to 15 |
| `notification_special_power_usage` | `true` | Announce power use |
| `notification_special_power_purchase` | `true` | Announce promotions |
| `notification_milestone` | `true` | Announce rank, income, power and dozer milestones |
| `stats_font_size` | `7` | Player column font size, 0 to 15 |

### GO keys

Rebindable under **GO** in Options > Hotkeys; `Hotkeys.ini` names them by command.

| Default | Command | Action |
|---|---|---|
| Shift+F10 | `TOGGLE_NETWORK_STATS` | Network stats per connection, cycling off, basic and detailed |
| Shift+F11 | `TAKE_SCREENSHOT_ALT` | JPEG screenshot, a second key beside F12 |
| Shift+F5 | `TOGGLE_BUDDY_OVERLAY` | Open or close the communicator: the in-game panel in a match, the buddy overlay in the menus |
| Insert | `TOGGLE_BUDDY_OVERLAY_ALT` | Same, second key |
| none | `ALT_TOGGLE_COMMUNICATOR` | Same, a spare command |
| Tab | `TOGGLE_COMMUNICATOR` | Same, in the menus only |
| Shift+Insert | `TOGGLE_QUICK_OPTIONS` | Open or close the Quick Options tab of the in-game panel |
| none | `TOGGLE_NETWORK_DETAILS` | Show or hide the detailed network table |
| Ctrl+F9 | `TOGGLE_ALL_INTERFACE` | Hide or show the whole interface |
| Ctrl+Numpad 9 / 3, Ctrl+PgUp / PgDn | `CAMERA_PITCH_STEP_UP` / `_DOWN` and `ALT_` | Pitch the camera by one step |
| Ctrl+Numpad 8 / 2 | `CAMERA_ZOOM_STEP_IN` / `_OUT` | Zoom the camera by one step |
| `` Alt+` `` (hold) | `BEGIN_PING_WHEEL` | [Ping wheel](#ping-wheel) |

Notes:
* GenOnline's own defaults are Insert for Quick Options, Shift+F10 for the network table and Shift+F9 for the interface. Contra moves them, because Insert and Shift+F10 were already GO keys here and Shift+F9 is where the special power keys move the control bar toggle.
* GenOnline's own default for the ping wheel is Caps Lock. Contra moves it, because Caps Lock arms a [reverse move](contraZH-Options.md) here.
* GenOnline's own default for `ALT_TOGGLE_COMMUNICATOR` is F10. Contra leaves the command without a key, because Insert opens the communicator.
* The communicator opens only for a signed in player.

A key only one command can have. When another command already uses a GO default, that command keeps
it, and the Hotkeys screen marks the clash in red. The offline build skips these commands when it
reads a `Hotkeys.ini` the online build wrote, but its own Save writes the file without them, so GO
key changes go back to the defaults.

### Ping wheel

Hold `` Alt+` `` to open a wheel at the cursor, move toward a ping and release either key to send it.
Allies and observers see a marker on the ground with your name.

| Direction | Ping |
|---|---|
| Up | On my way |
| Right | Assist |
| Down | Enemy missing |
| Left | Danger |

* It works on the radar too, when you have one.
* A left click on a ping sends it too, and gives no order to your units.
* Letting go or clicking in the middle of the wheel sends nothing.
* A player can send three pings in nine seconds.
* With the wheel rebound to Caps Lock, Caps Lock goes back to the state it had before the wheel opened. In chat it works as usual.

### Maps with their own files

* A map folder may hold a `map.big` with models, textures and sounds. The game loads it with the map and adds
only files the game does not have yet. It transfers with the map.
* A map can close the ground outside a playable area of any shape. Units and aircraft stay inside it.
* The data pack adds the 12 player maps Defcon 12 v3, Insert Lag Here and Arctic Frost. Defcon 12 v3 replaces Defcon 12.

### Replay analytics

`-headless -replay <file> -exportStats` writes a gzipped JSON match summary next to the replay, and
`-statsUrl <url>` posts it.

Matches you play are recorded too when the game starts with `-exportStats`, or when
`settings.client.json` sets `"stats": { "export": true }`. The summary lands next to the match's replay
when recording stops.

### Lobby rules

The lobby gets a **Rules** tab with Diplomacy, Free Radar, Reveal Map, Coop Buildings, Quick Game,
Military Auto Queue, Dynamic Time and Sell Buildings. The service has no field for them, so the host's client keeps the state,
shows it on everyone's Rules tab through a hidden lobby announcement, and switches each rule on in
the first frames of the match. Only the host can tick them; a host change turns them all off. The
chat commands still work:

* `/diplomacy` lets players change alliances during the match. See
[Diplomacy](contraZH-Maps-and-Setup.md#diplomacy).
* `/freeradar` gives every player radar without a radar source. See
[Free Radar](contraZH-Maps-and-Setup.md#free-radar).
* `/revealmap` reveals the whole map to every player. See
[Reveal Map](contraZH-Maps-and-Setup.md#reveal-map).
* `/coopbuildings` lets allies finish each other's buildings. See
[Allied scaffolds](contraZH-Gameplay-Fixes.md#allied-scaffolds-no-longer-lure-your-builders).
* `/quickgame` lifts the rank requirements on advanced units and structures. See
[Quick Game](contraZH-Maps-and-Setup.md#quick-game).
* `/autoqueue` lets players right click a unit to build it whenever the queue is empty. See
[Military Auto Queue](contraZH-Maps-and-Setup.md#military-auto-queue).
* `/daynight` runs the map through whole days and nights with a moving sun. See
[Dynamic Time](contraZH-Maps-and-Setup.md#dynamic-time).
* `/sellbuildings` lets players sell their buildings. See
[Sell Buildings](contraZH-Maps-and-Setup.md#sell-buildings).

The tab is in the data pack's `GenOnlineGameOptionsMenu.wnd` and `GenOnlineGameOptionsMenu12.wnd` (the 12 slot lobby), written by
`build/add_genonline_rules_tab_wnd.py`, a local script that is not in the repository.

Note: GenOnline's own client never sends a lobby announcement, so the service may refuse it. The host then sees an error line and the other players' Rules tab stays blank, but the rules still apply in the match.

### Random teams

The Team list offers **Random**, and the match start splits those players into even teams. See
[Random teams](contraZH-Maps-and-Setup.md#random-teams).

* The service has no random team. It shows such a player without a team, and the players' clients share the
choice with each other directly.
* When the host presses Start, the host's client draws the teams and each player's client sets its own team on the
service. The countdown begins once the service has them all, usually a moment later.
* If a player leaves or changes something in that moment, the start stops with a chat line and the host
presses Start again.

Note: untested against the live service.

### Allow INI differences

The Create Game popup gets an **Allow INI differences** box. A lobby refuses a player whose INI
files differ from the host's. With the box ticked, this build lets such a player try to join. The
executable must still match.

* The lobby list has no field for the choice, so the lobby's Limit Armies setting carries it. The
online build never limits armies, and the lobby name stays as typed.
* The choice is made when the lobby is created. Edit Game shows the box but locks it, because
unticking could not remove a player who is already inside.
* The game list shows such a lobby as joinable, and its details read **INI files: May differ**
where the Armies line was.
* Generals Online's own lobby views show such a lobby as one with limited armies.
* Different INI files can take the match out of sync.

Note: the Generals Online service also compares the build of each player with the lobby's. If it
compares the INI files too, it still refuses the join with "This game runs a different game
version", and only the service's operators can change that.

### Connection options

Options > Network gets a **Generals Online** group in the online build with one row,
**Chat filter** - Off, Extreme only, Standard or Strict. It hides words in other players' text.

The server and proxy are set on the sign-in window's **Connection** page. Opened from the list of
saved accounts, it shows the proxy only, because the saved accounts can be on different servers. Opened
while signing in, it shows both:

* **Server** and **Server address** - Automatic uses the Generals Online servers, Custom uses your own.
* **Proxy** and **Proxy address** - Automatic follows the Windows proxy settings, Disabled connects
  directly, Custom uses the address.

GenOnline's own Options pages (Gameplay, Controls, Display and the rest) are not used. Contra keeps its tabbed Options screen.

The group is the `PanelOnline` window
of the tabbed `OptionsMenu.wnd`, written by `build/make_tabbed_options.py`, a local
script that is not in the repository. The window is hidden in the layout
and the online build shows it, so the offline build's Network page is unchanged.

### Voice chat

The fork's [voice chat](contraZH-Options.md#voice-chat) works in Generals Online lobbies and matches
between players who run this build.

* Voice travels over the lobby's existing peer connections as channel `0xC7`. Generals Online's
servers carry none of it on a direct connection.
* A pair that Generals Online connects through its relay sends its voice through that relay.
* The official client has no voice chat and drops the channel. A client sends voice only to a
player who answered a hello on the channel, so an official client receives at most five small
hello packets per player.

### Text fields

Every text field in the online build has a movable caret and a selection:

* **Left**, **Right**, **Home** and **End** move the caret. With **Ctrl**, Left and Right jump by word.
* **Shift** with those keys, or a mouse drag, selects text. **Ctrl+A** selects all of it.
* **Delete** and **Backspace** remove the selection or one character. **Ctrl+Backspace** removes a word.
* A click puts the caret under the mouse. Search fields get a clear button at their right end.
* **Ctrl+V** pastes at the caret and replaces the selection.

The offline build keeps the stock field, which types and pastes at the end of the text.

### Menus in v2026.12.3-rc.1

* The lobby docks its panels in columns around a full-width chat. Drag a splitter to resize a column.
* A Filters menu sits beside the game search, and the lists show only the rooms and games of Zero Hour.
* The communicator sorts and searches its conversation list.
* Staff warnings, room rules and report outcomes show in their own dialogs.
* GenOnline's Options screen has six tabs. Contra's own Options screen is unchanged.
* Text, move and resize cursors appear over fields, panels and splitters.
* A modal dialog blocks the mouse for everything behind it except the communicator.
* Check boxes and radio buttons play the click sound.
* A focused text field keeps the keyboard when the selection changes, so typed letters never fire hotkeys.
* Passengers can leave a China Overlord that carries a Battle Bunker.

### Menus in v2026.12.3

* The LAN lobby has the dock and game cards of the online lobby.
* A LAN host removes a player, keeps one out or hands the game over from the player's drop-down. Other players
suggest a map with the map button, and the host takes it with a double click on the chat line.
* Starting cash is a typed amount in the LAN and skirmish setups, rounded to 5000.
* The LAN games, replay and save game lists have a search field and sortable column headers.
* The setup screens show a map's supply and tech icons under its preview.
* The opening Dozer or Worker can be queued on the load screen in online, LAN and skirmish games.
* The custom game list filters by the type of game named in the lobby title.
* In-game chat starts below the latency and frame rate row.
* The camera height limit lifts for a player who surrendered or was defeated in an online match.
* Paused special powers no longer show as almost ready.
* Generals and Zero Hour keep separate logins, and the sign-in permissions survive offline.
* Skirmish and LAN games stay at 8 slots, and the LAN camera height limit stays Contra's own control.

### Changes in v2026.12.5

* A **Send feedback** button in the Esc menu, on the score screens and in the online menus sends a bug report or
suggestion to the Generals Online team, with the build and the match it came from. It shows only while you are signed
in and the service allows it.
* The load screen shows the opening Dozer or Worker queue as a build button.
* The in-game panel has labelled tabs and larger rows.
* A player who quits leaves the match at once instead of holding everyone.
* A map transfer reaches all players at the same time.
* More 60 Hz timing matches retail: pre-attack delays, map scripts, stealth after a hit, missiles, mobs and the push
out of blocked ground.
* Several crashes in the LAN lobby, at sign out and in the Quickmatch menu are fixed.
* Health bars, rank chevrons and the communicator key stay Contra's.

### Changes after v2026.12.6-rc.1

* Units that block each other no longer stand in a traffic jam for good.
* The observer panel and the radar icons refresh on time when the game catches up on skipped frames.
* Smoke trails of hidden units no longer show a first puff in the fog.
* The translated icon in the chat stays on the last line of a wrapped message.
* The score screen and the diplomacy menu no longer leak memory while they stay open.
* Crash logs of the 64-bit game name the place where an error was thrown.
* A saved account stays in the list after a failed connection or a rejected login.
* Your own fields in an online lobby lock as soon as you are ready and stay locked during the start countdown.
* A message box over another window shows in front of it.
* An online or LAN match uses the gameplay fixes the GenOnline service sets for its host. Before, it always used the built-in ones, as skirmish still does.
* Releasing Alt before `` ` `` after a ping no longer opens the Special Powers menu.

## Runtime requirements

See [Requirements](contraZH-Requirements.md) for the files the game folder needs and the
libraries linked into the exe. A normal Contra build needs none of the online files.
