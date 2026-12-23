# SPDX-License-Identifier: GPL-3.0-only
# Exact upstream Windows x64 release tested by the Player.
FetchContent_Declare(melondsds
  URL https://github.com/JesseTG/melonds-ds/releases/download/v1.4.0/melondsds_libretro-win32-x86_64-Release.zip
  URL_HASH SHA256=f03af0318fee91a83880f438b369a1368fea6b5c1524a09dde849ca8fa68603f
  SOURCE_SUBDIR unused)
FetchContent_Declare(melonds_source
  URL https://codeload.github.com/JesseTG/melonds-ds/zip/f394adbacb5722ee97c1b37c8064da9a25818310
  URL_HASH SHA256=1e5698e12c2568007ad2b98abc48f479247f79259efa53c24e4e030a300aaf7e
  SOURCE_SUBDIR unused)
FetchContent_MakeAvailable(melondsds melonds_source)
set(ds_core "${melondsds_SOURCE_DIR}/cores/melondsds_libretro.dll")
add_custom_target(melonds_runtime
  COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/$<CONFIG>/Cores"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${ds_core}" "${CMAKE_BINARY_DIR}/$<CONFIG>/Cores"
  VERBATIM)
install(FILES "${ds_core}" DESTINATION Cores)
install(FILES "${melondsds_SOURCE_DIR}/cores/melondsds-LICENSE.txt" DESTINATION Licenses)
install(FILES cmake/MelonDS.cmake cmake/MelonSources.cmake DESTINATION PlayerSource/cmake)

# Ship source beside the DLL, excluding the upstream test cartridges.
install(DIRECTORY "${melonds_source_SOURCE_DIR}/" DESTINATION CoreSource/melonds-ds
  PATTERN "*.nds" EXCLUDE PATTERN ".git" EXCLUDE)
set(ROMGARDEN_SOURCE_CACHE "${CMAKE_BINARY_DIR}/core-source" CACHE PATH "Verified melonDS source ZIP cache")
file(MAKE_DIRECTORY "${ROMGARDEN_SOURCE_CACHE}")
function(melon_source name repo ref sha)
  set(archive "${ROMGARDEN_SOURCE_CACHE}/${name}.zip")
  file(DOWNLOAD "https://codeload.github.com/${repo}/zip/${ref}" "${archive}"
    EXPECTED_HASH "SHA256=${sha}" TLS_VERIFY ON TIMEOUT 180)
  install(FILES "${archive}" DESTINATION CoreSource/dependencies)
endfunction()
include("${CMAKE_CURRENT_LIST_DIR}/MelonSources.cmake")
