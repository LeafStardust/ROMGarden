// SPDX-License-Identifier: GPL-3.0-only OR LicenseRef-ROMGarden-Noncommercial-1.0
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <filesystem>
#include <stdexcept>

// Version, profile and backup names can together exceed MAX_PATH.
inline std::filesystem::path storagePath(std::filesystem::path path) {
    path = std::filesystem::absolute(path).lexically_normal().make_preferred();
    const auto& name = path.native();
    if (name.starts_with(L"\\\\?\\")) return path;
    if (name.starts_with(L"\\\\")) return L"\\\\?\\UNC\\" + name.substr(2);
    return L"\\\\?\\" + name;
}

// Readers may play separate profiles. A version switch needs exclusive access.
class GameLock {
    HANDLE handle = INVALID_HANDLE_VALUE;
public:
    explicit GameLock(const std::filesystem::path& folder, bool writing) {
        if (folder.empty()) return;
        handle = CreateFileW(storagePath(folder / L"game.lock").c_str(), GENERIC_READ,
            writing ? 0 : FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle == INVALID_HANDLE_VALUE)
            throw std::runtime_error("Game in use or unavailable. Close its Player windows and try again.");
    }
    GameLock(const GameLock&) = delete;
    GameLock& operator=(const GameLock&) = delete;
    ~GameLock() { if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle); }
};
