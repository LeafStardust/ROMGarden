SDL 3.2.28 uses the zlib license (SDL3.txt). The Libretro API header contains its permission notice.
nlohmann/json 3.11.3 uses the MIT license (json.txt).

The unmodified mGBA 0.10.5 core is distributed under Mozilla Public License 2.0 (mGBA.txt).
Obtain the corresponding source, including third-party notices, at
https://github.com/mgba-emu/mgba/tree/26b7884bc25a5933960f3cdcd98bac1ae14d42e2
or download https://codeload.github.com/mgba-emu/mgba/zip/26b7884bc25a5933960f3cdcd98bac1ae14d42e2 .
The core is built with LIBMGBA_ONLY and BUILD_LIBRETRO enabled.

## SkyEmu v5

The Nintendo DS Player uses the Libretro target from SkyEmu v5, pinned to
https://github.com/skylersaleh/SkyEmu/tree/46efbcbdb3b902373a09f4724e6d3b1a5acc4af3 .
The package includes the SkyEmu MIT license (SkyEmu.txt), the Libretro API
notice (SkyEmu-libretro.h), the replacement BIOS license and documentation
(drastic_bios_readme.txt), and the melonDS team's MIT notice for the DS
ROM database (DS-database.txt). No Nintendo BIOS or firmware is supplied.

## Qt 6.8.3

ROMGarden.exe dynamically links Qt 6.8.3, copyright The Qt Company Ltd. and other contributors.
The distributed Qt libraries and plugins are provided under the GNU Lesser General Public License
version 3. See LGPL-3.0-only.txt and GPL-3.0-only.txt. Users may replace the shared Qt libraries
with compatible modified builds and reverse engineer the application to debug those modifications.
Keep these notices with redistributed copies. The Qt SPDX inventories identify bundled components.

Matching source archives from Qt, including module notices and build instructions, are available at
https://download.qt.io/archive/qt/6.8/6.8.3/submodules/ (qtbase, qtdeclarative and qtsvg,
version 6.8.3). The build uses the unmodified Windows x64 MSVC 2022 modules pinned in cmake/QtSdk.cmake.
Qt Tools is used during packaging. The launcher uses Qt's SQLite plugin locally.

The portable package also includes Microsoft Visual C++ runtime DLLs from the build toolchain.
