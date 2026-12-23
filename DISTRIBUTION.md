# ROMGarden v1.1.0 distribution review

This is an engineering inventory for a licensing review. It records how the
programs interact and which rights the project intends to grant.

## Question for review

Can the [noncommercial launcher](LICENSE.txt) and the [GPLv3-only Player](PLAYER-LICENSE.txt)
be distributed in the same Windows ZIP as independent works under
[GPLv3 section 5](https://www.gnu.org/licenses/gpl-3.0.html#section5)?
In particular, assess the managed game format, startup coordination and the
launcher's reliance on the Player for import validation. Separate processes
and independent build targets support this interpretation but do not decide it.

## Interfaces to inspect

| Interaction | Implementation |
| --- | --- |
| Launch | `src/launcher/sessions.hpp` starts a detached executable with a ROM path. The library monitors the process and a named Windows readiness event. The Player receives the event name and library PID through environment variables, signals the first frame and can return focus. |
| Import | `src/launcher/library.cpp` runs the Player with a path and `--inspect`. It reads the exit status and a line containing save capacity. |
| Storage | Both programs read local files including `game.json`, version paths, profile metadata and artwork. The launcher copies or backs up files. The Player owns emulation, native saves and state serialization. File locks coordinate access. |
| Code | The two shared headers, root build file and version resource template have alternative grants. The Qt target is defined in `cmake/Launcher.cmake`. Libretro callbacks, emulated memory, SDL playback and core DLL loading stay in the Player. The launcher does not link the Player or either core. |
| Independent use | A loose ROM or a shortcut runs directly in the Player. Closing the library leaves detached games running. The Player builds from `PlayerSource/` without launcher code, Qt, library artwork or the Noncommercial License as a condition of use. |

## Distribution evidence

- The root license applies to the launcher. The Player notice explicitly
  permits commercial redistribution under GPLv3. Preserve the Player's GPL
  rights in the download description and any installer terms.
- Check the [GPLv3 section 6](https://www.gnu.org/licenses/gpl-3.0.html#section6)
  source requirements against the final archive. It includes Player build
  inputs, the upstream melonDS DS integration source, eleven dependency source
  archives, upstream notices and [rebuild instructions](THIRD_PARTY.md).
  The [upstream Windows Release job](https://github.com/JesseTG/melonds-ds/actions/runs/36334384364/job/108662417835)
  records integration commit f394adb and the same dependency references as
  the manifest. For the engine it logs branch `jtg/fix-uninitialized-opengl`,
  not a commit. The branch resolved to 16f127d dated September 15, before the
  September 27 build. This supports the source selection but does not prove
  a byte-identical rebuild. Confirm the engine revision with upstream or
  distribute a build compiled from the supplied sources if certainty is needed.
- Check the separate mGBA, SDL, Qt and runtime notices and source access.
  Verify rights for contributions, the shared build files and the cartridge
  design. The reserved launcher logo is excluded from PlayerSource.
- Run the archive checks, rebuild PlayerSource, test offline startup and
  retain the final ZIP checksum and build logs. A passing test establishes
  technical behavior, not a legal determination.
