#include "save.hpp"
#include <windows.h>
#include <bcrypt.h>
#include <fstream>
#include <stdexcept>
#include <algorithm>

Save::Save(std::filesystem::path root, std::span<char> rom) {
    unsigned char digest[32];
    if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0,
            reinterpret_cast<unsigned char*>(rom.data()), static_cast<ULONG>(rom.size()),
            digest, sizeof digest) != 0)
        throw std::runtime_error("Could not identify ROM");
    std::string key;
    constexpr char hex[] = "0123456789abcdef";
    for (auto byte : digest) {
        key += hex[byte >> 4];
        key += hex[byte & 15];
    }
    auto folder = root / "Data" / key / "Profiles/default/Saves";
    std::filesystem::create_directories(folder);
    file = folder / "game.sav";
    lock = CreateFileW((folder / "profile.lock").c_str(), GENERIC_WRITE, 0,
        nullptr, OPEN_ALWAYS, FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (lock == INVALID_HANDLE_VALUE)
        throw std::runtime_error("Default profile is already open or not writable");
}

Save::~Save() { CloseHandle(lock); }

void Save::restore(std::span<char> ram) {
    if (std::filesystem::exists(file)) {
        auto size = std::filesystem::file_size(file);
        // GBA autodetection can initially expose a larger buffer than the actual chip.
        if (!size || size > ram.size() || (size != ram.size() && ram.size() != 131072))
            throw std::runtime_error("Incompatible save size. Original save preserved.");
        std::ifstream in(file, std::ios::binary);
        if (!in.read(ram.data(), size)) throw std::runtime_error("Save read failed");
    }
    previous.assign(ram.begin(), ram.end());
}

void Save::flush(std::span<char> ram) {
    if (ram.empty() || std::ranges::equal(previous, ram)) return;
    auto temp = file;
    temp += ".tmp";
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    out.write(ram.data(), ram.size());
    out.close();
    if (!out || !MoveFileExW(temp.c_str(), file.c_str(),
            MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        throw std::runtime_error("Save write failed. Check disk space and folder permissions.");
    previous.assign(ram.begin(), ram.end());
}
