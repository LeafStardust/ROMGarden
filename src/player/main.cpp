#include "core.hpp"
#include "save.hpp"
#include <SDL3/SDL.h>
#define SDL_MAIN_HANDLED
#include <SDL3/SDL_main.h>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace fs = std::filesystem;

void check(bool ok) {
    if (!ok) throw std::runtime_error(SDL_GetError());
}

struct Player : Host {
    SDL_Window* window{};
    SDL_Renderer* renderer{};
    SDL_Texture* texture{};
    SDL_AudioStream* stream{};
    SDL_Gamepad* pad{};
    unsigned width{}, height{};
    bool failed{}, heard{};

    ~Player() {
        if (pad) SDL_CloseGamepad(pad);
        if (stream) SDL_DestroyAudioStream(stream);
        SDL_DestroyTexture(texture);
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
    }

    void open(const char* title, Timing timing, bool test) {
        check(SDL_CreateWindowAndRenderer(title, 960, 640,
            test ? SDL_WINDOW_HIDDEN : SDL_WINDOW_RESIZABLE, &window, &renderer));
        SDL_AudioSpec spec{SDL_AUDIO_S16, 2, static_cast<int>(timing.sampleRate)};
        stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
        if (stream) check(SDL_ResumeAudioStreamDevice(stream));
        else SDL_Log("Playing without audio: %s", SDL_GetError());
    }

    void video(const void* pixels, unsigned w, unsigned h, size_t pitch) override {
        if (failed) return;
        if (width != w || height != h) {
            width = w;
            height = h;
            SDL_DestroyTexture(texture);
            texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB565,
                SDL_TEXTUREACCESS_STREAMING, w, h);
            if (!texture || !SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST) ||
                !SDL_SetRenderLogicalPresentation(renderer, w, h, SDL_LOGICAL_PRESENTATION_LETTERBOX)) {
                failed = true;
                return;
            }
        }
        failed = !SDL_UpdateTexture(texture, nullptr, pixels, static_cast<int>(pitch)) ||
            !SDL_RenderClear(renderer) || !SDL_RenderTexture(renderer, texture, nullptr, nullptr) ||
            !SDL_RenderPresent(renderer);
    }

    void audio(const int16_t* data, size_t frames) override {
        if (!stream || !frames) return;
        // Bound latency if playback stalls.
        if (SDL_GetAudioStreamQueued(stream) > 32768) return;
        if (SDL_PutAudioStreamData(stream, data, static_cast<int>(frames * 4))) heard = true;
        else failed = true;
    }

    bool poll() {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
                return false;
            if (event.type == SDL_EVENT_GAMEPAD_ADDED && !pad)
                pad = SDL_OpenGamepad(event.gdevice.which);
            if (event.type == SDL_EVENT_GAMEPAD_REMOVED && pad &&
                event.gdevice.which == SDL_GetGamepadID(pad)) {
                SDL_CloseGamepad(pad);
                pad = nullptr;
            }
        }
        std::fill_n(pressed, Count, false);
        if (SDL_GetKeyboardFocus() != window) return true;
        auto keys = SDL_GetKeyboardState(nullptr);
        if (keys[SDL_SCANCODE_ESCAPE]) return false;
        constexpr SDL_Scancode codes[Count] = {
            SDL_SCANCODE_X, SDL_SCANCODE_BACKSPACE, SDL_SCANCODE_RETURN,
            SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT,
            SDL_SCANCODE_Z, SDL_SCANCODE_A, SDL_SCANCODE_S};
        constexpr SDL_GamepadButton buttons[Count] = {
            SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_BACK, SDL_GAMEPAD_BUTTON_START,
            SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_BUTTON_DPAD_DOWN,
            SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
            SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER};
        for (int i = 0; i < Count; ++i)
            pressed[i] = keys[codes[i]] || (pad && SDL_GetGamepadButton(pad, buttons[i]));
        if (pad) {
            auto x = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX);
            auto y = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY);
            pressed[Left] |= x < -16000;
            pressed[Right] |= x > 16000;
            pressed[Up] |= y < -16000;
            pressed[Down] |= y > 16000;
        }
        return true;
    }
};

void play(const fs::path& path, bool test) {
    auto ext = path.extension().wstring();
    std::transform(ext.begin(), ext.end(), ext.begin(), towlower);
    if (ext != L".gb" && ext != L".gbc" && ext != L".gba")
        throw std::runtime_error("Choose a .gb, .gbc or .gba file");
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    auto size = input.tellg();
    if (size < 0x150 || size > 32 * 1024 * 1024)
        throw std::runtime_error("ROM missing, unreadable or outside supported size range");
    std::vector<char> rom(static_cast<size_t>(size));
    if (!input.seekg(0).read(rom.data(), size)) throw std::runtime_error("ROM read failed");

    check(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD));
    fs::path root = fs::u8path(SDL_GetBasePath());
    Player player;
    Core core(root / "Cores/mgba_libretro.dll", player);
    auto timing = core.load(rom);
    Save save(root, rom);
    save.restore(core.saveRam());
    auto title = path.stem().u8string();
    player.open(reinterpret_cast<const char*>(title.c_str()), timing, test);
    auto interval = static_cast<Uint64>(1e9 / timing.fps);
    auto next = SDL_GetTicksNS();
    int frames = 0;
    auto checkpoint = next;
    while (player.poll()) {
        core.run();
        if (SDL_GetTicksNS() - checkpoint >= 5000000000ULL) {
            save.flush(core.saveRam());
            checkpoint = SDL_GetTicksNS();
        }
        check(!player.failed);
        if (test && ++frames == 30) break;
        next += interval;
        auto now = SDL_GetTicksNS();
        if (next > now) SDL_DelayPrecise(next - now);
        else if (now - next > interval * 3) next = now;
    }
    save.flush(core.saveRam());
    if (test) {
        if (!player.texture || !player.heard || frames != 30)
            throw std::runtime_error("Incomplete video or audio smoke test");
        std::cout << player.width << "x" << player.height << " audio OK\n";
    }
}

int wmain(int argc, wchar_t** argv) {
    SDL_SetMainReady();
    bool test = argc == 3 && std::wstring_view(argv[2]) == L"--smoke";
    int result = 0;
    try {
        if (argc != 2 && !test)
            throw std::runtime_error("Drop a GB, GBC or GBA ROM onto ROMGarden.Player.exe");
        play(argv[1], test);
    } catch (const std::exception& e) {
        std::cerr << "ROMGarden: " << e.what() << '\n';
        if (!test) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "ROMGarden Player", e.what(), nullptr);
        result = 1;
    }
    SDL_Quit();
    return result;
}
