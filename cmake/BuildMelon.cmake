# SPDX-License-Identifier: GPL-3.0-only
cmake_minimum_required(VERSION 3.24)
# Run in a child process so the MinGW tools never affect the MSVC targets.
set(kit w64devkit-x64-2.12.1.7z.exe)
file(MAKE_DIRECTORY "${cache}" "${out}")
file(DOWNLOAD "https://github.com/skeeto/w64devkit/releases/download/v2.12.1/${kit}"
  "${cache}/${kit}" TLS_VERIFY ON TIMEOUT 600
  EXPECTED_HASH SHA256=4b83a2d99084cd47a63d7845cfcf6cb21423a2b941ef59f7b17d152d82e3333a)
set(tools "${out}/tools-2.12.1")
if(NOT EXISTS "${tools}/ready")
  file(ARCHIVE_EXTRACT INPUT "${cache}/${kit}" DESTINATION "${tools}")
  file(TOUCH "${tools}/ready")
endif()
set(bin "${tools}/w64devkit/bin")
set(ENV{PATH} "${bin};$ENV{PATH}")
unset(ENV{CC})
unset(ENV{CXX})

# Use the same verified archives that go into CoreSource. Content-specific
# paths prevent a changed pin from silently reusing a previous extraction.
function(melon_source name repo ref sha)
  set(zip "${archives}/${name}.zip")
  file(SHA256 "${zip}" actual)
  if(NOT actual STREQUAL sha)
    message(FATAL_ERROR "Wrong source archive for ${name}")
  endif()
  string(SUBSTRING "${sha}" 0 12 key)
  set(dir "${out}/inputs/${key}")
  if(NOT EXISTS "${dir}.ready")
    file(ARCHIVE_EXTRACT INPUT "${zip}" DESTINATION "${dir}")
    file(TOUCH "${dir}.ready")
  endif()
  file(GLOB folders "${dir}/*")
  if(NOT IS_DIRECTORY "${folders}")
    message(FATAL_ERROR "Expected one source directory for ${name}")
  endif()
  string(TOUPPER "${name}" upper)
  set(args ${args} "-DFETCHCONTENT_SOURCE_DIR_${upper}=${folders}" PARENT_SCOPE)
  if(name STREQUAL "melonDS")
    set(engine "${ref}" PARENT_SCOPE)
    set(engine_modules "${folders}/cmake" PARENT_SCOPE)
  elseif(name STREQUAL "embed-binaries")
    set(embed_modules "${folders}/cmake" PARENT_SCOPE)
  endif()
endfunction()
include("${CMAKE_CURRENT_LIST_DIR}/MelonSources.cmake")
# GCC expands __FILE__ in diagnostics even in Release builds.
file(TO_CMAKE_PATH "${src}" src)
file(TO_CMAKE_PATH "${out}" out)
set(maps "\"-ffile-prefix-map=${out}=build\" \"-ffile-prefix-map=${src}=melonds-ds\"")
execute_process(COMMAND "${bin}/cmake.exe" -S "${src}" -B "${out}" -G Ninja
  "-DCMAKE_C_FLAGS=${maps}" "-DCMAKE_CXX_FLAGS=${maps}"
  "-DCMAKE_MODULE_LINKER_FLAGS=-Wl,--no-insert-timestamp"
  "-DCMAKE_MODULE_PATH=${engine_modules};${embed_modules}"
  "-DCMAKE_MAKE_PROGRAM=${bin}/ninja.exe" -DCMAKE_BUILD_TYPE=Release
  -DFETCHCONTENT_FULLY_DISCONNECTED=ON -DENABLE_LTO_RELEASE=OFF -DUSE_CCACHE=OFF
  "-DMELONDS_REPOSITORY_TAG=${engine}" ${args} COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${bin}/cmake.exe" --build "${out}" --parallel 6
  COMMAND_ERROR_IS_FATAL ANY)
file(TOUCH_NOCREATE "${out}/melondsds-LICENSE.txt")
