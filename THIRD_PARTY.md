SDL 3.2.28 uses the zlib license (SDL3.txt). The Libretro API header contains its permission notice.
nlohmann/json 3.11.3 uses the MIT license (json.txt).

The unmodified mGBA 0.10.5 core is distributed under Mozilla Public License 2.0 (mGBA.txt).
Obtain the corresponding source, including third-party notices, at
https://github.com/mgba-emu/mgba/tree/26b7884bc25a5933960f3cdcd98bac1ae14d42e2
or download https://codeload.github.com/mgba-emu/mgba/zip/26b7884bc25a5933960f3cdcd98bac1ae14d42e2 .
The core is built with LIBMGBA_ONLY and BUILD_LIBRETRO enabled.
The binary includes inih (BSD 3-Clause) and blip_buf (LGPL 2.1 or later).
See Licenses/mGBA-components.txt, inih.txt and blip_buf-LGPL-2.1.txt.
CoreSource/mgba contains the Windows target's source and build files.

## melonDS DS 1.4.0

The Player uses the unmodified [upstream Windows x64 Release DLL](https://github.com/JesseTG/melonds-ds/releases/tag/v1.4.0).
See Licenses/melondsds-LICENSE.txt for the GPLv3 terms and embedded library
notices. Retain this notice and the corresponding sources when redistributing
the portable archive. No Nintendo firmware or game files are supplied.

CoreSource/melonds-ds contains [the tagged source](https://github.com/JesseTG/melonds-ds/tree/f394adbacb5722ee97c1b37c8064da9a25818310)
and build scripts, excluding the upstream test cartridges. CoreSource/dependencies
contains the source ZIPs listed in PlayerSource/cmake/MelonSources.cmake.
The engine dependency branch jtg/fix-uninitialized-opengl resolved to
[16f127d](https://github.com/JesseTG/melonDS/tree/16f127dbb587a73371827ce79689c5d237c4b59b)
when packaging. The engine and the Libretro integration have separate source trees.

To rebuild the core separately, use the upstream Windows job in
`.github/workflows/main.yaml` and `pipeline.yaml` under CoreSource/melonds-ds.
It uses the MSYS2 MINGW64 toolchain, CMake, Git and pkgconf. From CoreSource
in a MINGW64 shell with unzip and Ninja installed, use a new build directory.
The commands below use the supplied dependencies and omit the optional
upstream test suite and compiler cache.

```bash
set -e
mkdir -p build/_deps
for archive in dependencies/*.zip; do
  name=$(basename "$archive" .zip)
  unpack=$(mktemp -d)
  unzip -q "$archive" -d "$unpack"
  mv "$unpack"/* "build/_deps/${name,,}-src"
  rmdir "$unpack"
done
cmake -S melonds-ds -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DFETCHCONTENT_FULLY_DISCONNECTED=ON -DENABLE_LTO_RELEASE=OFF \
  -DMELONDS_REPOSITORY_TAG=16f127dbb587a73371827ce79689c5d237c4b59b
cmake --build build --parallel
```

## Qt 6.8.3

ROMGarden.exe dynamically links Qt 6.8.3, copyright The Qt Company Ltd. and other contributors.
The distributed Qt libraries and plugins are provided under the GNU Lesser General Public License
version 3. See LGPL-3.0-only.txt and GPL-3.0-only.txt. Users may replace the shared Qt libraries
with compatible modified builds and reverse engineer the application to debug those modifications.
Keep these notices with redistributed copies. The Qt SPDX inventories identify bundled components.
QtSource contains the corresponding unmodified 6.8.3 module archives.
Licenses/Qt includes module license texts and upstream attribution records.
The inventories may include components outside the deployed subset.

Matching source archives from Qt, including module notices and build instructions, are available at
https://download.qt.io/archive/qt/6.8/6.8.3/submodules/ (qtbase, qtdeclarative and qtsvg,
version 6.8.3). The build uses the unmodified Windows x64 MSVC 2022 modules pinned in cmake/QtSdk.cmake.
Qt Tools is used during packaging. The launcher uses Qt's SQLite plugin locally.

The launcher expects the Microsoft Visual C++ v14 x64 runtime on the host.
Microsoft provides the [runtime separately](https://learn.microsoft.com/en-us/cpp/windows/latest-supported-vc-redist).
The package does not redistribute those runtime DLLs.
