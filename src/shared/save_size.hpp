// SPDX-License-Identifier: GPL-3.0-only OR LicenseRef-ROMGarden-Noncommercial-1.0
#pragma once
#include <cstddef>

inline bool compatibleSave(std::size_t size, std::size_t capacity) {
    // mGBA reports 128 KiB while detecting a GBA cartridge's save chip.
    return (size == capacity && size != 0) ||
        (capacity == 131072 && (size == 512 || size == 8192 || size == 32768 || size == 65536));
}
