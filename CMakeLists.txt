# SPDX-License-Identifier: GPL-3.0-only OR LicenseRef-ROMGarden-Noncommercial-1.0
cmake_minimum_required(VERSION 3.24)
project(ROMGarden VERSION 1.1.0 LANGUAGES C CXX)
configure_file(assets/version.rc.in version.rcinc @ONLY)
enable_language(RC)
include(FetchContent)
include(ExternalProject)

# Populate only. Build mGBA separately to isolate its compiler and install settings.
FetchContent_Declare(sdl
  URL https://github.com/libsdl-org/SDL/releases/download/release-3.2.28/SDL3-devel-3.2.28-VC.zip
  URL_HASH SHA256=dc8328a923643a19a53e54ca418e8e2ac49f3cf6c95e90bbebf758cd3a00c2fb
  SOURCE_SUBDIR unused)
# mGBA 0.10.5
FetchContent_Declare(mgba
  URL https://codeload.github.com/mgba-emu/mgba/zip/26b7884bc25a5933960f3cdcd98bac1ae14d42e2
  URL_HASH SHA256=b8232587e6ed4c493b054f02cc4f27448364597975e89dbde2f44b036ef34763
  SOURCE_SUBDIR unused)
# nlohmann/json 3.11.3
FetchContent_Declare(json
  URL https://codeload.github.com/nlohmann/json/zip/9cca280a4d0ccf0c08f47a99aa71d1b0e52f8d03
  URL_HASH SHA256=42013e884a8a38d2a974619844a294de614dab4bc14e0ad23711ef4dacbb24c1
  SOURCE_SUBDIR unused)
FetchContent_Declare(skyemu
  URL https://codeload.github.com/skylersaleh/SkyEmu/zip/46efbcbdb3b902373a09f4724e6d3b1a5acc4af3
  URL_HASH SHA256=ddc679b0e91702a294799635c7d3eb771d65cfb224910218abf8f921c69614ce
  SOURCE_SUBDIR unused)
FetchContent_MakeAvailable(sdl mgba json skyemu)
# SkyEmu v5 core only. Avoid upstream's Git lookup in the enclosing checkout.
add_library(skyemu_libretro SHARED
  "${skyemu_SOURCE_DIR}/src/libretro.c" "${skyemu_SOURCE_DIR}/src/shared.c"
  "${skyemu_SOURCE_DIR}/src/localization.c")
target_compile_features(skyemu_libretro PRIVATE c_std_11)
target_compile_definitions(skyemu_libretro PRIVATE SE_PLATFORM_WINDOWS=1 USE_SDL=1
  GIT_COMMIT_HASH="46efbcbdb3b902373a09f4724e6d3b1a5acc4af3" GIT_TAG="v5" GIT_BRANCH="v5")
set_target_properties(skyemu_libretro PROPERTIES C_STANDARD 11
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<CONFIG>/Cores"
  MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
install(TARGETS skyemu_libretro RUNTIME DESTINATION Cores)
install(FILES "${skyemu_SOURCE_DIR}/LICENSE" DESTINATION Licenses RENAME SkyEmu.txt)
install(FILES "${skyemu_SOURCE_DIR}/src/libretro.h" DESTINATION Licenses RENAME SkyEmu-libretro.h)
install(FILES "${skyemu_SOURCE_DIR}/src/freebios/drastic_bios_readme.txt" DESTINATION Licenses)
file(READ "${skyemu_SOURCE_DIR}/src/nds_rom_database.h" ds_header LIMIT 4096)
string(FIND "${ds_header}" "*/" ds_end)
string(SUBSTRING "${ds_header}" 0 ${ds_end} ds_notice)
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/DS-database.txt" "${ds_notice}*/\n")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/DS-database.txt" DESTINATION Licenses)
ExternalProject_Add(core
  SOURCE_DIR "${mgba_SOURCE_DIR}"
  BINARY_DIR "${CMAKE_BINARY_DIR}/core"
  CMAKE_ARGS -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DLIBMGBA_ONLY=ON
    -DBUILD_LIBRETRO=ON -DCMAKE_C_FLAGS=/MP
    -DCMAKE_POLICY_DEFAULT_CMP0091=NEW -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded
  BUILD_COMMAND ${CMAKE_COMMAND} --build <BINARY_DIR> --config $<CONFIG> --target mgba_libretro
  INSTALL_COMMAND "")

add_executable(ROMGarden.Player src/player/main.cpp src/player/core.cpp src/player/save.cpp
  src/player/settings.cpp src/player/menu.cpp src/player/shortcut.cpp)
target_compile_features(ROMGarden.Player PRIVATE cxx_std_20)
# Keep Unicode arguments and redirected smoke-test output without opening a console.
target_link_options(ROMGarden.Player PRIVATE /SUBSYSTEM:WINDOWS /ENTRY:wmainCRTStartup)
set_property(TARGET ROMGarden.Player PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
target_include_directories(ROMGarden.Player PRIVATE "${sdl_SOURCE_DIR}/include"
  "${json_SOURCE_DIR}/single_include"
  "${mgba_SOURCE_DIR}/src/platform/libretro")
set(sdl_bin "${sdl_SOURCE_DIR}/lib/x64")
target_link_libraries(ROMGarden.Player PRIVATE "${sdl_bin}/SDL3.lib" bcrypt ole32 shell32 uuid gdiplus)
set(core_file "${CMAKE_BINARY_DIR}/core/$<CONFIG>/mgba_libretro.dll")
add_dependencies(ROMGarden.Player core skyemu_libretro)
target_sources(ROMGarden.Player PRIVATE assets/player.rc)
target_include_directories(ROMGarden.Player PRIVATE assets "${CMAKE_CURRENT_BINARY_DIR}")
add_custom_command(TARGET ROMGarden.Player POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${sdl_bin}/SDL3.dll" "$<TARGET_FILE_DIR:ROMGarden.Player>"
  COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:ROMGarden.Player>/Cores"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${core_file}" "$<TARGET_FILE_DIR:ROMGarden.Player>/Cores")
install(TARGETS ROMGarden.Player RUNTIME DESTINATION .)
install(FILES "${sdl_bin}/SDL3.dll" DESTINATION .)
install(FILES "${core_file}" DESTINATION Cores)
install(FILES "${sdl_SOURCE_DIR}/LICENSE.txt" DESTINATION Licenses RENAME SDL3.txt)
install(FILES "${json_SOURCE_DIR}/LICENSE.MIT" DESTINATION Licenses RENAME json.txt)
install(FILES "${mgba_SOURCE_DIR}/LICENSE" DESTINATION Licenses RENAME mGBA.txt)
install(FILES "${mgba_SOURCE_DIR}/src/platform/libretro/libretro.h" THIRD_PARTY.md DESTINATION Licenses)

enable_testing()
add_executable(storage_tests tests/storage.cpp src/player/core.cpp src/player/save.cpp)
target_compile_features(storage_tests PRIVATE cxx_std_20)
target_include_directories(storage_tests PRIVATE src/player "${json_SOURCE_DIR}/single_include"
  "${mgba_SOURCE_DIR}/src/platform/libretro")
target_link_libraries(storage_tests PRIVATE bcrypt)
add_dependencies(storage_tests ROMGarden.Player)
add_test(NAME storage COMMAND storage_tests "$<TARGET_FILE_DIR:ROMGarden.Player>/Cores/mgba_libretro.dll")
set_tests_properties(storage PROPERTIES TIMEOUT 30)
add_executable(player_tests tests/player.cpp tests/shortcut.cpp src/player/menu.cpp src/player/settings.cpp
  src/player/core.cpp src/player/save.cpp src/player/shortcut.cpp)
target_compile_features(player_tests PRIVATE cxx_std_20)
target_include_directories(player_tests PRIVATE src/player "${sdl_SOURCE_DIR}/include"
  "${mgba_SOURCE_DIR}/src/platform/libretro"
  "${json_SOURCE_DIR}/single_include")
target_link_libraries(player_tests PRIVATE "${sdl_bin}/SDL3.lib" bcrypt ole32 shell32 uuid gdiplus)
add_dependencies(player_tests ROMGarden.Player)
add_test(NAME preferences COMMAND player_tests)
set_tests_properties(preferences PROPERTIES TIMEOUT 30
  ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy;SDL_RENDER_DRIVER=software")
add_test(NAME player COMMAND powershell -NoProfile -ExecutionPolicy Bypass
  -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/smoke.ps1" "$<TARGET_FILE_DIR:ROMGarden.Player>")
set_tests_properties(player PROPERTIES TIMEOUT 60)

# The Player and its matching source package build without the Qt application.
install(FILES licenses/GPL-3.0-only.txt PLAYER-LICENSE.txt DESTINATION Licenses)
install(FILES CMakeLists.txt PLAYER-LICENSE.txt THIRD_PARTY.md DESTINATION PlayerSource)
install(FILES licenses/GPL-3.0-only.txt DESTINATION PlayerSource/licenses)
install(FILES assets/player.rc assets/player.ico assets/player_icon.py assets/version.rc.in
  DESTINATION PlayerSource/assets)
install(FILES src/shared/game_lock.hpp src/shared/save_size.hpp DESTINATION PlayerSource/src/shared)
install(FILES tests/player.cpp tests/shortcut.cpp tests/storage.cpp tests/ds_fixture.hpp
  tests/smoke.ps1 DESTINATION PlayerSource/tests)
install(FILES
  src/player/cheats.hpp src/player/core.cpp src/player/core.hpp src/player/main.cpp
  src/player/menu.cpp src/player/menu.hpp src/player/menu_canvas.hpp src/player/player.hpp
  src/player/save.cpp src/player/save.hpp src/player/session.hpp src/player/settings.cpp
  src/player/settings.hpp src/player/shortcut.cpp src/player/shortcut.hpp src/player/tempo.hpp
  DESTINATION PlayerSource/src/player)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/cmake/Launcher.cmake")
  option(ROMGARDEN_BUILD_LAUNCHER "Build the separately licensed Qt launcher" ON)
  if(ROMGARDEN_BUILD_LAUNCHER)
    include(cmake/Launcher.cmake)
  endif()
endif()
