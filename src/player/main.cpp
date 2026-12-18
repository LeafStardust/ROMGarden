#include "core.hpp"
#include "save.hpp"
#include "menu.hpp"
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
    Settings settings;
    Menu menu;
    fs::path config;
    bool paused{}, suppress{}, testing{};
    float gain = -1;

    bool presentation() {
        return SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255) &&
            (!width || SDL_SetRenderLogicalPresentation(renderer, width, height,
                settings.integerScale ? SDL_LOGICAL_PRESENTATION_INTEGER_SCALE :
                SDL_LOGICAL_PRESENTATION_LETTERBOX));
    }

    void display() {
        if (!testing) {
            check(SDL_SetWindowFullscreen(window, settings.display == 2));
            if (settings.display != 2) {
                check(SDL_SyncWindow(window));
                check(SDL_SetWindowBordered(window, settings.display == 0));
            }
        }
        check(presentation());
    }

    ~Player() {
        if (pad) SDL_CloseGamepad(pad);
        if (stream) SDL_DestroyAudioStream(stream);
        SDL_DestroyTexture(texture);
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
    }

    void open(const char* title, Timing timing, bool test) {
        testing = test;
        settings = Settings::load(config);
        check(SDL_CreateWindowAndRenderer(title, 960, 640,
            test ? SDL_WINDOW_HIDDEN : SDL_WINDOW_RESIZABLE, &window, &renderer));
        display();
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
                !presentation()) {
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

    void resume() {
        bool modeChanged = menu.draft.display != settings.display;
        if (menu.draft != settings) {
            try {
                menu.draft.save(config);
            } catch (const std::exception&) {
                menu.notice = "Save failed. Check Config folder permissions.";
                return;
            }
            settings = menu.draft;
        }
        menu.active = false;
        suppress = true;
        if (modeChanged) display();
        else check(presentation());
    }

    bool poll() {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
                return false;
            if (e.type == SDL_EVENT_GAMEPAD_ADDED && !pad)
                pad = SDL_OpenGamepad(e.gdevice.which);
            if (e.type == SDL_EVENT_GAMEPAD_REMOVED && pad &&
                e.gdevice.which == SDL_GetGamepadID(pad)) {
                SDL_CloseGamepad(pad);
                pad = nullptr;
                if (!testing && settings.pauseDisconnect) menu.open(settings, true);
            }
            if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) suppress = true;
            if (SDL_GetKeyboardFocus() != window) continue;
            bool key = e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat;
            bool button = e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && pad &&
                e.gbutton.which == SDL_GetGamepadID(pad);
            if (!key && !button) continue;
            if (menu.active) {
                if (menu.handle(e)) resume();
            } else if ((key && e.key.scancode == SDL_SCANCODE_F1) ||
                       (button && reserved(static_cast<SDL_GamepadButton>(e.gbutton.button)))) {
                menu.open(settings);
            } else if (key && e.key.scancode == SDL_SCANCODE_ESCAPE) return false;
        }

        std::fill_n(pressed, Count, false);
        bool minimized = !testing && (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED);
        bool focused = !minimized && (testing || SDL_GetKeyboardFocus() == window);
        auto state = playback(settings, focused, minimized, menu.active);
        paused = state.paused;
        if (stream && state.gain != gain) {
            if (state.gain == 0) check(SDL_ClearAudioStream(stream));
            check(SDL_SetAudioStreamGain(stream, state.gain));
            gain = state.gain;
        }
        if (!focused || paused || testing) return true;
        auto keys = SDL_GetKeyboardState(nullptr);
        for (int i = 0; i < Count; ++i)
            pressed[i] = keys[settings.keys[i]] || (pad && SDL_GetGamepadButton(pad, settings.buttons[i]));
        if (pad && settings.stick) {
            int limit = settings.deadzone * 32767 / 100;
            auto x = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX);
            auto y = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY);
            pressed[Left] |= x < -limit;
            pressed[Right] |= x > limit;
            pressed[Up] |= y < -limit;
            pressed[Down] |= y > limit;
        }
        // Don't carry a menu selection or a held direction into the game.
        if (suppress) {
            suppress = std::ranges::any_of(pressed, [](bool down) { return down; });
            std::fill_n(pressed, Count, false);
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
    player.config = root / "Config/player.json";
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
        if (player.paused) {
            if (checkpoint != 0) {
                save.flush(core.saveRam());
                checkpoint = 0;
            }
            if (player.menu.active) check(player.menu.draw(player.renderer, player.pad != nullptr));
            SDL_Delay(30);
            next = SDL_GetTicksNS();
            continue;
        }
        if (!checkpoint) checkpoint = SDL_GetTicksNS();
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
