#pragma once
#include "settings.hpp"
#include <string>

struct StartupHint {
    bool dismissed{}, gamepad{};
    SDL_Texture* panel{};
    bool cachedPad{};
    SDL_GamepadType cachedType{};
    Uint64 started{};
    float opacity(Uint64 now) const {
        if (dismissed || now - started >= 4000) return 0.f;
        if (now - started <= 3400) return 1.f;
        return float(4000 - (now - started)) / 600.f;
    }
    bool draw(SDL_Renderer* renderer, const Settings& settings, SDL_Gamepad* pad, Uint64 now);
};

struct Menu {
    bool active{}, disconnected{}, capturing{}, gamepad{};
    int page{}, row{};
    Settings draft;
    std::string notice;
    bool confirmExit{}, exitFromGame{}, quit{};
    void requestExit(const Settings& settings, bool controller);
    bool bindExit(int button);
    bool waitForCenter = true;
    SDL_GamepadButton held = SDL_GAMEPAD_BUTTON_INVALID;
    Uint64 repeatAt{};
    void moveStick(int x, int y, Uint64 now);

    void open(const Settings& settings, bool lostPad = false);
    // Returns true when the user chooses Save and resume.
    bool handle(const SDL_Event& event);
    bool draw(SDL_Renderer* renderer, SDL_Gamepad* pad) const;
};
