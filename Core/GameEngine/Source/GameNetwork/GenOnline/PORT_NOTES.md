# GenOnline port notes

This tree holds the GenOnline online stack, the Generals Online team's 2026.12 client, ported into contraZH. It replaces the earlier port of GeneralsOnlineDevelopmentTeam/GameClient that lived in `GeneralsMD/.../GameNetwork/GeneralsOnline/`.

## Provenance

| Item | Value |
|---|---|
| Source | `genOnline` remote (community-outpost/genonline-client), tag `v2026.12.5`, commit `73569f5406`, less the commits listed under the "Not taken from" headings |
| Source's TheSuperHackers base | `967a361d7b` (2026-11-21) |
| First import | branch `release/2026.11`, commit `befb25f5f9`, on TheSuperHackers `998f337e67` |
| Ported on | branch `feat/genonline-port`, from main `96bdf583a6` |
| Pre-port state | tag `backup/main-pre-genonline-port`; its `PORT_NOTES.md` records the old port's decisions |
| Backend | `https://api.generals.online` (`/api/v1`, realtime hub); the old `api.playgenerals.online` is not used |

## Rules

- `RTS_BUILD_GENERALS_ONLINE` (default OFF) gates everything. ON defines `GENONLINE` for every target and pulls the hooks in `GenOnline/cmake/`.
- The 64-bit offline build (`RTS_BUILD_64BIT`) uses the OpenAL and FFmpeg backend without `GENONLINE`. The movie and FFmpeg files therefore guard with `#if defined(GENONLINE) || defined(RTS_HAS_MODERN_MEDIA)`, which a re-sync has to keep.
- The OFF build compiles the fork's code unchanged. Every GenOnline change to a file that existed before the port sits in `#if defined(GENONLINE)`, with the fork's lines on the other side.
- GenOnline's own files are imported verbatim: this directory, `Include/GameNetwork/GenOnline/`, `Menus/GenOnline/`, the top-level `GenOnline/` directory, and about 108 other new files under `Core/`. Edits to them are listed below and should stay few.
- On the `GENONLINE` side, code that decides bytes on the network or simulation results follows GenOnline exactly, because the client plays lockstep against official clients. Client-side code keeps the fork's behaviour with GenOnline's change on top.
- GenOnline defines `GENONLINE` unconditionally and guards little: 85% of its changed lines in upstream files were outside any guard. The guards in this tree were added by the port.
- Vanilla `Generals/` is not ported.

## Build

- ON tree: `build/win32-genonline`, configured by `build/genonline-port/configure_on.bat`. It needs the vcpkg toolchain, triplet `x86-windows-static-md` (in `triplets/`), and the overlay ports in `GenOnline/cmake/ports`, which `cmake/config-vcpkg.cmake` adds only when the option is ON.
- The 64-bit ON trees are `build/win64-genonline` and `build/win64-genonline-nocheats` (`RTS_BUILD_64BIT`, preset `win64`, triplet `x64-windows-static-md`). They always use OpenAL and FFmpeg and build no tools, see `cmake/config-arch.cmake`. Their exe CRC differs from the 32-bit one, which keeps the two out of each other's lobbies. The anti-cheat plugins are 32-bit DLLs and do not load.
- `vcpkg.json` holds GenOnline's dependencies in the `genonline` feature and uses GenOnline's baseline, so the vcpkg checkout must be at or past 2026-09-23.
- The 32-bit trees are configured with `RTS_BUILD_OPTION_MODERN_MEDIA=OFF`: Miles and Bink only, no OpenAL or FFmpeg.
- Configured with `GENONLINE_ENVIRONMENT=test`, so the client uses `https://api-test.generals.online`. Left empty, GenOnline picks the service from the git tag: test for a `vYYYY.MM.N-rc.N` tag, live (`https://api.generals.online`) for anything else, which is what the fork's tags give. `network.environment` in `settings.client.json` overrides both.
- Configured with `RTS_DEBUG_MULTI_INSTANCE=ON`, so a second copy of the game can start for testing a lobby on one PC. Each extra instance keeps its own options, stats, replays and login (`credentials_env_test_Instance02.json`), so it signs in to its own account.
- `.gitattributes` keeps the overlay port patches LF; `git apply` rejects them as CRLF.
- The exe keeps the fork's name (`generalszh`, `generalszh_c` with cheats).
- The build's version and its data pack name come from `GenOnline/cmake/fork-release-tag.txt`, because the fork's history reaches no GenOnline tag. Without it they follow the commit month, and the pack stops matching at the first commit of a new month. A re-sync sets the file to the new tag plus `-fork`, which keeps the build on the dev channel.
- The data pack is not built by CMake: `python GenOnline/tools/pack_genonline_data.py zerohour 2026.12.5 <exe folder> contra`. The last argument overlays `GenOnline/data/contra`, the Contra colour theme, on the Zero Hour files.
- The Contra theme is the `contra` entry of `THEMES` in `GenOnline/tools/genonline_ui_kit.py` plus `GenOnline/data/contra/Data/INI/GOUIColors.ini`. After a palette change run `python GenOnline/tools/genonline_ui_kit.py --theme contra` and repack.
- The overlay's `ZZ_GenOnline_Logo.INI` is empty on purpose. The Zero Hour one redefines `GeneralsLogo` to the retail texture and would override the mod's logo. The Generals Online logo on the first load screen (`GOLoadLogo`) is kept, as its authors ask in `LoadScreen.cpp`.
- The overlay's `Window/Menus/GenOnlineGameOptionsMenu.wnd` and `GenOnlineGameOptionsMenu12.wnd` (the 12 slot lobby) are GenOnline's lobby layouts plus the mod's Game and Rules tabs. They are generated: after a re-sync run `python build/add_genonline_rules_tab_wnd.py` and repack. The script renames GenOnline's own `PanelGame` frame to `PanelSettingsFrame`, because the tab code uses that name.
- The overlay's `Window/Menus/MultiplayerLoadScreen.wnd` and `GameSpyLoadScreen.wnd` are the mod's load screens plus the start markers 9 to 12 GenOnline adds to the retail ones. GenOnline ships both layouts since v2026.12.3, and without the overlay copies the pack would replace the mod's with retail colours. They are generated: when GenOnline or the mod changes one, run `python build/genonline-port/make_contra_loadscreens.py <game folder>` and repack.
- The overlay's `Window/Menus/GenOnlineWelcomeMenu.wnd` is GenOnline's layout with the Custom Match and Quickmatch buttons in each other's place. It is generated: after a re-sync run `python build/genonline-port/make_contra_welcome_wnd.py` and repack.
- The overlay's `Window/Menus/ReplayMenu.wnd` is GenOnline's layout with the fork's replay details panel and Open Folder button (`ReplayDetails.cpp`). It is generated: after a re-sync run `python scripts/make_replay_wnds.py` and repack. The script also writes the offline menu's `resources/replay-menu/ReplayMenu.wnd` from the mod's layout and packs it as `build/replay-menu/!!!!!!!ReplayMenu.big`.
- The ON build runs the logic at 60 Hz in every mode and has its own exe CRC, so it cannot share LAN games or replays with the OFF build.

## Re-syncing with GenOnline

Tools and logs are under `build/genonline-port/` (gitignored); `PLAN.md` there has the full record.

The first import stripped and rebuilt every guard (`helpers/strip_tree.py`, `guard_merge.py`). A later sync merges only GenOnline's delta, as `rc2/resync.py` did for rc.2, `rc3/resync.py` for rc.3, `2026.12.1/resync.py` for v2026.12.1, `2026.12.3-rc.1/resync.py` for v2026.12.3-rc.1, `2026.12.3/resync.py` for v2026.12.3, `2026.12.5/resync.py` for v2026.12.5 and `2026.12.6/resync.py` for GenOnline's `release/2026.12.6` branch:

1. Per engine file, build the guarded form of the old pair (old TheSuperHackers base, old tip) and of the new pair, both from the tip resolved with `GENONLINE` defined, because GenOnline guards its own edits since rc.2. Three-way merge old guarded to new guarded into our file.
2. GenOnline's own files are copied when ours equals the old tip and three-way merged when it carries a fork edit.
3. Resolve conflicts by hand, then `guard_merge.py --check-resolved <path>`: with `GENONLINE` undefined the file must equal its pre-merge content. For a file with many conflicts, `2026.12.1/rebuild.py` merges GenOnline's delta with `GENONLINE` defined and rebuilds the guards against the fork's file.
4. Regenerate the Contra overlay: `python GenOnline/tools/genonline_ui_kit.py --theme contra`, `python build/add_genonline_rules_tab_wnd.py`, `python build/genonline-port/make_contra_welcome_wnd.py`, `python scripts/make_replay_wnds.py`, then repack.
5. `Tests/`, `.github/` and `AGENTS.md` are not imported.

A tag that holds commits the fork leaves out goes through a stack. `2026.12.3-rc.1/stack.py` cherry-picks the wanted commits onto the old tip with `git merge-tree --write-tree --merge-base=<c>^ <tip> <c>` and `git commit-tree`, with no checkout, and `resync.py` takes the stack as its new tip. Its `SKIP` list names the commits left out. The stack is the local branch `genonline-sync/v2026.12.6`; the next re-sync extends it and uses it as the old tip. A pick that conflicts on the stack because of a skipped commit gets a hand-made tree (`2026.12.3/fix_tree.py`, `stack.py --resolved`). Commits picked between tags go the same way.

## Fork policy

Switches are in `Include/GameNetwork/GenOnline/GenOnlineForkPolicy.h`; CMake options are in `cmake/config-build.cmake`.

| Behaviour | Control | Default |
|---|---|---|
| Download and launch GenOnline's patcher | `GENONLINE_FORK_SELF_UPDATE` | 0 |
| Send machine GUID, MAC, volume serial; list loaded modules | `GENONLINE_FORK_HW_FINGERPRINT` | 0, fields sent empty |
| Ignore Options.ini texture filter and anisotropy | `GENONLINE_FORK_NO_TEXTURE_FILTER_OPTIONS` | 0 |
| Quickmatch button of the welcome screen | `GENONLINE_FORK_QUICKMATCH` | 0, button disabled |
| A plugin as the anti-cheat (Easy Anti-Cheat) | `GENONLINE_FORK_PLUGIN_ANTICHEAT` | 0, the built-in one always serves |
| Follow `data.include` and `data.exclude` of the shared `settings.client.json`, which the official launcher writes | `GENONLINE_FORK_LAUNCHER_DATA_LISTS` | 0, `BIGFileSystem::loadMods` mounts only the fork's own pack |
| Crash reports to GenOnline's server | cache `GENONLINE_SENTRY_DSN` | empty, reporting off |
| VC++ runtime check that can download the redistributable | option `GENONLINE_FORK_VCRUNTIME_CHECK` | OFF |
| GameMath deterministic math | option `RTS_GENERALS_ONLINE_DETERMINISTIC_MATH` | OFF, CPU float math |

- Float math is the CPU's, as in the OFF build: `BaseDefines.h` sets `USE_DETERMINISTIC_MATH` to 0 under `GENONLINE`, and `setFPMode` flushes SSE denormals to zero. GenOnline uses GameMath and keeps denormals, so a match against official clients or another operating system needs `RTS_GENERALS_ONLINE_DETERMINISTIC_MATH=ON`. That build keeps denormals too, and on x86 `USE_SSE_SQRT` stands in for GameMath's sqrt.
- GenOnline's FPS limit, camera heights, camera factors and adaptive quality apply only inside an online match. `GenOnlineForkMatchSettings.{h,cpp}` saves the fork's values at launch and restores them after the match. `W3DView::setDefaultView` takes the offline path until the game mode is set, so `GameLogic::tryStartNewGame` applies the lobby's camera height after `applyMaxCameraHeightForGame`; keep `GAME_INTERNET` in that check. `GenOnlineSettings::DetermineCameraMaxHeight` skips a lobby height of 0, and the observer limit in `W3DView::setHeightAboveGround` never goes below the match's own. `contraZH-tests/tools/test_online_camera_height.py` checks all three.
- A camera height is typed and shown as the real height on the player's own screen (user, 2026-12-25): the lobby field, `/maxcameraheight`, the chat notices, the game list and the in-game panel. GenOnline shows its 4:3 height, where 850 plays as 1228 at 16:9. The service, `settings.client.json` and the local API keep the 4:3 height; `GenOnlineForkShownCameraHeight` and `GenOnlineForkLobbyCameraHeight` convert, and `W3DView::setDefaultView` plays the shown height. Edited for it: `GenOnlineGameSetupMenu.cpp`, `GenOnlineInGamePanel.cpp` and `LobbyUtils.cpp`.
- Offline games (campaign, challenge, skirmish, replay, shell map) keep the fork's pacing. `MSG_NEW_GAME` turns the logic time scale on at the game speed, so logic steps at 60 Hz while rendering runs at the Render FPS Limit option. GenOnline's own model steps logic once per drawn frame, which leaves model interpolation nothing to blend and breaks `SET_FPS_LIMIT` scripts; its game speed path (`setGameSpeedFps`, `resetGameSpeed`, `beginGameSpeed`, `endGameSpeed` in `FramePacer`) is removed, so a re-sync must not bring it back. The 4th `MSG_NEW_GAME` argument is a game speed in 30 Hz base frames, so the challenge menu sends `BaseFps`. The catch-up loop runs in online matches only (`GameEngine::getCatchUpFrames`): the animation clock (`FramePacer::getLogicTimeStepMilliseconds`) slows below 60 fps, so offline the logic slows with it, as it did before the port.
- GenOnline's keys are meta commands in `CATEGORY_GO`. The fork's own four stay: `TOGGLE_NETWORK_STATS` (Shift+F10, cycles off, basic, detailed), `TAKE_SCREENSHOT_ALT` (Shift+F11), `TOGGLE_BUDDY_OVERLAY` (Shift+F5), `TOGGLE_BUDDY_OVERLAY_ALT` (Insert). The two buddy keys run GenOnline's communicator handler, which opens the in-game panel in a match and the buddy overlay in the menus. `ALT_TOGGLE_COMMUNICATOR` has no default key (user, 2026-12-08). GenOnline moved it to F10 in v2026.12.5; Insert stays the fork's key. Its earlier default ` is the hotkey of Contra's Special Powers button (`CONTROLBAR:Selectspecialpowers`, `&` in the label), and a meta command on a key takes it before the button hotkeys. A default left without a key also gets `Modifiers = NONE` and `UseableIn = NONE`, because `MetaEventTranslator::onKeyPressed` fires a usable keyless command when a modifier key goes down.
- GenOnline's defaults (`GenOnlineDefaultKeys.h`) are applied in `MetaMap::generateMetaMap` with four changes, because the fork holds those keys: `TOGGLE_QUICK_OPTIONS` is Shift+Insert, not Insert; `TOGGLE_NETWORK_DETAILS` has no default key, not Shift+F10; `TOGGLE_ALL_INTERFACE` is Ctrl+F9, not Shift+F9, where the power keys move the control bar toggle; the ping wheel is `` Alt+` ``, not Caps Lock, which arms a reverse move. `contraZH-tests/tools/test_default_keys.py` fails when two defaults share a key. The Quick Options hint and tooltip say Shift+Insert.
- The baseline pack `genonline_<game>@<build>.gpk` sits next to the executable, in the game folder. GenOnline expects it in a `data` subfolder.
- Archives mount through the fork's registry with GenOnline's priorities, so the interface style switch rebuilds the same tree. Lookup order: loose files, GenOnline menu layouts, mod archives and game-folder archives, data packs, retail archives.
- The mod's lobby rules (Rules tab, slash commands) live in `GenOnlineForkLobbyRules.{h,cpp}`. The service has no field for them, so the host keeps them per lobby id, shows them to the others through a hidden `[rules] ` announcement, and turns them on in the match with `MSG_ENABLE_LOBBY_RULE` on the first frames.
- The host popup's Allow INI differences box lives in `GenOnlineForkIniCheck.{h,cpp}`. The service has no field for it, so the lobby's `vanilla_teams` setting (Limit Armies) carries it, and the lobby name stays as typed. `GenOnlineGame::SyncWithLobby` never sets `oldFactionsOnly` from that setting, so no army is limited. `ForkLobbyBuildDiffers` replaces the exe and INI CRC compare in the join check, in the game list's sort and colour and in the lobby details' version warning, and passes an INI mismatch in a lobby that allows it. The lobby details show INI files where GenOnline shows Armies. The box is made in code under Record Stats, and the popup grows by one row. Edit Game locks the box.
- Health bars and the icons around them keep the fork's size and place. GenOnline's resolution and camera height scaling (`InGameUI::calcUnitInfoScaleFactor`, `getUnitInfoScaleFactor`, `defaultHealthBoxHeight`), its full-width bar fill and its smaller rank chevrons and pips under the bar are removed from `Drawable.cpp`, `InGameUI`, `Object`, `MainMenu.cpp` and `OptionsMenu.cpp`, so a re-sync must not bring them back. The chevrons and pips keep the retail art: `GenOnline_UnitInfo.tga`, `ZZ_GenOnline_UnitInfo.INI`, their `ArchiveFileSystem.cpp` entries and the unit info atlas of `genonline_ui_kit.py` are removed too. `GENONLINE_UNIT_INFO_*` in `GenOnlineDefines.h` is unused. v2026.12.1 reworked the same code (`b7139a4090`, `c2b4b13cf3`); `Drawable.cpp` and `InGameUI.cpp` were left at the fork's version.
- `NvOptimusEnablement` and `AmdPowerXpressRequestHighPerformance` come from `GenOnlineInit.cpp`; `WinMain.cpp` skips `DedicatedGpuExports.h` on the `GENONLINE` side.
- `dx8wrapper.cpp` loads `d3d8.dll` or `d3d9.dll` through the normal DLL search, so a copy in the game folder (DXVK, ReShade) wins over system32. GenOnline loads it from system32 only.
- Voice chat (`GameNetwork/VoiceChat.cpp`, option `RTS_BUILD_OPTION_VOICE_CHAT`) rides the mesh through `GenOnlineForkVoice.{h,cpp}` as channel `0xC7`, sent unreliable and without the feedback envelope. The value is not in `ENetworkChannel`, so a channel GenOnline adds later cannot collide. Official clients drop the channel and log each packet in a match, so audio goes only to a peer that sent a packet on the channel, and each peer gets at most five hello packets. Relayed pairs send voice through GenOnline's relay (user's choice, 2026-12-03). The voice thread never calls the mesh: it queues its packets and `VoiceChat::update` sends them on the main thread.
- The Options screen shows the LAN IP and Online IP boxes as they are (user, 2026-12-03). GenOnline overwrites their text with `***.***.***.***` in `OptionsMenu.cpp`; that block is removed, so a re-sync must not bring it back.
- The Options screen is the fork's tabbed one. GenOnline's own pages (`option*` in `GenOnlineOptionsMenu.cpp`) run only when its layout is loaded, which `optionPagesLoaded` tells by `ButtonTabGameplay`. On the mod's layout the file fills the network section and the chat filter only, and `forkNetworkShowTab` switches the Online and LAN panels that `build/make_tabbed_options.py` writes.
- `ArchiveFileSystem::loadIntoDirectoryTree` logs each archived file only with `ENABLE_FILESYSTEM_LOGGING`, as the OFF build does. GenOnline logs them always, which wrote 44,600 lines and 7 MB to `DebugLogFile.txt` at every launch.
- `MAX_SLOTS` is 12 on the `GENONLINE` side. LAN and skirmish stay at 8 slots, so the mod's 8 row layouts fit. v2026.12.3 hosts 12 slot skirmish and LAN games for an account with the `lobby.twelve_slots` permission; `GenOnlineHostSlotCount` returns 8 here, so a re-sync must keep that body.
- Player colours are the mod's `multiplayer.ini` list, and every game offers all of them (user, 2026-12-11). `GenOnlineColorCount` returns the whole list, where GenOnline keeps an 8 slot game to the first eight. The Contra pack leaves out `ZZ_GenOnline_Colors12.INI`, which recolours eight retail colours by tooltip name and adds colours for 12 slot games (White, Grey, Teal and Brown in v2026.12.1; Magenta, Teal, Brown and Mint in rc.1). Contra's 16 colours cover 12 slots. The service answers `invalid_argument` to a colour index past 11 (seen 2026-12-12), so `GenOnlineForkLobbyColors.{h,cpp}` carries the last four. The service keeps such a slot on random, and the players share the colour over the mesh as channel `0xC8`: every client sends its own pick at once and repeats it once a second, and the host adds the AI players'. At match start `populateRandomOnlineSideAndColor` in `GameLogic.cpp` draws as if those slots were random and swaps the shared colours in afterwards, so a client that missed one shows another colour and stays in sync. A replay of an online match does the same, and `predictLobby` in `LocalApiLive.cpp` mirrors it.
- Random teams (`GenOnlineForkLobbyTeams.{h,cpp}`) work the same way over channel `0xC9`, but every client must play the same teams, so the service's roster decides them. A slot on Random has no team on the service. On Start the host draws the teams with `AssignRandomTeams` and sends them to the players; each client sets its own team and the host sets the AI players'. The host sends `StartGame` once the roster shows every drawn team, because a change during the countdown cancels it. A changed roster or 10 seconds end the start. A client whose ready state the service drops with the team change sends ready again. `StartMatchWhenRosterMatches` then takes every team from the roster, so a missed frame cannot desync the match.

## Picked from main after v2026.12.3-rc.1

Stacked on `genonline-sync/v2026.12.3-rc.1`, so the next re-sync counts them as taken.

- `04244c0407` reverts `d1362f0aa5`. A hijacked Overlord no longer ejects the Battle Bunker's passengers, and `TransportContain.cpp` is the fork's file again.

## Picked from main after release/2026.12.6

Stacked on `genonline-sync/v2026.12.6`, so the next re-sync counts them as taken.

- `c5708de4fd` puts the reason into the AntiCheat plugin error. That dialog needs `GENONLINE_FORK_PLUGIN_ANTICHEAT` 1; with 0 only the log line changes.
- `e861f7b7a2` accepts replays of releases with the same logic generation. The service had no `replay_generations` route on 2026-12-24, and a replay matches only when the table lists the checksums of both builds.
- `b38ca7fd10` with its base `d941bc3bae`, skipped before as a macOS commit. The 64-bit client sends the SHA-256 of its exe to `release_build` before it registers a session, and takes the release's exe checksum only when the service knows that hash. The x86 client sends nothing.

Eight more on 2026-12-31. GenOnline's main carries the release branch again as squashed commits (#262 to #269), so four of them only add their last lines here.

- `8d451c64fb`: a unit that stands still behind another keeps its blocked time, and a unit that squeezes past a crossing unit ignores collisions for a second. It sits beside the fork's `colhold` and exit pass rules in `AIUpdate.cpp`, and takes `getCollisionDirection` for the crossing test, because the fork's units can reverse. Only a unit ahead starts the pass, so traffic alongside no longer lets a unit drive into the one it waits behind.
- `4346647b1b` and `fa68e32bd4` compare the score screen and Block button labels without case, because buttons store them in capitals.
- `6973df93fd` walks the 64-bit stack for the throw site. Its ARM64 branch is left out.
- `8a15f94981`: the half step keeps the size of its burst and emits nothing before the first visibility check. The observer panel and the radar overlay refresh by step, so a skipped logic frame does not skip a refresh.
- `d3b947210a`: the translated chat icon follows the last line of a wrapped message.
- `79bc5f05ff`: each new present result other than `S_OK` goes to the fork's render log through `RENDER_LOG`, because `DX8Wrapper::GenOnline_Log` belongs to the D3D9Ex backend and the fork's render thread reports a result once. Its bottom-up ASLR part stays out.
- `4dc2a64206`: nothing left to take, `GenOnlineAssetWarmer.cpp` already seeks with `_fseeki64`.

On 2027-01-02, the late fixes of four more squashes and one fix that GenOnline had not merged yet. The stack holds the fixes as their single commits, because taking whole squashes would drop release code that main does not have yet.

- `144a5b6284` (#270): saved accounts survive a failed connection and a rejected login, a removed login is revoked, device codes stay out of the log, and the modal window that takes the input is in front (`GameWindowManager.cpp`).
- `a882b7fb4f` (#266): `WindowXlat.cpp` takes ping wheel clicks ahead of the windows, and a modifier no longer hides the release that closes the wheel. The fork does that with `s_pingWheelKey` in `MetaEvent.cpp`: the press that opens the wheel owns its key up to the release, because plain ` opens the Special Powers menu on key up, also when Alt went up first. It undoes Caps Lock only when the wheel is bound to it (`isPingWheelOnCapsLock`).
- `18f3029e86` (#274): the own fields lock at once and for the whole start countdown, and a skirmish layout with fewer slots clears the old start markers. The LAN menu half is left out with the rest of the LAN ready lock.
- `548f142da9` (#276): not taken, `s_isRefreshingControls` already stops the LAN check box from clearing the ready state.
- `293ac23202` (open branch `arctic/feature/rc2-gameplay-rules`): `GameLogic::tryStartNewGame` calls `GenOnlineGameplayFixesRefresh`, without which a match ignored the gameplay fixes the service set for it. Skirmish and Generals Challenge keep the built in ones (`SkirmishGameInfo::getGameplayFixes`), because a save does not hold them. `contraZH-tests\tools\test_genonline_signin.py` fails when a re-sync loses either.

## Not taken from release/2026.12.6

GenOnline's `release/2026.12.6` at `6b27198c02` (untagged; `v2026.12.6-rc.1` is the newest tag) is v2026.12.5 plus 145 commits. 111 are on the stack. Left out: the bottom-up ASLR commit `f546adf5b7` (user's call), 8 bgfx, 17 web build, 3 CI and 5 macOS plugin platform commits. One of those five, `d941bc3bae`, was picked later. `build/genonline-port/2026.12.6/REPORT.md` lists every commit and how each conflict was resolved.

- Terrain block culling and the camera height draw window (`e825540247`, `334dbf9e7a`, `fc601ac01f`). The fork culls terrain per tile with its own lights and seabed, and sizes the draw window from the camera's ground footprint.
- The LAN half of the ready field lock (`088d0c1e7a`). LAN keeps the fork's Unready button.
- The focus cap outside a match (`2e2d67c64f`), by the fork's frame cap policy.

Adapted to the fork's code:

- The emissive scale of `09339d57e4` multiplies the material in `dx8wrapper.cpp` and the GPU skinning constants in `dx8skinning.cpp`; instancing leaves a dimmed mesh to the fixed function path, since its material constants cover a whole batch.
- GenOnline's pathfinder (`c6787c7dc8`, `e76e87a940`, `af34875e93`, `ff94ff392c`) keeps the fork's water level argument, corner-cutting threat check and rubble zone tables on the `GENONLINE` side.
- The string file reader tests `EOF` in both builds (`2b6818a297`), because the fork's reader returns it.

## Not taken from v2026.12.5

v2026.12.5 is v2026.12.3 plus 166 commits. 54 are on the stack, 41 bgfx, macOS, Linux and D3D9Ex commits are on the `SKIP` list, and 70 are TheSuperHackers commits, which reach the fork through its own sync. The last six of those (`b3cc5f8233` to `167ff6ebf7`) wait for the next one. `build/genonline-port/2026.12.5/REPORT.md` lists every commit and how each conflict was resolved.

- The health bar and chevron commits (`a6aef41850`, `a905284709`, `8727b7162e`), by the fork policy.
- The low MHz fix (`2697239a79`). The fork removed that downgrade from Zero Hour.
- The `StackDump.cpp` half of `639f53cb01`. It builds on the `RtlCaptureContext` capture of the 64-bit work; the fork's inline assembly reads its own frame.
- The LAN camera height field lookup of `2b82f2c21d`, as in v2026.12.3.

Adapted to the fork's code:

- `map.big` is a row of `s_mapSideFiles` in `FileTransfer.cpp`. The fork's transfer checks leave out an archive that cannot be sent.
- `preFireCurrentWeaponForFrame` and `preFireWeaponFromFrame` (`af4df20125`) also take a ground position, because the fork's units pre-fire at ground targets.
- `genOnlineRepathTooSoon` (`40cae03c3c`, `e7c69e249b`) decides when a unit asks for a path again; the fork's `queueForPathOrRetry` queues it.
- The communicator hint of `GenOnlineSocialInterface.cpp` names the key of `TOGGLE_BUDDY_OVERLAY_ALT`, the fork's Insert command.
- `GenOnlineWelcomeMenuUpdate` places the feedback button from the leftmost button, because Contra's layout puts Custom Match first.

## Not taken from v2026.12.3

v2026.12.3 is rc.1 plus 44 commits. All 44 are on the stack; `9bd272693c` is the earlier pick `04244c0407` again. Two picks needed a hand-made tree, because the stack lacks the antialiasing commit (`f0ff3b1b3d`, the Antialiasing row of `GenOnlineOptionsMenu.cpp`) and the macOS keychain (`481526c518`, the POSIX includes of `CredentialStore.cpp`).

- 12 slot skirmish and LAN games (`196df523e4`, `f77a24c093`), as the fork policy says. The 12 row layouts ship in the pack and are never opened.
- GenOnline's camera height field in the LAN setup (`7e454f1b5f`). It looks up `LanGameOptionsMenu.wnd:TextEntryMaxCameraHeight`, the fork's own control, and stores the value in a second `m_maxCameraHeight` with a second `CH` key. The fork's field, accessors, `CH` key and LAN control serve both; GenOnline's skirmish field stays in the code and finds no control on the mod's layout.
- The accept toggle inside `LANAPI::RequestAccept` and the UNACCEPT button text (`3ad054925a`). The fork's `RequestAccept( Bool )` and Unready button do the same in both builds.
- The modifier key poll in `InGameUI::update` (`ad8e5e8dc5`). The fork's `WindowXlat.cpp` fix (`17b7701a74`) lets every modifier release reach the game. The commit's other halves are taken: the in-game panel passes modifier keys and the disconnect screen resets force attack.
- The antialiasing mode names and the Detail lock in `OptionsMenu.cpp` (`f0ff3b1b3d`); the fork rewrote both places.

Adapted to the fork's code:

- GenOnline renamed its shell move cursor to `MoveShell` (`00d760a058`), so the fork's `ShellMove` rename is gone and the three cursor files are GenOnline's again.
- `W3DView::setHeightAboveGround` lifts the camera limit for a defeated player (`0145fe0263`) inside the fork's online match test.
- `FramePacer` takes the caught-up frame count of `445cd51b3a` and `41b0a34ef7` without the match limit and game speed members around it.
- The typed starting cash, Limit Armies, Allow Observers, the host's remove, keep out and make host entries, suggest map and the ready boxes of `7e454f1b5f` and `3ad054925a` run in the LAN and skirmish setups beside the fork's rule boxes. Limit Armies and Allow Observers have no control on the mod's layouts.
- Four bugs of those LAN and skirmish tools are fixed here and still in GenOnline's tag, so a re-sync must keep the fork's lines. `populatePlayerMenu` sets `s_isRefreshingControls`, or the host removes every player who joins; v2026.12.5 fixes that with a second flag, `s_fillingPlayerMenu`, which is left out. `LANAPI::MakeHost` sends `GameInfoToAsciiString`, because `GenerateGameOptionsString` is empty once the slots are traded. The `AO` key is written only when observers are off, because a parser that does not know a key rejects the whole string. Start applies a typed starting cash.
- GenOnline's lobby layouts lost the frame around the settings column, which `build/add_genonline_rules_tab_wnd.py` cloned for the Game and Rules pages. The script now carries that frame itself (`FRAME`).

## Not taken from v2026.12.3-rc.1

rc.1 is `main` at `b5d984dfc5` plus 23 UI commits. Of its 122 commits past v2026.12.1 the port holds 53.

- Left out, as `SKIP` in `stack.py` lists: the Renderer routing refactors (`6339d8a78b` to `e35c2c046c`), the bgfx backend, SDL3, the macOS and Linux build, the D3D9Ex brightness shader (`efa633f8db`) and antialiasing (`1a29fbac4e`), and the `StdLocalFileSystem.cpp` half of `9b1dd53e2e`.
- The health bar outline, the bomb icon size and the larger rank chevrons of `1f48754cf0` in `Drawable.cpp`, because unit info stays the fork's. Its hotkey fix in `ControlBar.cpp` is taken.
- `AIGroup.cpp` has no stealth mood delay in the group move the fork rewrote, so the base frame random delay of `6a7bd3edc3` lands only in the second place.

Adapted to the fork's code:

- `FramePacer::isFastForwardActive` asks the fork's `isFastForwardAvailable`, so fast forward steps the animations the same way wherever the fork allows it. `W3DDisplay.cpp` keeps that test with GenOnline's once a second render.
- `Drawable::applyPhysicsXform` steps once per base frame as GenOnline does and blends with the fork's drawn progress (`m_drawnProgress`), not `getLogicFramePhase`.
- The base frame rates of `6a7bd3edc3` sit inside the fork's code in `W3DModelDraw.cpp` (two-pass recoil), `W3DTankTruckDraw.cpp` and `W3DTruckDraw.cpp` (over-water test), `W3DWater.cpp` (animation rate limiter), `PhysicsUpdate.cpp` (`getExtraFriction`) and `StealthDetectorUpdate.cpp` (upgrade test).
- The `contra` theme of `genonline_ui_kit.py` maps the kit's redrawn blues. The four roles new in rc.1 (edge core, pressed edge, disabled core, scroll arrow) take golds picked for the port.
- The fork's Ctrl+V paste stays in `GadgetTextEntry.cpp`. GenOnline has no paste, and its Ctrl filter ignores every Ctrl key but the caret keys and A, so the paste test runs ahead of that filter. On the `GENONLINE` side `pasteClipboardIntoEntry` inserts through `GenOnlineTextEntryInsertChar`, at the caret and over a selection.
- `handleJoinAccept`'s protocol mismatch leave message copies the player name with `lanWideStrCopy` on the `GENONLINE` side, because the LAN name fields are `UnsignedShort` there.

## Not taken from v2026.12.1

- The D3D9Ex backend and the vendored d3d8to9 (`21294fa170`, `9ed3a2bc1e`, `eff623d50e`): `dx8wrapper`, `textureloader.cpp`, `Win32GameEngine.cpp`, `Win32Mouse.cpp` and `GenOnline/cmake/core-ww3d2.cmake` stay the fork's, and `GenOnline/thirdparty/d3d8to9`, `genonline-d3d8to9.cmake`, its license, its notice and `GenOnline/docs/render-backend.md` are not imported (user, 2026-12-08). The `render.backend`, `render.fullscreen_mode` and vsync fields of `GenOnlineSettings` are read and saved but nothing uses them. Its removed-device quit is rewritten on the fork's renderer for both builds: `DX8Wrapper::Is_Device_Removed` is set on `D3DERR_DEVICEREMOVED` and `W3DDisplay::draw` shows a message and quits, while `D3DERR_DEVICEHUNG` keeps the fork's reset.
- `IMAGE_STATUS_SAMPLE_EDGES` in `Image.h` and its use in `W3DDisplay.cpp`.
- The kit health bars and unit info (`b7139a4090`, `c2b4b13cf3`), as above.
- GenOnline's rebuilt Options menu (`5ffa2dbb43`, `868d47eb1d`) in `OptionsMenu.cpp`: the resolution list's item data, the text scale rebuild, the detail combo and slider hooks. Only the new hook signatures are taken.
- The Quick Options key on Insert (`6aae717e31`), as above.
- The user data folder name from INI (`UserDataLeafName`, `GlobalData::BuildUserDataPath`) and the `Display_Windowed` startup override. The folder stays the registry's, with `-userDataLeaf`.
- The button count clamp in `ControlBar.cpp`, the `GameWindowTransitions.cpp` style check, the wall clock frame counter in `GameClient.cpp`.
- ICU: `cmake/icu.cmake`, `Dependencies/ICU` and the `deps_icu` link serve both builds since the TheSuperHackers sync of 2026-12-14. `WWLib/utf8.cpp` and `utf8.h` are gone.
- GenOnline dropped its Retail interface style (`isNotGenOnlineInterfaceFile`, `usesRetailInterface`), so those are gone on the `GENONLINE` side too.

## Not taken from rc.2

- GenOnline's frame pacing: its game speed path, `setMatchFramesPerSecondLimit`, `keepPlayerFramesPerSecondLimit` and `keepPlayerLogicTimeScale` in `FramePacer`. The fork's pacing and `GenOnlineForkMatchSettings` stay.
- TheSuperHackers' texture atlas particle batching in `W3DParticleSys`, `pointgr` and `textureatlas`, and `Same_Render_State` batching in `sortingrenderer.cpp`. The fork has its own versions.
- On the `GENONLINE` side the pathfinder's open list order, cell pool size, `costToGoal` heuristic and `processHierarchicalCell` are GenOnline's; the fork's versions run in the OFF build.
- Per-region notes: `build/genonline-port/rc2/resolve_*.md`.

## Imported files edited

| File | Edit |
|---|---|
| `GenOnlineDefines.h` | includes `GenOnlineForkPolicy.h`; texture filter switch |
| `GenOnlineMainMenuUtils.cpp` | self-update switch; with it off the "Update Required" stop is skipped and sign-in goes on |
| `GenOnlineInit.cpp` | screenshot capture reads the frame through `DX8Wrapper`'s surface helpers, which also serve D3D9 |
| `GenOnlineInit.cpp` | a 64-bit build loads `steam_api64.dll` |
| `DiscordRichPresence.cpp`, `GenOnline/cmake/zerohour-main.cmake` | a 64-bit build ships and loads `discord-rpc_x64.dll`, which vcpkg builds |
| `Common/ExceptionDetails.cpp` | the stack limits are read only where the 32-bit frame walk uses them |
| `GenOnlineAuth.cpp`, `GenOnlineRoomsInterface.cpp` | fingerprint switch |
| `GenOnlineReleaseBuild.cpp` | a service that answers 404 for this exe is not asked again until the game restarts |
| `GenOnlineReplayGenerations.{h,cpp}` | a failed download of the table is tried again at the next session registration |
| `GenOnlineAuth.cpp` | login file per extra game instance |
| `GenOnlineGame.cpp` | saves the fork's render settings at match launch; the match hint names Shift+Insert |
| `GenOnlineSocialInterface.cpp` | the communicator hint names Tab and Insert |
| `Menus/GenOnline/GenOnlineGameSetupMenu.cpp` | ten `ForkLobbyRules*` hook calls and the include |
| `Menus/GenOnline/GenOnlineGameSetupMenu.cpp`, `GenOnlinePopupHostGame.cpp` | Limit Armies box hidden and unchecked in both games |
| `Menus/GenOnline/GenOnlinePopupHostGame.cpp` | `ForkIniCheckPopupInit` and `ForkIniCheckPopupLock` calls, the include, and a new lobby's `limitArmies` reads the Allow INI differences box in place of the saved army limit |
| `Menus/GenOnline/GenOnlineLobbyMenu.cpp` | `JoinListedLobby` tests `ForkLobbyBuildDiffers`, and its `iniMismatch` is false when the lobby allows INI differences; the include |
| `GenOnlineGame.cpp` | `SyncWithLobby` sets `oldFactionsOnly` to FALSE whatever `vanilla_teams` says |
| `GenOnlineGame.cpp` | `GenOnlineReadyFieldLockMs` returns -1 for a LAN game, so LAN keeps the Unready button |
| `Common/LocalApiLive.cpp` | the lobby message always reports `vanilla_teams` as false |
| `GenOnlineGame.cpp` | `UpdateSlotsFromCurrentLobby` takes a slot's colour from `ForkLobbyColorOf`; the include |
| `Menus/GenOnline/GenOnlineGameSetupMenu.cpp` | both colour updates send what `ForkLobbyColorPick` returns, and the menu update calls `ForkLobbyColorsUpdate`; the include |
| `Common/LocalApiLive.cpp` | `predictLobby` holds the shared colours out of the random draw; the include |
| `GenOnlineGame.cpp` | `UpdateSlotsFromCurrentLobby` takes a slot's team from `ForkLobbyTeamOf`; the include |
| `Menus/GenOnline/GenOnlineGameSetupMenu.cpp` | both team updates send what `ForkLobbyTeamPick` returns, the team lists offer Random, both start requests wait for `ForkLobbyTeamsHoldStart`, the menu update calls `ForkLobbyTeamsUpdate`, and the launch calls `ForkLobbyTeamsApply`; the include |
| `Common/LocalApiLive.cpp` | `predictLobby` draws the random teams, and gives no start positions for an online lobby that has some |
| `Common/LocalApiLobby.cpp`, `Common/LocalApi.proto`, `GenOnline/docs/local-api.md` | `changeTeam` takes -2 for Random, and the team fields document it |
| `GenOnlineLobbyInterface.{h,cpp}` | `UpdateCurrentLobby_AITeams` sets the drawn teams of all AI slots in one `UpdateSlots` request |
| `Common/AdaptiveQuality.cpp` | acts in an online match only; the logic capacity measure divides by `GameEngine::getCatchUpFrames`, so a LAN game, which runs no catch-up frames, reports its real capacity |
| `GenOnline/cmake/ports/ffmpeg`, `GenOnline/cmake/ports/genonline-plugin-sdk` | the ports also build for x64 |
| `OpenALAudioManager.{h,cpp}` | `notifyOfAudioCompletion` takes the fork's `isEarlyStop`; `AC_STOPEARLY` sounds jump to their decay; `processRequestList` calls `trimAudioRequests` |
| `OpenALPcmStream.cpp` | a cached stream holds at most 256 queued clips and allocates its sample ring on first use, which makes starting a sound effect cheaper |
| `GenOnline/tools/genonline_ui_kit.py` | `contra` theme entry; no unit info atlas |
| `GenOnline/tools/pack_genonline_data.py` | optional overlay folder argument; `OVERLAY_OMITS` leaves an overlay's mod-owned menus and images and GenOnline's colour file out; docstring names the game folder as the pack's place |
| `GenOnlineSlots.cpp` | `GenOnlineColorCount` returns every colour in any game, which leaves `NarrowColorCount` unused; `GenOnlineHostSlotCount` returns 8 |
| `Menus/GenOnline/GenOnlineWelcomeMenu.cpp` | `WebBrowser.h` include and the unreachable browser branches removed (TSH #3691 deleted the embedded browser); with `GENONLINE_FORK_QUICKMATCH` 0 the Quickmatch button stays disabled |
| `Provider/GenOnlinePluginHost.cpp` | with `GENONLINE_FORK_PLUGIN_ANTICHEAT` 0 `LoadPlugin` clears the anticheat role of every plugin, because the official launcher lists `genonline_eos` in the shared `settings.client.json` and Easy Anti-Cheat never runs beside Contra's exe; a transport role still loads; the include |
| `NetworkMesh.cpp` | `DispatchControlFrame` hands channel `0xC7` to `GenOnlineForkVoiceReceive`; channel `0xC8` goes to `ForkLobbyColorsReceive` and `0xC9` to `ForkLobbyTeamsReceive`; the includes |
| `Menus/GenOnline/GenOnlineGameSetupMenu.cpp` | one `CreateVoiceMuteButton` call per player name box; the include |
| `Menus/GenOnline/GenOnlineOptionsMenu.cpp` | the network defaults button no longer masks the LAN IP box; `optionPagesLoaded` gates and the Online and LAN tab code (`forkNetwork*`); no `keepPlayerFramesPerSecondLimit` call; the combo gate returns FALSE while the pages are not loaded, since the server and proxy code moved to the sign-in dialog |
| `Menus/GenOnline/GenOnlineInGamePanel.cpp` | the Options tooltip names Shift+Insert; the panel also ends above the fork's radar mode button, and starts right of the powers bar when `SwapHudSides` puts that at the left; `clamp` became `std::clamp` or `clampLowFirst` with TheSuperHackers#3771 |
| `GenOnline/docs/local-api.md`, `Dependencies/ICU/README.md` | say that the Java client library and the ICU tests are not in this repository |
| `GenOnline/cmake/third-party-notices.cmake` | no d3d8to9 notice, no MD5 notice since `WWLib/md5.cpp` is gone |
| `GenOnline/cmake/version-info.cmake`, `resources/gitinfo/git_watcher.cmake` | read the release tag from `GenOnline/cmake/fork-release-tag.txt` when git reaches no `v` tag |
| `GenOnlineMapArchive.cpp` | calls the fork's `FileSystem::clearExistenceCache`; GenOnline's `clearFileExistCache` was the same function |
| `GenOnlineFeedback.h` | `FactionOfSide` also takes `USA`, the base side of Contra's American armies |
| `ServiceConnectionPolicy.cpp` | `AutoProxy` looks up the Windows 8+ proxy resolver functions at run time and falls back to `WinHttpGetProxyForUrl`, so the exe starts on Windows 7 |
| `GameClient/MapCacheJson.cpp` | `roundPosition` writes a NaN or infinite coordinate as 0, because nlohmann writes it as `null` and the reader then drops `mapcache.json` and re-parses every user map on each launch |
| `GenOnlineLobbyInterface.{h,cpp}`, `GenOnlineStatsInterface.{h,cpp}`, `GenOnlineGame.cpp` | the lobby header no longer includes `Common/Player.h`, so a change to `Player.h` or `Object.h` rebuilds fewer GenOnline files; the stats header declares `ScoreKeeper`, and the sources include what they use |

## Open

- Never run. Sign-in, lobby and match against the live service are untested.
- Random teams: if the log says "The drawn team kept the ready state", the service keeps it and `restoreReady`, `s_readyTeam` and `READY_WAIT_MS` in `GenOnlineForkLobbyTeams.cpp` can go.
- The client signs in as `genonline_zerohour`, version `2026.12.5`, with the fork's exe CRC and Contra's INI CRC. Whether the service admits it is unknown.
- The service can require anti-cheat per lobby; the built-in one is a stub that reports identifier 0. No plugin can be the anti-cheat, so lobbies that require Easy Anti-Cheat stay closed.
- The data pack replaces the mod's shell menus with GenOnline's, except the four in `OVERLAY_OMITS` of `pack_genonline_data.py` (main, options, skirmish and LAN options), which the Contra pack leaves to the mod's BIGs. A mod menu that gains fork controls later joins that list.
- `OVERLAY_OMITS` also leaves out `ZZ_GenOnline_MainMenuRuler.INI` and its texture, the wide blue ruler v2026.12.1 puts behind every Zero Hour menu, so the mod's `MainMenuRuler` stays (user, 2026-12-08). GenOnline's Zero Hour layouts are framed on the wide ruler's box (30, 41, 770, 560); the mod's ruler draws its line at 41 and 759, so GenOnline's screens reach 11 units past it on each side.
- On the `GENONLINE` side `BIGFileSystem.cpp` finds the Generals folder with `GenOnlineGameFolder::FindGeneralsFolderForZeroHour`, which wants `INI.big`, `Textures.big`, `W3D.big`, `Terrain.big` and `Maps.big` there and no Zero Hour archives. Not checked against a Contra install.
- v2026.12.1 was built but never run: the in-game panel, the 12 slot lobby with the Rules tab, and the key changes are untested.
- v2026.12.3-rc.1 was built but never run: the docked lobby, the Filters menu, the moderation dialogs, the kit cursors and the 60 Hz timing fixes are untested. The Rules tab script ran on the regenerated lobby layouts without a look at the result.
- v2026.12.3 was built but never run: the LAN lobby dock, the host tools and typed starting cash of the LAN and skirmish setups on the mod's layouts, the load screen build queue, the list search and sort, the map icons and the Rules tab on the frameless lobby layouts are untested.
- v2026.12.5 was built but never run: the ping wheel, the feedback screen, `map.big` transfers, the playable area and the converted 60 Hz timings are untested.
- rc.1 restyles the column headings of the skirmish setup (`GenOnlineMakeKitSectionLabel` in `SkirmishGameOptionsMenu.cpp`) and blocks the mouse behind modal dialogs. Both also act on the mod's own menus.
- Fork features still active on the `GENONLINE` side inside simulation code, each a possible desync against official clients: `TheCommandSequence->update()` in `GameLogic.cpp`, the `countKill` gate and OnKill modules in `Object.cpp`, `aiAttackPosition(self->getPosition())` in `FireWeaponPower.cpp`, the production speed multiplier in `Upgrade.cpp`, and INI-gated changes in `AIGroup.cpp` and `AIStates.cpp`.
- The lobby rules send chat of type `announcement` from the host's client. GenOnline's own client never sends that type, so the service may refuse it. The host then sees an error line, the other players' Rules tab stays blank, and the rules still apply in the match.
- Allow INI differences was never run. The service lets only sessions of the same build into a lobby and takes the INI CRC at sign-in, so it may answer `lobby.build_mismatch` whatever the setting says. Whether the service itself acts on `vanilla_teams`, such as refusing a general's army in a slot, is unknown too.
- Voice chat was never run. Whether a plugin transport or the relay carries channel `0xC7` is unknown.
- `NETWORK_PROTOCOL_VERSION` differs between the two builds, because it includes `MAX_PACKET_SIZE` (1098 ON, 1094 OFF). LAN players of the two builds cannot share a game.
- Server probe requests still trigger screenshot uploads, and replays and stats upload after online matches.
- Per-region notes from the merge: `build/genonline-port/p3/resolve_*.md`, `p4/fixes.md`, `p5/policy.md`, `p5/archives.md`.
