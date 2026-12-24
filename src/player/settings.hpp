#pragma once
#include "core.hpp"
#include <SDL3/SDL.h>
#include <array>

struct DsDisplay {
    int layout = 0, gap = 0;
    bool swap = false;
    bool operator==(const DsDisplay&) const = default;
    static DsDisplay load(const std::filesystem::path&);
    void save(const std::filesystem::path&) const;
};

struct Settings {
    DsDisplay screens;
    static constexpr int leftTrigger = -2, rightTrigger = -3;
    SDL_Scancode exitKey = SDL_SCANCODE_ESCAPE;
    int exitPad = SDL_GAMEPAD_BUTTON_TOUCHPAD;
    SDL_Scancode speedKey = SDL_SCANCODE_SPACE;
    int speedPad = SDL_GAMEPAD_BUTTON_LEFT_STICK;
    SDL_Scancode shotKey = SDL_SCANCODE_F12;
    SDL_GamepadButton shotPad = SDL_GAMEPAD_BUTTON_RIGHT_STICK;
    int speedSteps = 6; // half-speed units, zero is uncapped
    bool toggleSpeed = true, speedAudio = true, speedIndicator = true;
    bool keepPitch = true;
    std::string speedLabel() const {
        if (!speedSteps) return "Unlimited";
        return std::to_string(speedSteps / 2) + (speedSteps % 2 ? ".5x" : "x");
    }
    int volume = 50;
    bool startupHints = true;
    bool muted = false;
    int display = 0; // windowed or desktop borderless fullscreen
    bool integerScale = false;
    bool pauseBackground = false;
    bool muteBackground = false;
    bool pauseMinimized = true;
    bool pauseDisconnect = true;
    bool stick = true;
    int deadzone = 45;

    std::vector<SDL_Scancode> keys{
        SDL_SCANCODE_X, SDL_SCANCODE_BACKSPACE, SDL_SCANCODE_RETURN,
        SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT,
        SDL_SCANCODE_Z, SDL_SCANCODE_A, SDL_SCANCODE_S};
    std::vector<SDL_GamepadButton> buttons{
        SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_BACK, SDL_GAMEPAD_BUTTON_START,
        SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_BUTTON_DPAD_DOWN,
        SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
        SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER};

    bool triggerSettings() const {
        return !leftStickFree() && exitPad != rightTrigger && speedPad != rightTrigger;
    }
    int effectiveExit(bool touchpad) const {
        return !touchpad && exitPad == SDL_GAMEPAD_BUTTON_TOUCHPAD && triggerSettings()
            ? rightTrigger : exitPad;
    }
    bool leftStickFree() const {
        constexpr auto stick = SDL_GAMEPAD_BUTTON_LEFT_STICK;
        for (auto b : buttons) if (b == stick) return false;
        return exitPad != stick && speedPad != stick && shotPad != stick;
    }
    Settings(bool ds = false) {
        if (ds) {
            keys.insert(keys.end(), {SDL_SCANCODE_C, SDL_SCANCODE_V});
            buttons.insert(buttons.end(), {SDL_GAMEPAD_BUTTON_NORTH, SDL_GAMEPAD_BUTTON_WEST});
        }
    }
    bool isDS() const { return keys.size() == DsCount; }
    static Settings load(const std::filesystem::path& file, bool ds = false);
    void save(const std::filesystem::path& file) const;
    bool operator==(const Settings&) const = default;
};

inline bool reserved(SDL_Scancode key) {
    return key == SDL_SCANCODE_ESCAPE || key == SDL_SCANCODE_F1;
}
inline bool reserved(SDL_GamepadButton button) {
    return button == SDL_GAMEPAD_BUTTON_TOUCHPAD;
}

struct Playback {
    bool paused;
    float gain;
};

struct FastForward {
    bool active{}, held{};
    void update(bool allowed, bool down, bool toggle) {
        if (!allowed) active = false;
        else if (toggle) {
            if (down && !held) active = !active;
        } else active = down && (!held || active);
        held = down;
    }
    Uint64 period(Uint64 base, int steps) const {
        if (!active) return base;
        return steps ? base * 2 / steps : 0;
    }
};
inline Playback playback(const Settings& s, bool focused, bool minimized, bool menu) {
    bool pause = menu || (minimized && s.pauseMinimized) || (!focused && s.pauseBackground);
    bool silent = pause || s.muted || (!focused && s.muteBackground);
    return {pause, silent ? 0.f : s.volume / 100.f};
}
