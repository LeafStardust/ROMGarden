# ROMGarden

ROMGarden is an offline, single-player Windows x64 app for GB, GBC, GBA and Nintendo DS games. The Qt library manages games, patches, backups and the Recycle Bin. The independent SDL3 Player uses mGBA and melonDS DS. See the [architecture and roadmap](ARCHITECTURE.md).

## Nintendo DS preview

The v1.2.0 development build expands Nintendo DS support through melonDS DS 1.4.0. For the last published build, use the [v1.1.0 release](https://github.com/LeafStardust/ROMGarden/releases/tag/v1.1.0).

The standard build includes `Cores/melondsds_libretro.dll`. No preview flag is needed. If you used the earlier SkyEmu prototype, keep that folder intact. Its states are incompatible and native save sizes may differ. Use a separate copy for testing and verify Continue before relying on a new profile.

Import a local uncompressed **.nds** file, place it beside the executables, or open it directly with the Player. Choose **NDS** in the platform filter. Both 256×192 screens appear vertically by default. Click and drag on the lower screen, or use the right stick to aim and L2 to touch. Leave L2 unassigned to other actions to use the stylus. DS X and Y default to C and V on the keyboard or Triangle and Square on DualSense. Remap them under Keyboard or Gamepad. The DS Player uses **Config/player-nds.json** to keep your existing bindings intact.

In Settings, move one tab right from Saves and scroll to **DS layout**. Choose Vertical (default), Horizontal, Hybrid 2:1, Hybrid 3:1 or Single. Adjust the gap from 0 to 32 pixels in steps of four. **Swap screens** or **F2** exchanges the screens, including which one is visible in Single. The touch area follows the original lower screen and turns off when hidden. Each game remembers these choices across profiles. Screenshots keep both native screens stacked.

Hold **F3** to simulate blowing into the DS microphone. The Player never opens a real microphone. Existing key bindings take priority over F2 and F3. Under **Saves → Cheat codes**, enter Action Replay lines of 16 hex digits each, separated by newlines or `+`. They run together as one group when enabled for the session. Back up first. Actual code effects and microphone reactions need game-specific testing.

The core uses replacement BIOS code and cartridge-specific save sizes. Save in-game before closing. DS games accept IPS, BPS and UPS patches through the library. IPS has a 24-bit offset limit. DSi and multiplayer remain unavailable. Compatibility and fast-forward performance vary by game and computer.

## Try the v1.2.0 candidate

Download **ROMGarden-Windows-x64** from a successful [Windows workflow](https://github.com/LeafStardust/ROMGarden/actions/workflows/windows.yml) on `version/v1.2.0`. Extract the Actions download to find **ROMGarden-v1.2.0-Windows-x64.zip** and its SHA-256 file. Extract that inner ZIP to a writable folder and open **ROMGarden.exe**. Supply your own games.

The launcher requires the [Microsoft Visual C++ v14 x64 Redistributable](https://learn.microsoft.com/en-us/cpp/windows/latest-supported-vc-redist). If Windows reports a missing MSVCP140 or VCRUNTIME140 DLL, install the [official x64 package](https://aka.ms/vc14/vc_redist.x64.exe) once. ROMGarden itself runs offline. Keep the license and source folders with the download.

To check the download, run `Get-FileHash .\ROMGarden-v1.2.0-Windows-x64.zip -Algorithm SHA256` in PowerShell and compare the hash with the adjacent checksum file. Both executables show the version in Windows Properties under Details.

For an upgrade, close both apps and back up the entire old folder. Extract the candidate over a copy of that folder. Verify your library, profiles and in-game saves before relying on the new copy. Keep the original folder for rollback. See [Quick start](QUICKSTART.txt).

## Browse the library

Open **ROMGarden.exe** in the extracted folder. Opening it again restores and focuses the existing library window for that folder. The browser finds loose GB, GBC, GBA and NDS files beside it. Use **Refresh library** after adding or moving files. This rescans the local files and rebuilds the search database. For a cover, place a matching PNG or JPEG beside the ROM, such as `Orchard.png` beside `Orchard.gba`. The sprout appears when artwork is missing or unreadable. Use the adjacent grid and list icons to change views. The browser reads files locally without moving ROMs or changing saves. Click a card for details or its star to toggle a favourite. Choose **Play** to start a separate Player with the last selected profile. With a game highlighted, press Enter or Cross twice to open details and choose Play.

| Library action | Keyboard | DualSense |
| --- | --- | --- |
| Navigate and inspect | Arrows, Enter, Esc | D-pad or left stick, Cross, Circle |
| All games, Favourites, Recently played | Q / E | L1 / R1 |
| Favourite, grid/list | F, V | Create, Triangle |
| Previous / next platform | Page Up / Page Down | Square, then D-pad and Cross |
| Open platform dropdown, refresh | P, F5 | Square, Options |
| Import | I | L2 |
| Selected game screenshots | S | R3 |
| Open Recycle Bin | B | L3 |
| Exit library | Alt+F4 | Hold the touchpad (RT without a touchpad) for two seconds until the ring fills. Release early to cancel. |
| Search titles | / then type, Enter to finish | Use a keyboard |

Hold the D-pad or left stick to scroll. Direction changes take effect without returning the stick to centre. Release held inputs after switching back to the library. Refresh keeps the selected game when it is still listed.

## Playing from the library

Use the camera button beside **Import** to open the selected game's Screenshots folder. The first click creates the folder if necessary.

Look for the sprout and gold star on **ROMGarden.exe** and in the tray. **ROMGarden.Player.exe** has a cartridge icon. Running games and new desktop shortcuts use the custom game icon or a coloured sprout based on the ROM.

Once the first frame arrives, the library hides to the Windows notification area. Click its tray icon or open ROMGarden.exe again to bring it back. You can then start another game. The library returns automatically after the last game it started closes. Games opened directly or through desktop shortcuts run independently.

Right-click the tray icon to change **Hide library when playing** or **Restore after last game**. These choices are saved in Config/library.ini. When the tray is unavailable the library stays visible. Close the library window or choose **Exit library** to leave games running without automatic return.

Play boots normally. Use the Player menu to change profiles or load a state. Opening an in-use profile is blocked. If a game fails to start, check the Player error and refresh the library after correcting missing files.

## Remove a game from the library

Close the game. Open its card, choose **Remove from library**, then **Move to Removed**. Cancel is selected first. Each removal gets a separate folder under **Removed** beside ROMGarden.exe. This frees no disk space.

- For a managed game the entire game folder moves, including saves, states and backups. Its original import source stays in place. Restore the folder containing game.json to **Library**.
- For a loose game the ROM itself moves. Progress stays in **Data**. Restore the ROM beside ROMGarden.exe.

## Recycle Bin

Choose the bin beside **Refresh library**, press B or click the left stick (L3). The bin includes games removed with v0.7.0. It shows each entry's file sizes and their total. The short code on each row identifies its subfolder in Removed. Use up/down to choose a game and left/right to select an action. Enter or Cross activates it. Esc or Circle goes back.

- **Restore** returns the entry to its original path and refreshes the library. A conflicting filename or managed game ID blocks restoration. Shortcuts need their original paths to work.
- **Delete permanently** erases one selected entry. For a loose ROM, shared progress stays in Data. For a managed game, all versions, artwork, saves, states and backups in its folder are deleted. Its external import source stays untouched.
- **Empty bin** deletes all listed entries. Unverified items are excluded from the list and total. Inspect those separately in Removed.

Both deletion actions start with Cancel selected. Confirmed deletion bypasses the Windows Recycle Bin and cannot be undone. Nothing expires automatically. Close games first. If a filesystem error interrupts deletion, check Removed for remaining files.

## Import and manage a game

Choose **Import** (I or L2), then **Import ROM**, **Apply patch to a base ROM** or **Scan folder**. You can also drop one local file or folder on the library. Folder scans review supported files at the top level individually. Use the keyboard or mouse in file and confirmation dialogs. Cancel stops the remaining scan.

- Import checks the game and copies it into a new folder with a permanent ID. Progress windows show when the launcher is checking or copying a game. You can cancel at the title and confirmation prompts. The new card appears without rescanning other games. Refresh to pick up unrelated changes on disk.
- Import leaves the source untouched. A loose file beside the launcher will still appear as a separate card. Confirm duplicate titles or identical files only when you want another entry. If the Player has matching progress, you can copy it or start fresh. Close the game first.
- Select the **Managed** card and choose **Play**. Use **Show active ROM** to locate the file for direct startup. The managed game has independent profiles, saves and screenshots. Playing the original file still uses the original progress.
- **Rename** edits the library title. **Artwork** manages the cover and game icon. These changes preserve the game ID.
- **Apply patch** on a managed card uses its current ROM. To use another base, choose **Import** instead. IPS, BPS and UPS are supported. BPS and UPS verify checksums. IPS cannot identify the correct base. Use a trusted patch and match the required base version yourself.
- **Update ROM** accepts a replacement of the same platform. Compare the filename, size and hash before confirming. A matching save size cannot guarantee that a different game revision understands your progress. Keep a separate copy of important files.
- Updates and patches preserve a verified snapshot before switching. Native saves and profile names carry forward, while states remain with their original ROM. An incompatible save size blocks the switch. **Roll back** lets you choose a snapshot by time and ROM hash. It backs up your current progress before restoring the selected version.
- Allow disk space for complete copies. Previous revision directories and backups are retained. Use **Show active ROM** again after switching versions. Shortcuts to inactive versions need recreating. Keep the entire game folder together.

### Existing manual entries

For an optional library entry, create a subfolder like `Library/Orchard` with a `game.json` and files named in it. This example uses fictional names.

```json
{
  "id": "orchard-01",
  "title": "Orchard",
  "rom": "orchard.gba",
  "cover": "cover.png",
  "lastPlayed": "2026-01-01T10:30:00Z"
}
```

Keep IDs unique and stable. Cover (PNG or JPEG) and ISO date are optional. Missing ROMs are flagged. Conflicting IDs are skipped. Loose files use their filename for favourites and the last Player profile selection as a recency estimate. The browser rebuilds `Data/library.db` from local files and `Config/favourites.json` on startup.

## Local artwork

For a managed game, close the Player and open **Artwork** in game details. Click **Cover** on the left or **Icon** on the right. You can also select a preview with Left or Right and open it with Enter or Cross. Choose **Change cover** or **Change icon** to pick a PNG or JPEG up to 16 MiB and 32 megapixels in the Windows file dialog.

**Use default** appears on a custom image. Confirm to reset only that preview. Cancel is selected first. Grid and list views both show the cover. Gameplay and new shortcuts use the icon. Each defaults independently to a sprout. Resetting keeps the original file and earlier image copies.

For a loose file called `Orchard.gba`, place `Orchard.icon.png` and an optional `Orchard.png`, `Orchard.jpg` or `Orchard.jpeg` beside it. Refresh the library after changing files. Import copies matching images into the managed folder. Patched imports use the patch filename for matching. No artwork is downloaded.

Existing desktop shortcuts keep their previous icons. To update one, remove only the old shortcut and create it again from the Player.

## Play a local game

1. Extract the portable ZIP as described above.
2. Drop a local, uncompressed .gb, .gbc, .gba or .nds file onto **ROMGarden.Player.exe**, or pass the file path as its only argument. No games or external firmware are included.
3. Save through the game, then press Esc or close the game window normally. Reopen the same game and choose Continue.

| Action | Keyboard position | DualSense / SDL gamepad |
| --- | --- | --- |
| Move | Arrow keys | D-pad or left stick |
| A / B | Z / X | Cross / Circle (south / east) |
| L / R | A / S | L1 / R1 |
| Start / Select | Enter / Backspace | Options / Create |
| Pause and configure | F1 | Touchpad click or unassigned RT on controllers without a touchpad |
| Take screenshot | F12 | Right-stick click (R3) |
| Fast-forward | Space | L3 (left stick click) |
| Exit during gameplay | Esc | Hold the touchpad for one second (free RT without a touchpad) |

## Fast-forward and direct shortcuts

Press Space or L3 to toggle 3× speed by default. Existing settings are preserved. Open **Playback → Fast-forward** to select Hold or Toggle, change bindings, hide the indicator or adjust speed in 0.5× steps from 1.5× to 8×. One step above 8× selects Unlimited. Speed depends on the PC and game. Fast-forward defaults to **Keep pitch** for audible playback. Music and effects play faster together while the Player tries to preserve their pitch. At high speeds some sounds may skip or flutter. Choose **Accelerated** for the original higher-pitched sound or **Muted** for silence. Existing muted settings stay muted. Unlimited always mutes. Toggle mode keeps your selection through Settings, Alt+Tab and minimization. Background pause still applies. Disconnecting the controller cancels fast-forward. In Hold mode, release and press the binding again after using settings.

Change the speed only in **Playback → Fast-forward → Speed**. L1 and R1 keep their game bindings even while L3 is held. Older settings move fast-forward from R2 to L3 if L3 is free. You can reassign R2 afterward.

The **Saves** tab opens over the paused game. **Take screenshot** saves the original game image without the menu in `Data/<ROM SHA-256>/Screenshots`. Choose **Open screenshots folder** to view the files in Explorer. F12 and R3 capture during gameplay without pausing. Remap them in **Keyboard** and **Gamepad**. Existing bindings take priority.

**Restart game** asks before rebooting. Save through the game first.

Choose **Create desktop shortcut** and confirm to make a Windows shortcut for the current game and profile. The shortcut opens the Player directly with its own generated game icon. Existing shortcuts are preserved. Moving the Player, ROM or Data folder can break links. Remove the stale shortcut and create it again. Keep shortcuts private because they contain local paths.

## Adjust settings

The pause menu and startup popup use SDL’s original pixel lettering. Windows GDI+ draws the lettering and controller icons at the panel’s current resolution. Resizing the window or switching to borderless fullscreen resizes the panel. Gameplay and saved screenshots keep their original pixel dimensions.

For four seconds at launch, a hint in the lower-right corner shows settings, exit and fast-forward shortcuts. It starts with controller prompts if a gamepad is connected, follows keyboard or gamepad button input and disappears on gameplay input. Disable **Show startup hints** on Playback to hide it on future launches.

Press **F1** during gameplay. The game pauses. Prompts follow the last input. Switch pages with Shift+Tab and Tab or L1 and R1. Use arrows, the D-pad or the left stick to move and adjust. Enter or × selects a row. **Save and exit** (Esc or ○) closes settings and resumes gameplay. Closing the window discards unapplied settings.

A progress ring fills during the one-second controller exit hold. Tap and release within 350 ms to open Settings. Release after that but before the ring fills to cancel. **Exit game** and both gameplay shortcuts ask for confirmation. Press Enter or × to close the Player. Esc or ○ cancels back to the game or the settings page you came from. On Keyboard and Gamepad, remap the shortcut to an unused key, button or trigger. **Exit game (hold)** requires a one-second hold on the controller. Reset the page to restore Esc or touchpad hold. The default Player layout leaves L2 free. Older L2 exit bindings move to the touchpad once. Gameplay remaps are preserved. Save in-game first, as closing only writes existing save RAM.

- **Playback** starts at 50% volume. Adjust in 5% steps or mute. Choose a resizable window or borderless fullscreen at desktop resolution. Earlier borderless and fullscreen preferences both open in borderless fullscreen. Integer scaling uses whole pixels. Background play and sound continue by default. Minimizing pauses playback. You can change these behaviors independently.
- **Keyboard** and **Gamepad** each map one input per action. Select an action, then press its new key or button. Reusing a binding swaps the two actions. Esc or a settings shortcut cancels capture. Menu controls stay fixed. Adjust left-stick movement and deadzone on Playback.
- **Disconnect** pauses by default. Reconnect and press Circle or resume with Esc on the keyboard. Background input is ignored. Release held controls when returning to the game.

Use Left/Right on the volume slider to hear the last half-second of game audio at the new level while gameplay stays paused. Silent scenes use a brief tone. Mute and 0% silence the preview.

Settings apply on resume and persist in `Config/player.json` beside the Player. All games use the same settings. If opening a game reports invalid settings, move the file aside and restart. Preserve Config and Data when upgrading.

## Profiles, states and recovery

Save through the game before switching profiles or restoring progress. Press F1 or click the touchpad to open **Saves**, the first tab. The top line identifies the playing profile. Open an action with Enter or ×. Choose an item with arrows, D-pad or left stick. Confirm with Enter or × and cancel with Esc or ○.

- **Switch profile** opens a list of nine profiles. Select a different profile, review the current and destination names, then confirm to restart. Cancel returns to the list without switching. The Player remembers the last profile. An explicit launch such as `ROMGarden.Player.exe "game.gba" --profile 2` lets you open another profile alongside the first. One profile can only have one writer.
- **Rename** the highlighted profile with F2 or Square. Type up to 22 printable ASCII characters and press Enter. On a controller, choose characters with ×, use Triangle to delete, R1 to change case and Options to save the name. Renaming keeps the same profile ID and does not switch games.
- **Save state** and **Load state** each open a slot list with Quick and 1–9. Select a slot, then confirm to save, overwrite or load. Cancel returns to the slot list. After saving, a green banner names the slot in the Saves menu. After loading, the slot appears over gameplay for two seconds. Load checks game, profile, core name/version and checksum. The game boots normally on the next launch. Native in-game saves remain separate.
- **Back up in-game save** creates a timestamped, verified copy of the playing profile's native save. Open **Restore backup**, select a timestamp and confirm to restart. The Player protects existing native progress before a restore or state load. Backups stay on disk until manually removed.

Existing saves retain their path under `Data/<ROM SHA-256>/Profiles/default/Saves/game.sav`. Profile 1 uses this folder and makes a verified backup on first adoption. Other profiles use numbered folders. Keep Data and Config when upgrading. The Player checks save RAM every five seconds, on pause and on normal exit. Forced termination can lose recent changes.

If the Player cannot read a native save and a compatible backup exists, it offers startup recovery. Cancel leaves the original untouched. Restore requires preserving the current file first. Files with invalid sizes are kept as .damaged copies. Damage within an otherwise valid raw save may require manual selection of an older backup from the Saves tab.

Byte-identical loose files share profiles. Managed imports have independent profiles. The Player accepts files up to 32 MiB for GB, GBC and GBA, or 512 MiB for DS. State thumbnails, profile import/export and independent RTC files are deferred. Test new builds with a spare profile.

## Cheat codes

**Manual testing pending.** Automated tests cover code entry, activation and profile separation. A real-game playtest is still needed to verify the effect of a compatible code.

Open **Saves → Cheat codes** on a spare profile. Back up first. Codes can damage progress and turning them off cannot reverse changes already written to memory or a save.

1. Choose **Edit codes**. Type hexadecimal codes or paste with Ctrl+V or Triangle. Separate lines with + or paste multiple lines together. Use Backspace to erase one character, Delete or Square to clear the field, and Esc or Circle to discard edits.
2. Save with Enter or Cross. An empty field removes the saved group. Use 12 or 16 hex digits per GBA line, or 6, 8 or 9 per GB/GBC line. Up to 64 lines are stored together in the profile's cheats.json.
3. Select **Enable for this session** to send the group to mGBA. The core cannot confirm a code works. Return here to disable the group. Editing, restarting, switching profiles or starting a new game leaves codes off. The Player never downloads codes.

## Build and test

Use Windows x64, Git, Visual Studio 2022 or 2026 C++ tools with the Windows SDK and CMake 3.24 or newer. Run from a Developer PowerShell with CMake on PATH. The SDK script downloads and verifies Qt 6.8.3 into build-qt. Run it once per checkout. Configuration downloads checksum-pinned SDL 3.2.28, mGBA 0.10.5, melonDS DS 1.4.0 with its source dependencies and nlohmann/json 3.11.3 archives into the build tree. The first build downloads and verifies w64devkit 2.12.1 under build/tools and compiles the DS core locally. It leaves the system PATH unchanged. Gameplay needs no network connection.

```powershell
cmake -P cmake/QtSdk.cmake
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
cmake --install build --config Release --prefix dist
powershell -NoProfile -File tests/portable.ps1 dist
```

Use a clean install destination for packaging. If dist contains personal files, substitute a fresh folder such as build/package in both commands. The portable check rejects user data, removes SDK search paths for the test process and exercises both applications. The Player runs generated GB, GBC and GBA programs, checks audio and video, and verifies SRAM across separate processes. It also checks missing cores, invalid content, profile locking and incompatible saves. Run `powershell -NoProfile -File tests/smoke.ps1 dist -Desktop` for a separate check with desktop SDL drivers and hidden windows.

To package a candidate, use a fresh output directory and a new extraction path. CPack stages the install independently of any personal dist folder.

```powershell
cpack --config build/CPackConfig.cmake -C Release -B build/portable
powershell -NoProfile -File tests/unpack.ps1 build/portable build/verify -CoreBuild build/ds
powershell -NoProfile -File tests/portable.ps1 build/verify
```

For the offline playtest, extract the artifact on a clean Windows x64 system without developer tools and disconnect networking. Start the library, import a local test game, save in-game, exit and relaunch. Check Quick and a numbered state slot, including cancellation and overwrite. On a spare profile, back up an in-game save, advance and restore the backup. Check audio and frame pacing at normal speed and during fast-forward. Keep ROMs and saves local. Record the Windows version and any missing dependencies or failures.

Use a dedicated version branch and review its draft PR before merging.

## License

The **ROMGarden launcher** (`ROMGarden.exe`) is source-available for personal noncommercial use. Commercial use or redistribution of the launcher requires prior written permission under the [ROMGarden Noncommercial License](LICENSE.txt).

The **standalone Player** (`ROMGarden.Player.exe`) is [GPLv3-only](PLAYER-LICENSE.txt). You can modify, redistribute and sell the Player under the [GPL](licenses/GPL-3.0-only.txt). The portable archive includes its matching source in `PlayerSource/`. To build just the Player from this repository, configure with `-DROMGARDEN_BUILD_LAUNCHER=OFF`. The two shared headers are dual-licensed. Bundled dependencies retain their [own licenses](THIRD_PARTY.md).
