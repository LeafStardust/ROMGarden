# SPDX-License-Identifier: GPL-3.0-only
FetchContent_Declare(melonds_source
  URL https://codeload.github.com/JesseTG/melonds-ds/zip/f394adbacb5722ee97c1b37c8064da9a25818310
  URL_HASH SHA256=1e5698e12c2568007ad2b98abc48f479247f79259efa53c24e4e030a300aaf7e
  SOURCE_SUBDIR unused)
FetchContent_MakeAvailable(melonds_source)
install(FILES cmake/MelonDS.cmake cmake/MelonSources.cmake cmake/BuildMelon.cmake DESTINATION PlayerSource/cmake)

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
  set(ds_archives ${ds_archives} "${archive}" PARENT_SCOPE)
endfunction()
include("${CMAKE_CURRENT_LIST_DIR}/MelonSources.cmake")

set(ROMGARDEN_KIT_CACHE "${CMAKE_BINARY_DIR}/tools" CACHE PATH "Local compiler archive cache")
set(ds_build "${CMAKE_BINARY_DIR}/ds")
set(ds_core "${ds_build}/src/libretro/melondsds_libretro.dll")
set(ds_notice "${ds_build}/melondsds-LICENSE.txt")
add_custom_command(OUTPUT "${ds_core}" "${ds_notice}"
  COMMAND "${CMAKE_COMMAND}" "-Dsrc=${melonds_source_SOURCE_DIR}" "-Dout=${ds_build}"
    "-Darchives=${ROMGARDEN_SOURCE_CACHE}" "-Dcache=${ROMGARDEN_KIT_CACHE}"
    -P "${CMAKE_CURRENT_LIST_DIR}/BuildMelon.cmake"
  DEPENDS cmake/BuildMelon.cmake cmake/MelonSources.cmake cmake/MelonDS.cmake ${ds_archives}
  VERBATIM)
add_custom_target(melonds_runtime DEPENDS "${ds_core}" "${ds_notice}"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/$<CONFIG>/Cores"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${ds_core}" "${CMAKE_BINARY_DIR}/$<CONFIG>/Cores"
  VERBATIM)
install(FILES "${ds_core}" DESTINATION Cores)
install(FILES "${ds_notice}" DESTINATION Licenses)
