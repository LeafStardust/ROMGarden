#pragma once
#include "settings.hpp"
#include <string>
#include <vector>

enum class SaveAction { None, Switch, Store, Load, Backup, Recover, Rename, Screenshot, OpenScreenshots, Restart, Shortcut,
                        ReadCodes, WriteCodes, ToggleCodes };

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

namespace ui { class Canvas; }

struct Menu {
    bool cheats{}, editingCodes{}, codesEnabled{};
    int cheatRow{};
    std::string codes, codeDraft;
    void typeCode(std::string_view input);
    int profile = 1, target = 1, slot = 0, backupIndex = 0;
    std::vector<std::string> backups;
    std::array<std::string, 10> stateTimes{}, names{};
    bool renaming{}, lowercase{}, confirmSwitch{}, confirmState{};
    bool speedMenu{};
    int speedRow{};
    void handleSpeed(SDL_Scancode key, SDL_GamepadButton pad, bool select, bool back);
    int character{};
    std::string editName;
    void typeName(std::string_view input);
    void handlePicker(const SDL_Event& e, bool select, bool cancel);
    SaveAction pending{}, action{};
    bool handleSaves(bool select, bool up, bool down);
    bool active{}, disconnected{}, capturing{}, gamepad{};
    int page{}, row{};
    Settings draft;
    std::string notice;
    bool confirmExit{}, exitFromGame{}, quit{}, confirmRestart{}, confirmShortcut{};
    void requestExit(const Settings& settings, bool controller);
    bool bindExit(int button);
    bool waitForCenter = true;
    SDL_GamepadButton held = SDL_GAMEPAD_BUTTON_INVALID;
    Uint64 repeatAt{};
    void moveStick(int x, int y, Uint64 now);

    void open(const Settings& settings, bool lostPad = false);
    // Returns true when the user chooses Save and resume.
    bool handle(const SDL_Event& event);
    void paint(ui::Canvas& canvas, SDL_Gamepad* pad) const;
    bool draw(SDL_Renderer* renderer, SDL_Gamepad* pad, SDL_Texture** cache = nullptr) const;
};
