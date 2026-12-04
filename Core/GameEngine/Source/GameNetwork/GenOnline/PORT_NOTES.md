# GenOnline port notes

This tree holds the GenOnline online stack, the Generals Online team's 2026.11 client, ported into contraZH. It replaces the earlier port of GeneralsOnlineDevelopmentTeam/GameClient that lived in `GeneralsMD/.../GameNetwork/GeneralsOnline/`.

## Provenance

| Item | Value |
|---|---|
| Source | `genOnline` remote (community-outpost/genonline-client), tag `v2026.11.0-rc.3`, commit `d9514e5894` |
| Source's TheSuperHackers base | `967a361d7b` (2026-11-21) |
| First import | branch `release/2026.11`, commit `befb25f5f9`, on TheSuperHackers `998f337e67` |
| Ported on | branch `feat/genonline-port`, from main `96bdf583a6` |
| Pre-port state | tag `backup/main-pre-genonline-port`; its `PORT_NOTES.md` records the old port's decisions |
| Backend | `https://api.generals.online` (`/api/v1`, realtime hub); the old `api.playgenerals.online` is not used |

## Rules

- `RTS_BUILD_GENERALS_ONLINE` (default OFF) gates everything. ON defines `GENONLINE` for every target and pulls the hooks in `GenOnline/cmake/`.
- The OFF build compiles the fork's code unchanged. Every GenOnline change to a file that existed before the port sits in `#if defined(GENONLINE)`, with the fork's lines on the other side.
- GenOnline's own files are imported verbatim: this directory, `Include/GameNetwork/GenOnline/`, `Menus/GenOnline/`, the top-level `GenOnline/` directory, and about 108 other new files under `Core/`. Edits to them are listed below and should stay few.
- On the `GENONLINE` side, code that decides bytes on the network or simulation results follows GenOnline exactly, because the client plays lockstep against official clients. Client-side code keeps the fork's behaviour with GenOnline's change on top.
- GenOnline defines `GENONLINE` unconditionally and guards little: 85% of its changed lines in upstream files were outside any guard. The guards in this tree were added by the port.
- Vanilla `Generals/` is not ported.

## Build

- ON tree: `build/win32-genonline`, configured by `build/genonline-port/configure_on.bat`. It needs the vcpkg toolchain, triplet `x86-windows-static-md` (in `triplets/`), and the overlay ports in `GenOnline/cmake/ports`, which `cmake/config-vcpkg.cmake` adds only when the option is ON.
- `vcpkg.json` holds GenOnline's dependencies in the `genonline` feature and uses GenOnline's baseline, so the vcpkg checkout must be at or past 2026-09-23.
- Configured with `RTS_BUILD_OPTION_MODERN_MEDIA=OFF`: Miles and Bink only, no OpenAL or FFmpeg.
- Configured with `GENONLINE_ENVIRONMENT=test`, so the client uses `https://api-test.generals.online`. Left empty, GenOnline picks the service from the git tag: test for a `vYYYY.MM.N-rc.N` tag, live (`https://api.generals.online`) for anything else, which is what the fork's tags give. `network.environment` in `settings.client.json` overrides both.
- Configured with `RTS_DEBUG_MULTI_INSTANCE=ON`, so a second copy of the game can start for testing a lobby on one PC. Each extra instance keeps its own options, stats, replays and login (`credentials_env_test_Instance02.json`), so it signs in to its own account.
- `.gitattributes` keeps the overlay port patches LF; `git apply` rejects them as CRLF.
- The exe keeps the fork's name (`generalszh`, `generalszh_c` with cheats).
- The build's version and its data pack name come from `GenOnline/cmake/fork-release-tag.txt`, because the fork's history reaches no GenOnline tag. Without it they follow the commit month, and the pack stops matching at the first commit of a new month. A re-sync sets the file to the new tag plus `-fork`, which keeps the build on the dev channel.
- The data pack is not built by CMake: `python GenOnline/tools/pack_genonline_data.py zerohour 2026.11.0 <exe folder> contra`. The last argument overlays `GenOnline/data/contra`, the Contra colour theme, on the Zero Hour files.
- The Contra theme is the `contra` entry of `THEMES` in `GenOnline/tools/genonline_ui_kit.py` plus `GenOnline/data/contra/Data/INI/GOUIColors.ini`. After a palette change run `python GenOnline/tools/genonline_ui_kit.py --theme contra` and repack.
- The overlay's `ZZ_GenOnline_Logo.INI` is empty on purpose. The Zero Hour one redefines `GeneralsLogo` to the retail texture and would override the mod's logo. The Generals Online logo on the first load screen (`GOLoadLogo`) is kept, as its authors ask in `LoadScreen.cpp`.
- The overlay's `Window/Menus/GenOnlineGameOptionsMenu.wnd` is GenOnline's lobby layout plus the mod's Game and Rules tabs. It is generated: after a re-sync run `python build/add_genonline_rules_tab_wnd.py` and repack. The script renames GenOnline's own `PanelGame` frame to `PanelSettingsFrame`, because the tab code uses that name.
- The ON build runs the logic at 60 Hz in every mode and has its own exe CRC, so it cannot share LAN games or replays with the OFF build.

## Re-syncing with GenOnline

Tools and logs are under `build/genonline-port/` (gitignored); `PLAN.md` there has the full record.

The first import stripped and rebuilt every guard (`helpers/strip_tree.py`, `guard_merge.py`). A later sync merges only GenOnline's delta, as `rc2/resync.py` did for rc.2 and `rc3/resync.py` for rc.3:

1. Per engine file, build the guarded form of the old pair (old TheSuperHackers base, old tip) and of the new pair, both from the tip resolved with `GENONLINE` defined, because GenOnline guards its own edits since rc.2. Three-way merge old guarded to new guarded into our file.
2. GenOnline's own files are copied when ours equals the old tip and three-way merged when it carries a fork edit.
3. Resolve conflicts by hand, then `guard_merge.py --check-resolved <path>`: with `GENONLINE` undefined the file must equal its pre-merge content.
4. Regenerate the Contra overlay: `python GenOnline/tools/genonline_ui_kit.py --theme contra`, `python build/add_genonline_rules_tab_wnd.py`, then repack.
5. `Tests/`, `.github/` and `AGENTS.md` are not imported.

## Fork policy

Switches are in `Include/GameNetwork/GenOnline/GenOnlineForkPolicy.h`; CMake options are in `cmake/config-build.cmake`.

| Behaviour | Control | Default |
|---|---|---|
| Download and launch GenOnline's patcher | `GENONLINE_FORK_SELF_UPDATE` | 0 |
| Send machine GUID, MAC, volume serial; list loaded modules | `GENONLINE_FORK_HW_FINGERPRINT` | 0, fields sent empty |
| Ignore Options.ini texture filter and anisotropy | `GENONLINE_FORK_NO_TEXTURE_FILTER_OPTIONS` | 0 |
| Crash reports to GenOnline's server | cache `GENONLINE_SENTRY_DSN` | empty, reporting off |
| VC++ runtime check that can download the redistributable | option `GENONLINE_FORK_VCRUNTIME_CHECK` | OFF |
| GameMath deterministic math | option `RTS_GENERALS_ONLINE_DETERMINISTIC_MATH` | OFF, CPU float math |

- Float math is the CPU's, as in the OFF build: `BaseDefines.h` sets `USE_DETERMINISTIC_MATH` to 0 under `GENONLINE`, and `setFPMode` flushes SSE denormals to zero. GenOnline uses GameMath and keeps denormals, so a match against official clients or another operating system needs `RTS_GENERALS_ONLINE_DETERMINISTIC_MATH=ON`. That build keeps denormals too, and on x86 `USE_SSE_SQRT` stands in for GameMath's sqrt.
- GenOnline's FPS limit, camera heights, camera factors and adaptive quality apply only inside an online match. `GenOnlineForkMatchSettings.{h,cpp}` saves the fork's values at launch and restores them after the match.
- Offline games (campaign, challenge, skirmish, replay, shell map) keep the fork's pacing. `MSG_NEW_GAME` turns the logic time scale on at the game speed, so logic steps at 60 Hz while rendering runs at the Render FPS Limit option. GenOnline's own model steps logic once per drawn frame, which leaves model interpolation nothing to blend and breaks `SET_FPS_LIMIT` scripts; its game speed path (`setGameSpeedFps`, `resetGameSpeed`, `beginGameSpeed`, `endGameSpeed` in `FramePacer`) is removed, so a re-sync must not bring it back. The 4th `MSG_NEW_GAME` argument is a game speed in 30 Hz base frames, so the challenge menu sends `BaseFps`. The catch-up loop runs in online matches only (`GameEngine::getCatchUpFrames`): the animation clock (`FramePacer::getLogicTimeStepMilliseconds`) slows below 60 fps, so offline the logic slows with it, as it did before the port.
- GenOnline's fixed keys are meta commands in `CATEGORY_GO`: `TOGGLE_NETWORK_STATS` (Shift+F10, cycles off, basic, detailed), `TAKE_SCREENSHOT_ALT` (Shift+F11), `TOGGLE_BUDDY_OVERLAY` (Shift+F5), `TOGGLE_BUDDY_OVERLAY_ALT` (Insert).
- The baseline pack `genonline_<game>@<build>.gpk` sits next to the executable, in the game folder. GenOnline expects it in a `data` subfolder.
- Archives mount through the fork's registry with GenOnline's priorities, so the interface style switch rebuilds the same tree. Lookup order: loose files, GenOnline menu layouts, mod archives and game-folder archives, data packs, retail archives.
- The mod's lobby rules (Rules tab, slash commands) live in `GenOnlineForkLobbyRules.{h,cpp}`. The service has no field for them, so the host keeps them per lobby id, shows them to the others through a hidden `[rules] ` announcement, and turns them on in the match with `MSG_ENABLE_LOBBY_RULE` on the first frames.
- Particle and particle system ages count logic base frames (`TheGameLogic->getFrameLegacy()` in `ParticleSys.cpp`), the clock that gates `ParticleSystemManager::update`. GenOnline reads them from `TheGameClient->getFrameLegacy()`, a wall clock, so colour key frames switched after the wrong number of particle steps and fire-to-smoke trails turned blue. That wall clock counter (`getFrameLegacy`, `getFrameLegacyLast`, `HasLegacyFrameAdvanced` and the accumulator in `GameClient::update`) is removed, so a re-sync must not bring it back. When the catch-up loop runs three logic frames in one drawn frame, a base frame passes without a particle step, and `Particle::update` moves its create timestamp forward by the skipped frames, at most to the frame before the current one. System start timestamps stay on the raw logic clock, because nothing reads them.
- Health bars and the icons around them keep the fork's size and place. GenOnline's resolution and camera height scaling (`InGameUI::calcUnitInfoScaleFactor`, `getUnitInfoScaleFactor`, `defaultHealthBoxHeight`), its full-width bar fill and its smaller rank chevrons and pips under the bar are removed from `Drawable.cpp`, `InGameUI`, `Object`, `MainMenu.cpp` and `OptionsMenu.cpp`, so a re-sync must not bring them back. The chevrons and pips keep the retail art: `GenOnline_UnitInfo.tga`, `ZZ_GenOnline_UnitInfo.INI`, their `ArchiveFileSystem.cpp` entries and the unit info atlas of `genonline_ui_kit.py` are removed too. `GENONLINE_UNIT_INFO_*` in `GenOnlineDefines.h` is unused.
- `NvOptimusEnablement` and `AmdPowerXpressRequestHighPerformance` come from `GenOnlineInit.cpp`; `WinMain.cpp` skips `DedicatedGpuExports.h` on the `GENONLINE` side.
- `dx8wrapper.cpp` loads `d3d8.dll` or `d3d9.dll` through the normal DLL search, so a copy in the game folder (DXVK, ReShade) wins over system32. GenOnline loads it from system32 only.
- Voice chat (`GameNetwork/VoiceChat.cpp`, option `RTS_BUILD_OPTION_VOICE_CHAT`) rides the mesh through `GenOnlineForkVoice.{h,cpp}` as channel `0xC7`, sent unreliable and without the feedback envelope. The value is not in `ENetworkChannel`, so a channel GenOnline adds later cannot collide. Official clients drop the channel and log each packet in a match, so audio goes only to a peer that sent a packet on the channel, and each peer gets at most five hello packets. Relayed pairs send voice through GenOnline's relay (user's choice, 2026-12-03). The voice thread never calls the mesh: it queues its packets and `VoiceChat::update` sends them on the main thread.
- The Options screen shows the LAN IP and Online IP boxes as they are (user, 2026-12-03). GenOnline overwrites their text with `***.***.***.***` in `OptionsMenu.cpp`; that block is removed, so a re-sync must not bring it back.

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
| `GenOnlineAuth.cpp`, `GenOnlineRoomsInterface.cpp` | fingerprint switch; Shift+F5 hint text |
| `GenOnlineAuth.cpp` | login file per extra game instance |
| `GenOnlineGame.cpp` | saves the fork's render settings at match launch |
| `GenOnlineSocialInterface.cpp` | Shift+F5 hint text |
| `Menus/GenOnline/GenOnlineGameSetupMenu.cpp` | ten `ForkLobbyRules*` hook calls and the include |
| `Menus/GenOnline/GenOnlineGameSetupMenu.cpp`, `GenOnlinePopupHostGame.cpp` | Limit Armies box hidden and unchecked in both games |
| `Menus/GenOnline/GenOnlineLobbyGameDetails.cpp` | Armies row hidden in both games |
| `Common/AdaptiveQuality.cpp` | acts in an online match only |
| `GenOnline/tools/genonline_ui_kit.py` | `contra` theme entry; no unit info atlas |
| `GenOnline/tools/pack_genonline_data.py` | optional overlay folder argument; `OVERLAY_OMITS` leaves an overlay's mod-owned menus out; docstring names the game folder as the pack's place |
| `Menus/GenOnline/GenOnlineWelcomeMenu.cpp` | `WebBrowser.h` include and the unreachable browser branches removed (TSH #3691 deleted the embedded browser) |
| `NetworkMesh.cpp` | `DispatchControlFrame` hands channel `0xC7` to `GenOnlineForkVoiceReceive`; the include |
| `Menus/GenOnline/GenOnlineGameSetupMenu.cpp` | one `CreateVoiceMuteButton` call per player name box; the include |
| `Menus/GenOnline/GenOnlineOptionsMenu.cpp` | the network defaults button no longer masks the LAN IP box |
| `GenOnline/cmake/version-info.cmake`, `resources/gitinfo/git_watcher.cmake` | read the release tag from `GenOnline/cmake/fork-release-tag.txt` when git reaches no `v` tag |

## Open

- Never run. Sign-in, lobby and match against the live service are untested.
- The client signs in as `genonline_zerohour`, version `2026.11.0`, with the fork's exe CRC and Contra's INI CRC. Whether the service admits it is unknown.
- The service can require anti-cheat per lobby; the built-in one is a stub that reports identifier 0.
- The data pack replaces the mod's shell menus with GenOnline's, except the four in `OVERLAY_OMITS` of `pack_genonline_data.py` (main, options, skirmish and LAN options), which the Contra pack leaves to the mod's BIGs. A mod menu that gains fork controls later joins that list.
- Under `ui.style: "retail"` the map select lists show no names with Contra's layouts: `MapSelectList` puts the name in column 1 or 2, and Contra's lists have 2 and 1 columns.
- Fork features still active on the `GENONLINE` side inside simulation code, each a possible desync against official clients: `TheCommandSequence->update()` in `GameLogic.cpp`, the `countKill` gate and OnKill modules in `Object.cpp`, `aiAttackPosition(self->getPosition())` in `FireWeaponPower.cpp`, the production speed multiplier in `Upgrade.cpp`, and INI-gated changes in `AIGroup.cpp` and `AIStates.cpp`.
- The lobby rules send chat of type `announcement` from the host's client. GenOnline's own client never sends that type, so the service may refuse it. The host then sees an error line, the other players' Rules tab stays blank, and the rules still apply in the match.
- Voice chat was never run. Whether a plugin transport or the relay carries channel `0xC7` is unknown.
- `NETWORK_PROTOCOL_VERSION` is the same in both builds although the ON side disables compressed map transfer.
- Server probe requests still trigger screenshot uploads, and replays and stats upload after online matches.
- Per-region notes from the merge: `build/genonline-port/p3/resolve_*.md`, `p4/fixes.md`, `p5/policy.md`, `p5/archives.md`.
