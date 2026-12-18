#pragma once
#include <cstdint>
#include <filesystem>
#include <span>

enum Button { B, Select, Start, Up, Down, Left, Right, A, L, R, Count };

struct Host {
    bool pressed[Count]{};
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
    std::span<char> saveRam();
private:
    struct Api;
    Api* api;
    bool loaded = false;
};
