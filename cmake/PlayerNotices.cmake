# SPDX-License-Identifier: GPL-3.0-only
# Also used to prepare notices for the original v1.0.0 mGBA binary.
install(FILES "${mgba_SOURCE_DIR}/src/third-party/inih/LICENSE.txt"
  DESTINATION Licenses RENAME inih.txt)
install(FILES "${mgba_SOURCE_DIR}/src/third-party/blip_buf/license.txt"
  DESTINATION Licenses RENAME blip_buf-LGPL-2.1.txt)
install(FILES "${CMAKE_CURRENT_LIST_DIR}/../licenses/mGBA-components.txt" DESTINATION Licenses)

# Include the sources needed to rebuild the exact Windows Libretro target,
# excluding upstream cinema test games, saves, other ports and their assets.
set(mgba_dest CoreSource/mgba)
foreach(file CMakeLists.txt LICENSE README.md version.cmake CHANGES)
  install(FILES "${mgba_SOURCE_DIR}/${file}" DESTINATION "${mgba_dest}")
endforeach()
foreach(dir include src/arm src/core src/debugger src/feature src/gb src/gba
    src/sm83 src/util src/platform/cmake src/platform/libretro src/platform/windows src/platform/test
    src/third-party/inih src/third-party/blip_buf)
  install(DIRECTORY "${mgba_SOURCE_DIR}/${dir}/" DESTINATION "${mgba_dest}/${dir}"
    FILES_MATCHING PATTERN "*.c" PATTERN "*.h" PATTERN "*.s" PATTERN "*.in"
    PATTERN "*.txt" PATTERN "*.cmake" PATTERN "setup" EXCLUDE)
endforeach()
install(FILES "${mgba_SOURCE_DIR}/res/licenses/inih.txt" "${mgba_SOURCE_DIR}/res/licenses/blip_buf.txt"
  DESTINATION "${mgba_dest}/res/licenses")
