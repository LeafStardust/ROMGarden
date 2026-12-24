#pragma once
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

enum Button { B, Select, Start, Up, Down, Left, Right, A, L, R, Count, DsX = Count, DsY, DsCount };

struct Host {
    bool pressed[DsCount]{};
    bool ds{}, penDown{}, microphone{};
    int16_t penX{}, penY{};
    virtual void video(const void*, unsigned, unsigned, size_t) = 0;
    virtual void audio(const int16_t*, size_t) = 0;
};

struct Timing { double fps, sampleRate; };

class Core {
public:
    Core(const std::filesystem::path& dll, Host& host);
    ~Core();
    Core(const Core&) = delete;
    Core& operator=(const Core&) = delete;
    Timing load(std::span<const char> rom);
    void run();
    void setCheats(const std::vector<std::string>& lines);
    std::span<char> saveRam();
    std::vector<char> snapshot();
    bool loadState(std::span<const char> bytes);
    std::string version() const;
private:
    struct Api;
    Api* api;
    bool loaded = false;
};
