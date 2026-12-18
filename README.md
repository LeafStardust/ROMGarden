# ROMGarden

An offline, single-player Windows x64 ROM player. The v0.1.0 draft runs GB, GBC and GBA games directly with SDL3 and mGBA. The library launcher is planned. See the [architecture and roadmap](ARCHITECTURE.md).

## Play a local game

1. Download **ROMGarden-Windows-x64** from a successful [Windows workflow](https://github.com/LeafStardust/ROMGarden/actions/workflows/windows.yml) on version/v0.1.0. Extract the entire ZIP to a writable folder.
2. Drop a local, uncompressed .gb, .gbc or .gba file onto **ROMGarden.Player.exe**, or pass the file path as its only argument. No games or external firmware are included.
3. Save through the game, then press Esc or close the game window normally. Reopen the same game and choose Continue.

| Action | Keyboard position | DualSense / SDL gamepad |
| --- | --- | --- |
| Move | Arrow keys | D-pad or left stick |
| A / B | Z / X | Cross / Circle (south / east) |
| L / R | A / S | L1 / R1 |
| Start / Select | Enter / Backspace | Options / Create |
| Exit | Esc | Close window with mouse or keyboard |

The window title comes from the filename. Gameplay continues without input while unfocused. Disconnecting a gamepad leaves the keyboard available. Reconnect to resume controller input. Configurable controls, pause on disconnect, game icons, overlays and save states are future work.

## Saves and limitations

The Player keeps native save RAM in `Data/<ROM SHA-256>/Profiles/default/Saves/game.sav` beside the executable. It checks for changes every five seconds and on normal exit. Keep the Data folder when upgrading. Back it up before testing. Forced termination can lose recent changes.

Renames keep the same save. Byte-identical files share one locked default profile. Patched files get a different profile. Automatic save migration, separate real-time clock data and multiple playthroughs are outside this draft. The Player accepts files up to 32 MiB. Compatibility with individual games, audible quality and physical controller behavior need manual playtesting.

## Build and test

Use Windows x64, Visual Studio 2022 or 2026 C++ tools with the Windows SDK and a compatible CMake (3.24 minimum). Run from a Developer PowerShell with CMake on PATH. Configuration downloads checksum-pinned SDL 3.2.28 and mGBA 0.10.5 archives into the build tree. Gameplay needs no network connection.

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
cmake --install build --config Release --prefix dist
powershell -NoProfile -File tests/smoke.ps1 dist
```

Use a clean install destination for packaging. Never distribute your personal Data folder. The smoke suite copies the Player and DLLs to a temporary directory, generates small original programs for each platform, checks video and audio delivery with dummy drivers and tests SRAM across separate processes. It also checks missing cores, invalid content, profile locking and incompatible saves. Add `-Desktop` to the last command to use local SDL drivers with hidden windows.

Use a dedicated version branch and review its draft PR before merging. Project licensing remains undecided. See [third-party notices](THIRD_PARTY.md).
