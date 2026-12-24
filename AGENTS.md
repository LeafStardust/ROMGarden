# Working on ROMGarden

## Start each session

- Read [ARCHITECTURE.md](ARCHITECTURE.md) for product decisions, open proposals and version goals. Check the README, current source and Windows workflow before assuming a feature exists. The roadmap describes targets.
- Run `git status --short --branch` and inspect relevant changes. Preserve unrelated work. Keep design discussions separate from implementation. When asked for advice, explain the tradeoffs before changing files.
- Use the milestone on the current branch to scope the task. Update ARCHITECTURE.md when decisions change and keep the README accurate about what actually runs.

## Version workflow

- Every version, including a patch, has its own `version/vX.Y.Z` branch. Use the existing local or remote branch for work in progress. For a new version, branch from the latest accepted main. Never develop directly on main or reuse a previous version branch.
- Keep commits focused. Use the existing version pull request when one exists. Record checks, manual playtest instructions and outstanding limitations in the PR.
- Produce a runnable portable Windows x64 artifact for each milestone through GitHub Actions. Merge after review and acceptance. Tag the accepted commit for release. Keep draft work separate from releases.
- Put local playable copies in the ignored `Builds/` folder. Use the next three-digit number and version, for example `004 - v1.2.0 Preview`. Keep compiler output in `build/`. Never reuse a number or overwrite an existing library. Keep release asset names unchanged.

## Product priorities

- Keep ROMGarden simple, strictly offline and single-player. A game should open with its own title and icon, boot normally and save in-game without emulator menus. Direct shortcuts must work with the launcher closed.
- First target GB, GBC and GBA with mGBA. Dark Rising Combined is a separate project. Do not build chapter selection, an EXE packager, a general-purpose EXE launcher or online services into ROMGarden.
- Preserve the minimalist visual direction with subtle retro and cosmic details. The precise palette and screen layouts are open. Support keyboard and controller navigation, including DualSense. Ignore background inputs.
- During v0.1.0, prioritize a runnable Player, dynamic core loading, basic input, audio, video and ordinary save persistence. The old Dark Rising checker predates this direction. Replace its tests and packaging checks as the new runtime takes over.

## Code and storage

- Use C++20 and CMake. Keep the launcher (provisionally Qt 6/QML), independent SDL3 Player and shared code separate. Keep Libretro-specific calls inside the adapter. Preserve the ability to launch and close the library independently of running games.
- Managed game files have stable IDs. Warn about duplicate titles and identical content while allowing intentional copies. Never silently overwrite an existing entry.
- JSON is authoritative. SQLite is a rebuildable index. Keep portable data paths relative where practical. Protect concurrent profile access and separate in-game saves from version-sensitive states.
- Before a ROM replacement, verify a backup of the old ROM, saves, states and version metadata. Abort on backup failure. Preserve rollback and leave imported source files untouched by default.
- Keep personal ROMs, firmware, saves, proprietary artwork, local paths and credentials out of commits, logs shared publicly, issues and build artifacts. Check licensing before redistributing dependencies or cores.

## Verification

Use the current Windows workflow as the build reference. With Visual Studio 2022 C++ tools and CMake installed, run from the repository root in PowerShell.

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
cmake --install build --config Release --prefix dist
```

- Use temporary directories and authorized fixtures for automated checks. Test the packaged layout as well as the build tree. Keep personal game testing local.
- For runtime changes, check direct startup, useful errors for missing cores, and save persistence across a full exit and restart. Test controller focus and disconnect behaviour when relevant.
- Report which checks passed, failed or could not run. Distinguish compilation, automated tests and actual gameplay verification.
