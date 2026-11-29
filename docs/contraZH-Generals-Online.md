# Generals Online (experimental)

Optional build with the [Generals Online](https://github.com/GeneralsOnlineDevelopmentTeam/GameClient)
online system, the community GameSpy replacement: login, lobbies, matchmaking and stats over REST +
WebSocket, peer to peer over Valve's GameNetworkingSockets (ICE with STUN/TURN).

* Off by default; a normal build compiles all of it out.
* `-DRTS_BUILD_GENERALS_ONLINE=ON` replaces the GameSpy path: Online runs GO's version check and
login, and the WOL screens become GO's. LAN and skirmish are unchanged.

Notes:
* Needs a Generals Online backend; without one login fails and returns to the main menu. Using the
official `playgenerals.online` service with Contra needs coordination with the GO team.
* Upstream crash reporting, anti-cheat and hardware fingerprinting are compiled out.
* Fixed lobby network initialization failing silently and leaving Launch Game unresponsive.
* See `PORT_NOTES.md` beside the GeneralsOnline sources for details and deviations.

## Engine differences in the online build

These apply to the whole executable, skirmish and campaign included.

### 60 Hz simulation

Logic runs at 60 fps, matching the official `gen_online_60hz` client. Speeds, reloads and
millisecond durations are unchanged. Raw-frame code (turret turn rates, death arcs, particle
keyframes, script timers, deploy animations) keeps retail timing via a 30 Hz counter.

* Replays only play back in the same build; 30 Hz and 60 Hz replays are rejected by each other.
* The lowest render frame rate cap is 60.
* `-DRTS_GENERALS_ONLINE_60HZ=OFF` builds a classic 30 Hz online client instead.
* A 30 Hz client only plays with players on the same 30 Hz exe. Lobbies refuse a different exe CRC, so it never meets the official 60 Hz client.

### Float math

The online build uses the CPU's float math with denormals flushed to zero, like the offline build.

* Every player in a match needs the same exe on Windows.
* `-DRTS_GENERALS_ONLINE_DETERMINISTIC_MATH=ON` builds with GameMath instead, for a client that must match other operating systems.

### Frame rate cap during online matches

During an online match the render cap comes from Generals Online's `settings.json`. After the match,
the cap, FPS limit switch and scroll speed return to Contra's values. Shell, skirmish and campaign
never use the GO values.

### Observer overlay

Spectators get extra player columns (science points, kills, losses, power surplus in red when short,
army name) and a notification feed for promotions, power and superweapon use, rank 3 and 5, 10k/min
income, GLA power gains, and losing all dozers and command centers. The control bar toggle hides
both.

`Options.ini` keys, all optional:

| Key | Default | Meaning |
|---|---|---|
| `ObserverNotificationFontSize` | `10` | Feed font size; `0` disables the feed |
| `ObserverNotificationSpecialPowerUsage` | `yes` | Announce power use |
| `ObserverNotificationSpecialPowerPurchase` | `yes` | Announce promotions |
| `ObserverNotificationMilestone` | `yes` | Announce rank, income, power and dozer milestones |

### GO keys

Rebindable under **GO** in Options > Hotkeys; `Hotkeys.ini` names them by command.

| Default | Command | Action |
|---|---|---|
| F10 | `TOGGLE_NETWORK_STATS` | Advanced network stats per connection (latency, peer FPS, quality, rates); red when a link is poor. Shows while the game timer is on |
| F11 | `TAKE_SCREENSHOT_ALT` | JPEG screenshot, a second key beside F12 |
| F5 | `TOGGLE_BUDDY_OVERLAY` | Open or close the buddy overlay |
| Insert | `TOGGLE_BUDDY_OVERLAY_ALT` | Same, second key |

A key only one command can have: when another command already uses a GO default (an F5 control
group in `Hotkeys.ini`, say), that command keeps it, and the Hotkeys screen marks the clash in red.
The offline build skips these commands when it reads a `Hotkeys.ini` the GO build wrote, but its
own Save writes the file without them, so GO key changes go back to the defaults.

### Widescreen layouts and camera

The UI targets 1280x720 instead of 800x600, and max camera height scales with aspect ratio. Window
layouts come from `GeneralsOnlineGameData\` when present. Without it, the control bar and sliders
draw at the wrong scale; with it, the options menu lacks Contra's controls. See `PORT_NOTES.md`.

### Replay analytics

`-headless -replay <file> -exportStats` writes a gzipped JSON match summary next to the replay, and
`-statsUrl <url>` posts it. Only works in headless replay simulation.

### Lobby rules

The lobby gets a **Rules** tab with Diplomacy, Free Radar, Reveal Map, Coop Buildings, Quick Game
and Military Auto Queue. The GO service has no field for them, so the host's client keeps the state, mirrors it to
everyone's Rules tab through a hidden lobby message, and switches each rule on in the first frames
of the match. Only the host can tick them; a host change turns them all off. The chat commands still
work:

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

The tab comes from a loose `GameSpyGameOptionsMenu.wnd` written by `build/add_go_rules_tab_wnd.py`;
without it the lobby shows the Game page alone.

### Connection options

Options > Network gets a **Generals Online** group in the online build:

* **Server** and **Server address** - Automatic uses the Generals Online servers, Custom uses your own.
* **Proxy** and **Proxy address** - Automatic follows the Windows proxy settings, Disabled connects
  directly, Custom uses the address.
* **Chat filter** - Off, Extreme only, Standard or Strict. It hides words in other players' text.

Server and proxy cannot change while signed in or in a match. The group is the `PanelOnline` window
of the tabbed `OptionsMenu.wnd`, written by `build/make_tabbed_options.py`. It is hidden in the
layout and the online build shows it, so the offline build's Network page is unchanged.

## Runtime requirements

An `RTS_BUILD_GENERALS_ONLINE=ON` build needs these DLLs **next to the executable**, or it fails at
startup with "the application was unable to start correctly". The build copies them automatically;
this matters when copying the exe by hand.

| File | Provides |
|---|---|
| `GameNetworkingSockets.dll` | Valve GameNetworkingSockets - the peer to peer transport |
| `libprotobuf.dll` | Protocol Buffers, used by GameNetworkingSockets |
| `abseil_dll.dll` | Abseil, used by Protocol Buffers |
| `libcrypto-3.dll`, `libssl-3.dll` | OpenSSL 3 - TLS for the service and DTLS for peer traffic |
| `libcurl.dll` | HTTP and the WebSocket client |
| `zlib1.dll` | compression, used by libcurl |
| `discord-rpc.dll` | Discord rich presence (optional at runtime, but the import is not) |

* All are 32 bit and must come from one matching set. A mismatched `libprotobuf.dll` and
`abseil_dll.dll` corrupt the heap before `WinMain`; replace them all together.
* Some GO installs ship a **64 bit** `zlib1.dll`, which breaks `libcurl`. Use the 32 bit one.

A normal Contra build needs none of these.
