#include "../shared/save_size.hpp"
#include "save.hpp"
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <fstream>
#include <stdexcept>

namespace fs = std::filesystem;
using Json = nlohmann::json;

namespace {
std::string hash(std::span<const char> bytes) {
    unsigned char digest[32];
    if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0,
            reinterpret_cast<unsigned char*>(const_cast<char*>(bytes.data())),
            static_cast<ULONG>(bytes.size()), digest, sizeof digest) != 0)
        throw std::runtime_error("Could not calculate checksum");
    std::string key;
    constexpr char hex[] = "0123456789abcdef";
    for (auto byte : digest) {
        key += hex[byte >> 4];
        key += hex[byte & 15];
    }
    return key;
}

std::vector<char> readBytes(const fs::path& path, size_t limit) {
    auto size = fs::file_size(path);
    if (!size || size > limit) throw std::runtime_error("Incompatible save size. Original preserved.");
    std::vector<char> data(size);
    std::ifstream input(path, std::ios::binary);
    if (!input.read(data.data(), size)) throw std::runtime_error("Could not read save file");
    return data;
}

void atomicWrite(const fs::path& path, std::span<const char> bytes, bool replace = true) {
    fs::create_directories(path.parent_path());
    auto temp = path;
    temp += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    out.write(bytes.data(), bytes.size());
    out.close();
    if (!out || !std::ranges::equal(readBytes(temp, bytes.size()), bytes) ||
        !MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_WRITE_THROUGH |
            (replace ? MOVEFILE_REPLACE_EXISTING : 0)))
        throw std::runtime_error("Write failed. Check space and permissions.");
}

std::string stamp() {
    SYSTEMTIME now{};
    GetLocalTime(&now);
    char text[32];
    std::snprintf(text, sizeof text, "%04d-%02d-%02d %02d-%02d-%02d-%03d",
        now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond, now.wMilliseconds);
    return text;
}

void validateSize(size_t size, size_t capacity) {
    if (compatibleSave(size,capacity)) return;
    throw std::runtime_error("Incompatible save size. Original preserved.");
}
}

fs::path Save::gameFolder(const fs::path& root, std::span<char> rom) {
    return root / "Data" / hash(rom);
}

int Save::selected(const fs::path& game) {
    auto path = game / "active.json";
    if (!fs::exists(path)) return 1;
    auto config = Json::parse(readBytes(path, 4096));
    auto id = config.at("profile").get<int>();
    if (id < 1 || id > 9) throw std::runtime_error("Invalid active profile");
    return id;
}

Save::Save(const fs::path& game, int id, std::string coreVersion)
    : profile(id), game(game), version(std::move(coreVersion)) {
    if (id < 1 || id > 9) throw std::runtime_error("Invalid profile");
    folder = game / "Profiles" / (id == 1 ? "default" : std::to_string(id));
    file = folder / "Saves" / "game.sav";
    fs::create_directories(file.parent_path());
    lock = CreateFileW((file.parent_path() / "profile.lock").c_str(), GENERIC_WRITE, 0,
        nullptr, OPEN_ALWAYS, FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (lock == INVALID_HANDLE_VALUE)
        throw std::runtime_error("Profile already open or not writable");
}

void Save::remember() const {
    auto metadata = folder / "profile.json";
    if (!fs::exists(metadata)) {
        // Preserve the original native save before the first profile-aware launch.
        if (fs::exists(file)) {
            auto data = readBytes(file, 8*1024*1024);
            validateSize(data.size(), previous.size());
            backup();
        }
        atomicWrite(metadata, Json{{"id",profile},{"rom",game.filename().string()}}.dump(2), false);
    }
    atomicWrite(game / "active.json", Json{{"profile",profile}}.dump(2));
}

Save::~Save() { CloseHandle(lock); }

std::string Save::cheatCodes() const {
    const auto path = folder / "cheats.json";
    if (!fs::exists(path)) return {};
    auto data = Json::parse(readBytes(path,16384));
    if (data.at("rom") != game.filename().string() || data.at("profile") != profile)
        throw std::runtime_error("Cheats belong to another ROM or profile.");
    return data.at("codes").get<std::string>();
}

void Save::saveCheats(const std::string& codes) const {
    atomicWrite(folder/"cheats.json",Json{{"profile",profile},{"rom",game.filename().string()},
        {"codes",codes}}.dump(2));
}

std::string Save::profileName(int id) const {
    if (id < 1 || id > 9) throw std::runtime_error("Invalid profile");
    auto dir = game / "Profiles" / (id == 1 ? "default" : std::to_string(id));
    auto path = dir / "profile.json";
    if (!fs::exists(path) && !fs::exists(dir / "Saves" / "game.sav")) return {};
    if (fs::exists(path)) {
        auto meta = Json::parse(readBytes(path, 16384), nullptr, false);
        if (meta.is_object() && meta.contains("name") && meta["name"].is_string())
            return meta["name"].get<std::string>().substr(0, 22);
    }
    return "Profile " + std::to_string(id);
}

void Save::renameProfile(int id, const std::string& name) const {
    if (id != profile) {
        Save other(game, id, version);
        other.renameProfile(id, name);
        return;
    }
    auto path = folder / "profile.json";
    if (name.size() > 22 || name.find_first_not_of(' ') == std::string::npos ||
        !std::ranges::all_of(name, [](unsigned char c) { return c >= 32 && c <= 126; }))
        throw std::runtime_error("Enter a name using up to 22 printable characters.");
    Json meta = fs::exists(path) ? Json::parse(readBytes(path, 16384)) :
        Json{{"id",profile},{"rom",game.filename().string()}};
    if (meta.at("id") != profile || meta.at("rom") != game.filename().string())
        throw std::runtime_error("Profile metadata does not match");
    if (!fs::exists(path) && fs::exists(file)) backup();
    meta["name"] = name;
    atomicWrite(path, meta.dump(2));
}

void Save::restore(std::span<char> ram) {
    if (fs::exists(file)) {
        auto data = readBytes(file, ram.size());
        validateSize(data.size(), ram.size());
        std::ranges::copy(data, ram.begin());
    }
    previous.assign(ram.begin(), ram.end());
}

void Save::flush(std::span<char> ram) {
    if (ram.empty() || std::ranges::equal(previous, ram)) return;
    atomicWrite(file, ram);
    previous.assign(ram.begin(), ram.end());
}

// Keep metadata and payload in one atomic file. Only native game.sav stays raw.
void Save::pack(const fs::path& path, std::span<const char> bytes, bool state) const {
    Json meta = {{"format",1},{"rom",game.filename().string()},{"profile",profile},
        {"kind",state ? "state" : "save"},{"core",version},{"time",stamp()},{"sha256",hash(bytes)}};
    std::string data = meta.dump() + "\n";
    data.append(bytes.data(), bytes.size());
    atomicWrite(path, data, state);
}

std::vector<char> Save::unpack(const fs::path& path, bool state) const {
    auto data = readBytes(path, (state ? 32 : 16) * 1024 * 1024 + 4096);
    auto end = std::ranges::find(data, '\n');
    if (end == data.end() || end - data.begin() > 4096) throw std::runtime_error("Invalid metadata");
    auto meta = Json::parse(data.begin(), end);
    data.erase(data.begin(), end + 1);
    if (meta.at("format") != 1 || meta.at("rom") != game.filename().string() ||
        meta.at("profile") != profile || meta.at("kind") != (state ? "state" : "save") ||
        (state && meta.at("core") != version))
        throw std::runtime_error("Wrong game, profile or core version");
    if (data.empty() || meta.at("sha256") != hash(data)) throw std::runtime_error("Checksum failed");
    return data;
}

fs::path Save::statePath(int slot) const {
    if (slot < 0 || slot > 9) throw std::runtime_error("Invalid slot");
    return folder / "States" / (slot ? "slot-" + std::to_string(slot) + ".state" : "quick.state");
}

void Save::writeState(int slot, std::span<const char> bytes) {
    pack(statePath(slot), bytes, true);
}

std::vector<char> Save::readState(int slot) const {
    if (!fs::exists(statePath(slot))) throw std::runtime_error("Empty state slot");
    return unpack(statePath(slot), true);
}

std::string Save::stateTime(int slot) const {
    auto path = statePath(slot);
    if (!fs::exists(path)) return "Empty";
    std::ifstream input(path, std::ios::binary);
    char header[4096];
    if (!input.getline(header, sizeof header)) return "Unreadable";
    auto meta = Json::parse(header, nullptr, false);
    if (!meta.is_object() || !meta.contains("time") || !meta.at("time").is_string()) return "Invalid";
    return meta.at("time").get<std::string>().substr(0, 19);
}

std::vector<std::string> Save::backups() const {
    std::vector<std::string> list;
    auto dir = folder / "Backups";
    if (fs::exists(dir)) {
        for (const auto& entry : fs::directory_iterator(dir))
            if (entry.is_regular_file() && entry.path().extension() == ".backup")
                list.push_back(entry.path().stem().string());
    }
    std::ranges::sort(list, std::greater{});
    return list;
}

void Save::protect() {
    if (fs::exists(file)) backup();
}

void Save::backup() const {
    if (!fs::exists(file)) throw std::runtime_error("Save in-game first");
    auto bytes = readBytes(file, 8*1024*1024);
    auto name = stamp();
    auto path = folder / "Backups" / (name + ".backup");
    for (int i = 1; fs::exists(path); ++i)
        path = folder / "Backups" / (name + "-" + std::to_string(i) + ".backup");
    pack(path, bytes, false);
    if (unpack(path, false) != bytes) throw std::runtime_error("Backup verification failed");
}

std::string Save::latestUsable(size_t capacity) const {
    for (const auto& name : backups()) {
        try {
            auto bytes = unpack(folder / "Backups" / (name + ".backup"), false);
            validateSize(bytes.size(), capacity);
            return name;
        } catch (const std::exception&) {
            // Skip incomplete or incompatible backups, preserving them on disk.
        }
    }
    return {};
}

void Save::recover(const std::string& name, size_t capacity) {
    auto list = backups();
    if (std::ranges::find(list, name) == list.end()) throw std::runtime_error("Backup missing");
    auto bytes = unpack(folder / "Backups" / (name + ".backup"), false);
    validateSize(bytes.size(), capacity);
    if (fs::exists(file)) {
        auto current = fs::file_size(file);
        bool damaged = false;
        try { validateSize(current, capacity); }
        catch (const std::runtime_error&) { damaged = true; }
        if (damaged) {
            auto copy = folder / "Backups" / (stamp() + ".damaged");
            if (!fs::copy_file(file, copy) || fs::file_size(copy) != current ||
                (current && readBytes(file, 16 * 1024 * 1024) != readBytes(copy, 16 * 1024 * 1024)))
                throw std::runtime_error("Original could not be preserved");
        } else backup();
    }
    atomicWrite(file, bytes);
}
