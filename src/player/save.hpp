#pragma once
#include <filesystem>
#include <span>
#include <vector>

class Save {
public:
    static std::filesystem::path gameFolder(const std::filesystem::path& root, std::span<char> rom);
    static int selected(const std::filesystem::path& game);
    Save(const std::filesystem::path& game, int profile, std::string coreVersion);
    const int profile;
    void remember() const;
    std::string cheatCodes() const;
    void saveCheats(const std::string& codes) const;
    std::string profileName(int id) const;
    void renameProfile(int id, const std::string& name) const;
    Save(const Save&) = delete;
    Save& operator=(const Save&) = delete;
    ~Save();
    void restore(std::span<char> ram);
    void flush(std::span<char> ram);
    void writeState(int slot, std::span<const char> bytes);
    std::vector<char> readState(int slot) const;
    std::string stateTime(int slot) const;
    std::vector<std::string> backups() const;
    void backup() const;
    void protect();
    void recover(const std::string& name, size_t capacity);
    std::string latestUsable(size_t capacity) const;
private:
    std::filesystem::path game, folder;
    std::string version;
    std::filesystem::path statePath(int slot) const;
    void pack(const std::filesystem::path& path, std::span<const char> bytes, bool state) const;
    std::vector<char> unpack(const std::filesystem::path& path, bool state) const;
    std::filesystem::path file;
    void* lock;
    std::vector<char> previous;
};
