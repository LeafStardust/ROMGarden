# ROMGarden architecture and product decisions

The standard v1.1.0 build compiles melonDS DS 1.4.0 (f394adb) with engine 16f127d using an isolated w64devkit 2.12.1 toolchain. The portable ZIP includes the same source inputs and generated notices. It uses DS mode, JIT, stacked software video and pointer input with networking, microphone capture and SD cards disabled. A missing core fails explicitly. See [distribution review](DISTRIBUTION.md) for the process boundary and source inventory.

The tester confirmed gameplay, fast-forward audio, touch, saving and state loading on the source-built DS core. Large imports exposed a launcher stall. Import now runs the Player probe and verified copy on worker threads while modal progress windows keep the UI responsive. The launcher thread adds the published entry to SQLite using its verified hash. Explicit refresh still scans all games.

For an opt-in local check, set `ROMGARDEN_TEST_DLL` and `ROMGARDEN_TEST_NDS` to absolute paths to the preview core and a local game. Run `player_tests.exe --ds-preview` with SDL dummy video and audio drivers and the software renderer. The test uses a temporary profile, exercises capped 3× playback and reopens native save memory and a serialized state. It does not verify in-game Continue or perceived audio quality.

ROMGarden is a strictly offline Windows library for single-player ROMs. Its first audience is a player who wants Pokémon ROM hacks to feel like standalone PC fangames. The test is simple. Double-click a game, see its own title screen, choose Continue and play with a controller without touching an emulator menu.

The v0.6.0 draft adds managed ROM imports, patching, verified updates and rollback. The README describes the current build. Launch from library cards and tray behaviour remain future work.

The v0.4.0 overlay opens on Saves with F1, the touchpad or an unassigned L3. F12 and R3 capture a screenshot during gameplay. Esc retains exit confirmation. The Player creates local Windows shell links with an absolute ROM path and profile number until managed imports provide stable game IDs. Game-specific sprout icons are generated locally. Native-resolution screenshots exclude the overlay. In v1.1.0 new configurations default to 50% volume and 3× toggle on Space or L3. Saved preferences take precedence. For capped fast-forward, the Player defaults to Keep pitch for audible playback. It aligns overlapping stereo slices before sending the mixed audio to SDL at the native rate. Accelerated uses the SDL frequency ratio directly. Muted and Unlimited skip playback. Keep pitch queues three 20 ms slices on entry for roughly 40 ms of reserve, then emits one slice at a time. The local melonDS preview passed manual 3× gameplay, mouse touch, save, restart and state checks. The tester confirmed that buffering resolved the reported fast-forward crackle.

For v0.2.0, F1, touchpad click and right-stick click open settings. Esc still exits during gameplay until the full overlay is implemented. Start at 70% volume following v0.1.0 playtesting. Store global playback and control preferences in Config/player.json. Each session loads preferences at startup and writes changed settings atomically on resume. Simultaneous edits use the last saved configuration. Per-game overrides and device assignment remain future work.

Direct file launches use a SHA-256 content key under Data. Identical files share a set of nine numbered profiles. Profile 1 keeps the legacy default folder. Each profile owns its lock, profile.json, native save, states and backups. The last launch or switch writes active.json atomically. A switch verifies the destination under lock and restarts the core. The temporary content lookup is for unmanaged files only. Managed imports will use stable game IDs.

v0.3.0 uses one Quick slot and nine manual slots per profile. Each state or native backup combines a JSON header with a binary payload in one atomically written file. The header records a checksum, ROM hash, profile ID, core identity and timestamp. State loads require a matching core name and version. Verified native backups protect existing saves before recovery or loading an older state. Backup retention is manual.

## Scope

In v0.3.0 settings opens on the leftmost Saves tab. A profile switch requires a separate restart confirmation after selecting a destination. Cancel returns to the profile list. Saving or loading a state and restoring a native backup have separate dialogs. Profile names are optional display metadata in profile.json. Renaming uses the selected profile's lock and leaves the numeric ID, active selection and storage paths intact.

- Start with GB, GBC and GBA through mGBA. Accept compatible homebrew, translations, randomized games and other supported ROMs without special categories. Evaluate NDS and 3DS after 1.0.
- No network access at runtime, accounts, telemetry, downloads, cloud sync, trading or multiplayer. Disable networking in supported cores. Applications, cores, artwork and game updates come from local files. GitHub handles development and distribution outside the app.
- Keep the library simple. Offer All Games, Favourites, Recently Played, search, platform filters, grid/list views and local artwork. Leave out completion tracking. Defer tags and custom groups.
- Dark Rising Combined is an independent project. Keep its chapter menus, branding and game logic out of ROMGarden. No standalone packaging tool, executable conversion, creator studio or arbitrary EXE launcher in scope.
- Distribute only authorized code and assets. Keep ROMs, proprietary firmware, saves and user files out of Git, issues and builds. Verify dependency and core licenses before redistribution. Project license remains open.

## Visual direction

The library executable, window and tray share a mint pixel sprout with a gold star. The standalone Player executable uses a cartridge with the same sprout. The checked-in Windows icons can be regenerated with `python assets/icons.py`. Normal builds use the ICO files directly.

In v0.8.0 managed game.json stores optional relative cover and icon filenames. Loose ROMs can use a matching .icon.png and PNG or JPEG cover. As of v1.1.0, grid and list thumbnails use the cover. Running games and new shortcuts use the icon. Each falls back independently to a sprout. The Player resolves local files independently with Windows GDI+ and caches shortcut icons by rendered pixels. Changing artwork leaves existing links and previous image copies intact.

For v0.4.1, keep the 480 × 344 menu layout in logical units. Rasterize the settings panel to its actual output pixels with Windows GDI+ and composite it over the paused frame without stretching. Keep this independent of gameplay scaling and screenshot capture.

The Player briefly shows device-specific settings and exit shortcuts at launch. This optional hint fades out within four seconds and disappears on gameplay input without delaying boot.

**Confirmed • Modern minimalism with subtle retro and Cosmic Garden details.** Keep the interface restrained and let individual games stand out.

**Proposed styling** Let cover art provide most of the colour. Use midnight navy (#10151F), slate (#1B2533), off-white (#F1F5F9) and mint (#85E0B2) for primary actions and focus. Try a small sprout and star as the brand mark. Use quiet typography, simple icons and minimal motion. Reserve pixel art for identity details. Avoid busy scenery, persistent overlays and decorative animation during gameplay.

Make the active choice obvious from across a room with a distinct outline and a shape or text cue. Support controller, mouse and keyboard throughout. Show input prompts appropriate to the device. Test the design with missing artwork, long titles and a small library. Keep normal text contrast at least 4.5 to 1. Preserve the game's own visual identity during play.

Palette, logo, typography, navigation placement, card layout and detailed screen designs remain open.

## Processes and ownership

| Component | Responsibility |
| --- | --- |
| ROMGarden.exe | Qt 6 Quick/QML launcher for library, settings, imports, patching, updates, profiles, shortcuts, tray and session monitoring |
| ROMGarden.Player.exe | Independent SDL3 process per game for video, audio, gameplay input, overlay, core loading, saves and session records |
| Shared C++ code | Configuration, stable IDs, profile locking, paths, backups, recovery and logging. Proposed static library linked into both executables |

Use C++20, CMake and GitHub Actions on Windows x64. The library uses Qt 6.8.3 Quick/QML and the Qt SQLite driver. Keep SDL and Qt out of each other's rendering loops. Organize source under src/launcher, src/player and src/shared with tests, assets, docs and build workflows kept separate.

### Launch and exit

Library removal is reversible. Confirming moves the managed entry or loose ROM into a unique subfolder of Removed on the same volume. Check identity, content and game locks first. Preserve managed save and version history together and leave loose progress in Data.

The v0.7.1 Recycle Bin recognizes the v0.7.0 layout without migration. The launcher enumerates one ROM or managed folder per UUID, rejects reparse points, and rechecks the listed snapshot before restoring or deleting. Restore refuses name and managed ID collisions. Permanent deletion requires explicit confirmation and operates only on enumerated entries. Emptying the bin preflights the selection but filesystem deletion is not transactional.

In v0.7.0, Play resolves the selected catalog ID to the active ROM path. The detached Player checks the managed revision and locks the last selected profile as it does for direct launches. A per-launch Windows event signals the first rendered frame. The library tracks only its own child process handles, stops controller polling while hidden and stores both tray preferences in Config/library.ini. Closing the library releases monitoring handles without terminating games. Reopening the library does not attach to existing games. Explicit Resume, passing IDs across processes and persistent session reconciliation remain proposals.

In v0.5.0 each portable directory has one library window per Windows session. Reopening the launcher restores and focuses that window. Player processes remain independent.

1. Resolve a game ID and profile. Play boots the original title screen by default. Resume explicitly loads a compatible previous state. Allow a configurable preference. Create a default profile on first play and remember the last selection.
2. Pass stable IDs and launch mode to Player. A desktop shortcut invokes Player directly with a game-specific name and icon. Player uses the same settings and saves without needing the launcher open. Moving a portable install may require regenerating shortcuts.
3. Player locks the profile, loads the core and opens a game-named window with its own icon. Signal readiness only after the game loads. Keep the library visible if startup fails.
4. By default hide the launcher to the tray after success, suspend unnecessary rendering and restore it after the last launcher-started game exits. Both behaviours are configurable. Allow manual tray restore. Report crashes. Closing the launcher must leave games running. Shortcut launches should never open the library unexpectedly.
5. Proposed implementation uses local process handles and a readiness signal. Record sessions independently so the launcher can reconcile after a direct launch or restart. No background service required. Allow different profiles concurrently. Prevent simultaneous writes to one profile and block ROM changes while it is running.

### Emulation and presentation

- Load compatible core DLLs dynamically through a narrow ROMGarden interface. Implement Libretro first. RetroArch is not required. Handle video, audio, input, timing, persistence and unsupported capabilities explicitly.
- Share controls across cores. Add platform-specific inputs only when needed. For missing features prefer frontend work, then core extensions, then a dedicated native adapter if justified. Evaluate melonDS DS and Azahar separately, including touch, screen layouts and hardware rendering.
- Windowed and borderless fullscreen at desktop resolution. Preserve aspect ratio, offer integer scaling and remember size, position and monitor with a fallback if disconnected.
- In v0.2.0 the gameplay exit shortcut defaults to Esc or holding L2 for one second. Both are remappable and open the same confirmation as Exit game in settings. The planned full overlay will need to reconcile Esc with existing bindings. Include resume, states, screenshots, controls, settings, restart and exit. Keep core details in advanced settings. Hide emulator chrome and persistent counters.
- Configurable fast-forward with hold and toggle bindings, multiplier, increments, optional unlimited mode and indicator. Offer accelerated, muted or pitch-preserving audio. Prefer pitch preservation only if testing confirms acceptable quality.

### Input and focus

Use SDL3 gamepad mapping and separate gameplay inputs from player hotkeys. Allow remapping, combinations, deadzones, D-pad/stick choices, device assignment per instance and controller navigation in both applications. Support PlayStation, Xbox and Nintendo prompts in ROMGarden UI. ROM text stays as authored.

| DualSense action | Preferred binding |
| --- | --- |
| A / B / X / Y | Cross / Circle / Square / Triangle |
| Movement | D-pad or left stick |
| L / R | L1 / R1 |
| Start / Select | Options / Create |
| Speedup / Overlay | L3 / Touchpad tap (free RT on controllers without a touchpad) |
| Exit Player | Hold touchpad for one second and confirm. L2 is free during gameplay. |
| Library | L2 imports, R3 opens screenshots for the selected game, and holding the touchpad for two seconds exits. |

Offer label and position presets. Verify touchpad availability and provide a fallback. On focus loss ignore keyboard and controller input and clear held actions. Proposed defaults keep gameplay and audio running when unfocused and pause/mute when minimized. Make these configurable. On active controller disconnect pause by default, notify, recognize reconnection and wait for manual resume. Allow keyboard takeover.

## Portable storage

In v0.5.0 the browser scans Library/<folder>/game.json and loose ROMs beside the executables. Manifest IDs survive folder changes. Skip all collisions so a rename cannot reassign favourites. Loose files are a read-only bridge to the standalone Player. They use filename-based favourites and the content-keyed active.json timestamp as a recency estimate. Store favourite IDs atomically in Config/favourites.json. The launcher rebuilds Data/library.db on startup or explicit refresh. A corrupt index is set aside before recovery. Library browsing never starts the Player or updates save data.

Start with a ZIP. Keep Config, Library, Data, Cores, Assets, Logs and Licenses beside the executables. Use relative paths for portability and allow a custom library root. Add an installer later with opt-in Start menu and desktop shortcuts. Leave startup and file associations off by default.

- Managed imports copy files into the library. An optional move must verify the copy before removing the source. Use readable game folders with an ID suffix on collisions. IDs survive renames, file changes and updates.
- JSON is authoritative. Store global settings, controls and hotkeys under Config. Store metadata, active ROM version and history in game.json and playthrough data in each profile.json. Apply global, platform and game overrides. Defer collection overrides.
- SQLite in Data/library.db is a rebuildable search index owned by the launcher. Rebuild from JSON without losing personal metadata. Keep session records with game data for recovery. Write metadata atomically and coordinate updates across processes.
- Each game folder contains Game, Artwork, Screenshots, Backups and Profiles. Each profile has Saves, States and Backups. Copying the game directory and rescanning should preserve progress. Detect duplicate IDs on import and assign new IDs to intentional copies.

### Import, patch and update

For v0.6.0, game.json is the atomic commit point. Each managed Library folder owns a UUID, the active revision UUID, ROM filename, SHA-256, optional cover and backup history. Game/<revision>/ contains the ROM and a private Data/<hash>/ tree using the Player profile layout. Shared Windows handles allow separate profiles and exclude updates during play. The Player verifies the active manifest and rejects inactive versions. Loose files retain their existing content-based storage.

The launcher probes a staged copy using the installed Player and mGBA without gameplay or save writes. IPS, BPS and UPS run locally. Replacements stage a new revision with size-compatible native saves. Backups/<id>/ holds a verified copy of the previous revision, game.json and a checksum inventory. The manifest records the inventory hash. Rollback verifies that snapshot, stages a fresh revision and backs up current progress before publishing. Previous revision folders remain intact. Automatic pruning, backup removal UI, and redirecting old shortcuts are deferred.

- Support file picker, folder scan and drag-and-drop. Detect platform, hash contents, suggest a filename-derived title and allow local artwork and edits. Warn on matching titles or identical content, including renamed files. Always allow an intentional duplicate without overwriting another entry.
- Accept ready-to-play ROMs. Plan local IPS, BPS and UPS patching if practical. Apply to a copy of a user-selected base, verify available checksums and install the result. Preserve the source. Consider xdelta later.
- Update ROM accepts a local replacement. Validate format and platform, show differences and let the player confirm identity. A hash can identify identical files but cannot establish lineage. No online catalogue or similarity engine.
- Before replacement, back up and verify the previous ROM, profile saves, states and associated version metadata. Abort on failure. Stage the new version before switching. Keep IDs, settings, artwork and playtime. Reuse copies of compatible saves. Keep old states tied to their original ROM and core. Offer rollback and manual backup removal. Protect newer progress before restoring.

### Profiles and saves

- Support multiple independent playthroughs per game without duplicating the ROM. Plan create, rename, duplicate, import/export and recoverable deletion. Each profile may store one local group in cheats.json, tied to the ROM hash and profile ID. Only explicit activation applies the group through the core adapter. Never automatically enable codes on startup, restart, profile switch or a ROM change.
- Native in-game saves are primary. Distinguish quick save, named manual states with timestamps and thumbnails, and an optional exit state for Resume. Record ROM hash and core ID/version. Do not silently load incompatible states. Preserve normal saves independently.
- Mandatory backup before ROM updates. Proposed safeguards include backups before core changes or save imports, optional periodic and exit backups and protection before loading older states.
- Track real elapsed playtime, excluding emulator pauses. Fast-forward has no multiplier. Keep session, profile and lifetime game totals without double-counting cloned profiles.

## Version workflow

Every development version gets its own branch, including patches. Use version/vX.Y.Z, starting with version/v0.1.0. Branch from the latest accepted main when work begins. Keep all changes for that version on its branch. Do not develop directly on main or reuse the previous version branch.

Open a pull request to main. Build, test and package a portable Windows artifact on GitHub Actions for playtesting. Record what was tested and remaining limitations. Merge after review and acceptance, then tag the accepted commit vX.Y.Z for release. Never publish user data. The current workflow builds artifacts only. Release automation remains future work.

For v1.0.0 the CMake project version supplies both executable version resources and the portable ZIP name. CPack stages the install separately from local playtest data. The workflow verifies the archive checksum, executable metadata, guide, core and notices before running the extracted applications. A second Windows runner downloads that same archive and exercises it with outbound application traffic blocked. Keep publication separate from these checks.

## Licensing

From v1.1.0 the [launcher](LICENSE.txt) keeps its noncommercial terms. The [Player](PLAYER-LICENSE.txt) uses GPL-3.0-only and builds independently of Qt. The two shared headers carry alternative grants for each executable. The launcher starts a separate process with command-line arguments. Keep emulator calls in the Player. Include the matching Player source and build instructions in portable packages. Third-party source and notice obligations are separate.

## Proposed milestones

| Version | Playtest goal |
| --- | --- |
| v0.1.0 | Start Player directly, load mGBA dynamically and boot GB, GBC and GBA with basic input and audio. Verify ordinary save persistence. |
| v0.2.0 | Configure keyboard, DualSense, audio, display, focus and disconnect behaviour. |
| v0.3.0 | Switch profiles, test isolation and restore backups and states. |
| v0.4.0 | Use the overlay, speedup and direct game shortcuts without opening the library. |
| v0.4.1 | Check settings text and controller icons in windowed and borderless modes. |
| v0.5.0 | Browse the Qt library and rebuild its index. |
| v0.6.0 | Import, patch, update and roll back a game without losing saves. |
| v0.7.0 | Launch from the library and verify tray, exit, failure and multiple-instance behaviour. |
| v0.7.1 | Add a Recycle Bin beside Refresh for existing Removed entries. Show per-game and total storage, restore games, delete individual entries permanently or empty the bin. |
| v0.8.0 | Refine artwork, controller navigation and visual consistency. |
| v0.9.0 | Test compatibility, recovery, offline operation and performance on clean Windows systems. |
| v1.0.0 | Publish a stable portable Windows x64 build. |
| v1.1.0 | Offline Nintendo DS gameplay with the melonDS DS 1.4.0 Libretro core. |
| v1.2.0 | Per-game DS layouts, screen swap, simulated microphone, Action Replay and patch support. |

In v1.2.0 the core and screenshots retain the native stacked frame. SDL draws separate source rectangles and maps mouse input back to the lower screen. Controller coordinates stay in native space. Each game's data directory holds screens.json across profiles and managed updates. The Player uses melonDS's built-in blow simulation and submits each Action Replay group as one program. The library raises the ROM patch limit to 512 MiB only for DS.

The Player routes .nds files to melonDS DS and leaves GB, GBC and GBA on mGBA. It converts stacked DS frames to RGB565. The lower half accepts pointer input. Separate DS settings preserve existing custom controls. Profiles use cartridge-specific save sizes and states carry the core name and version. Earlier SkyEmu states cannot be loaded. DS patching, cheats, DSi, microphone, networking and alternate layouts are outside this milestone.

For v0.7.1, confirm permanent deletion and identify affected saves and backups. Limit deletion to verified removed entries. Preserve imported source files and shared loose-game progress. Never overwrite an entry on restore or purge automatically.

Keep each milestone runnable. Use authorized test fixtures in CI and personal ROMs only in local playtests. Detailed layouts and additional platforms are deferred.
