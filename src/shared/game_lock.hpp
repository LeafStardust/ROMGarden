#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <filesystem>
#include <stdexcept>

// Readers may play separate profiles. A version switch needs exclusive access.
class GameLock {
    HANDLE handle = INVALID_HANDLE_VALUE;
public:
    explicit GameLock(const std::filesystem::path& folder, bool writing) {
        if (folder.empty()) return;
        handle = CreateFileW((folder / L"game.lock").c_str(), GENERIC_READ,
            writing ? 0 : FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle == INVALID_HANDLE_VALUE)
            throw std::runtime_error("Game in use or unavailable. Close its Player windows and try again.");
    }
    GameLock(const GameLock&) = delete;
    GameLock& operator=(const GameLock&) = delete;
    ~GameLock() { if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle); }
};
