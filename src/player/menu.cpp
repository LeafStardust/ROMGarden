#include "menu.hpp"
#include <algorithm>
#include <cctype>

namespace {
constexpr const char* pages[] = {"Playback", "Keyboard", "Gamepad", "Saves"};
constexpr const char* saveRows[] = {"Choose profile", "Switch / start profile", "State slot", "Save state",
    "Load state", "Back up in-game save", "Backup", "Restore backup", "Save and exit"};
constexpr const char* options[] = {
    "Volume", "Mute", "Display", "Integer scaling", "Pause unfocused",
    "Mute unfocused", "Pause minimized", "Pause on disconnect", "Left stick", "Stick deadzone",
    "Show startup hints"};
constexpr const char* actions[] = {"B", "Select", "Start", "Up", "Down", "Left", "Right", "A", "L", "R"};
constexpr Button order[] = {Up, Down, Left, Right, A, B, Select, Start, L, R};
constexpr const char* modes[] = {"Windowed", "Borderless fullscreen"};
static_assert(std::size(order) == Count);

template<class T> void bind(std::array<T, Count>& values, int row, T value) {
    auto found = std::find(values.begin(), values.end(), value);
    if (found != values.end()) *found = values[row];
    values[row] = value;
}

void change(Settings& s, int row, int direction) {
    switch (row) {
    case 0: s.volume = std::clamp(s.volume + direction * 5, 0, 100); break;
    case 1: s.muted = !s.muted; break;
    case 2: s.display = !s.display; break;
    case 3: s.integerScale = !s.integerScale; break;
    case 4: s.pauseBackground = !s.pauseBackground; break;
    case 5: s.muteBackground = !s.muteBackground; break;
    case 6: s.pauseMinimized = !s.pauseMinimized; break;
    case 7: s.pauseDisconnect = !s.pauseDisconnect; break;
    case 8: s.stick = !s.stick; break;
    case 9: s.deadzone = std::clamp(s.deadzone + direction * 5, 5, 95); break;
    case 10: s.startupHints = !s.startupHints; break;
    }
}

std::string option(const Settings& s, int row) {
    auto flag = [](bool v) { return v ? "On" : "Off"; };
    switch (row) {
    case 0: return std::to_string(s.volume) + "%";
    case 1: return flag(s.muted);
    case 2: return modes[s.display];
    case 3: return flag(s.integerScale);
    case 4: return flag(s.pauseBackground);
    case 5: return flag(s.muteBackground);
    case 6: return flag(s.pauseMinimized);
    case 7: return flag(s.pauseDisconnect);
    case 8: return flag(s.stick);
    case 9: return std::to_string(s.deadzone) + "%";
    default: return flag(s.startupHints);
    }
}
}

void Menu::open(const Settings& settings, bool lostPad) {
    if (!active) {
        draft = settings;
        page = row = 0;
        notice.clear();
    }
    active = true;
    pending = action = SaveAction::None;
    target = profile;
    confirmExit = false;
    exitFromGame = false;
    waitForCenter = true;
    capturing = false;
    disconnected = lostPad;
}

void Menu::requestExit(const Settings& settings, bool controller) {
    open(settings);
    gamepad = controller;
    confirmExit = exitFromGame = true;
}

void Menu::moveStick(int x, int y, Uint64 now) {
    if (capturing || confirmExit || pending != SaveAction::None) {
        waitForCenter = true;
        return;
    }
    int strength = std::max(std::abs(x), std::abs(y));
    if (strength < 10000) {
        held = SDL_GAMEPAD_BUTTON_INVALID;
        waitForCenter = false;
        return;
    }
    if (waitForCenter || strength < 17000) return;
    auto direction = std::abs(x) > std::abs(y)
        ? (x < 0 ? SDL_GAMEPAD_BUTTON_DPAD_LEFT : SDL_GAMEPAD_BUTTON_DPAD_RIGHT)
        : (y < 0 ? SDL_GAMEPAD_BUTTON_DPAD_UP : SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    bool repeat = held == direction;
    bool vertical = direction == SDL_GAMEPAD_BUTTON_DPAD_UP || direction == SDL_GAMEPAD_BUTTON_DPAD_DOWN;
    // Holding sideways should never toggle an option back and forth.
    bool adjustable = (!page && (row == 0 || row == 9)) ||
        (page == 3 && (row == 0 || row == 2 || row == 6));
    if (repeat && (now < repeatAt || (!vertical && !adjustable))) return;
    held = direction;
    repeatAt = now + (repeat ? 125 : 380);
    SDL_Event e{};
    e.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    e.gbutton.button = static_cast<Uint8>(direction);
    handle(e);
}

bool Menu::bindExit(int button) {
    if (!capturing || page != 2 || row != Count) return false;
    if (std::ranges::find(draft.buttons, button) != draft.buttons.end()) {
        notice = "Already assigned. Choose an unused button.";
        return false;
    }
    draft.exitPad = button;
    notice.clear();
    capturing = false;
    return true;
}

bool Menu::handleSaves(bool select, bool left, bool right, bool up, bool down) {
    if (action != SaveAction::None) return false;
    int count = int(std::size(saveRows));
    if (up || down) row = (row + count + (up ? -1 : 1)) % count;
    if (!select && !left && !right) return false;
    notice.clear();
    int delta = left ? -1 : 1;
    if (row == 0) target = 1 + (target - 1 + delta + 9) % 9;
    else if (row == 2) slot = (slot + delta + 10) % 10;
    else if (row == 6 && !backups.empty())
        backupIndex = (backupIndex + delta + int(backups.size())) % int(backups.size());
    else if (select) {
        switch (row) {
        case 1:
            if (target == profile) notice = "Already playing this profile.";
            else pending = SaveAction::Switch;
            break;
        case 3: pending = SaveAction::Store; break;
        case 4: pending = SaveAction::Load; break;
        case 5: action = SaveAction::Backup; break;
        case 7:
            if (backups.empty()) notice = "No backups for this profile.";
            else pending = SaveAction::Recover;
            break;
        case 8: return true;
        }
    }
    return false;
}

bool Menu::handle(const SDL_Event& e) {
    const int rows = page ? int(Count) : int(std::size(options));
    auto key = e.type == SDL_EVENT_KEY_DOWN ? e.key.scancode : SDL_SCANCODE_UNKNOWN;
    auto pad = e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ?
        static_cast<SDL_GamepadButton>(e.gbutton.button) : SDL_GAMEPAD_BUTTON_INVALID;
    if (e.type == SDL_EVENT_KEY_DOWN && e.key.repeat) return false;
    gamepad = pad != SDL_GAMEPAD_BUTTON_INVALID;
    bool back = key == SDL_SCANCODE_ESCAPE || reserved(pad) || key == SDL_SCANCODE_F1;
    bool select = key == SDL_SCANCODE_RETURN || pad == SDL_GAMEPAD_BUTTON_SOUTH;
    if (pending != SaveAction::None) {
        if (select) action = pending;
        if (select || back || pad == SDL_GAMEPAD_BUTTON_EAST) pending = SaveAction::None;
        return false;
    }
    if (confirmExit) {
        if (select) quit = true;
        if (back || pad == SDL_GAMEPAD_BUTTON_EAST) {
            confirmExit = false;
            return exitFromGame;
        }
        return false;
    }
    if (capturing) {
        notice.clear();
        if (back) capturing = false;
        else if (page == 1 && key != SDL_SCANCODE_UNKNOWN && *SDL_GetScancodeName(key)) {
            if (row == rows && std::ranges::find(draft.keys, key) == draft.keys.end())
                draft.exitKey = key;
            else if (row < rows && key != draft.exitKey) bind(draft.keys, order[row], key);
            else {
                notice = "Already assigned. Choose an unused key.";
                return false;
            }
            capturing = false;
        } else if (page == 2 && pad != SDL_GAMEPAD_BUTTON_INVALID) {
            if (row == rows) {
                bindExit(pad);
                return false;
            }
            if (pad == draft.exitPad) {
                notice = "Assigned to Exit game. Choose another button.";
                return false;
            }
            bind(draft.buttons, order[row], pad);
            capturing = false;
        }
        return false;
    }
    if (back || pad == SDL_GAMEPAD_BUTTON_EAST || (page != 3 && select && row == rows + 2)) return true;
    if (key == SDL_SCANCODE_TAB || pad == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER ||
        pad == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) {
        bool previous = pad == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER ||
            (key == SDL_SCANCODE_TAB && (e.key.mod & SDL_KMOD_SHIFT));
        page = (page + (previous ? 3 : 1)) % 4;
        notice.clear();
        row = 0;
    } else if (page == 3) {
        return handleSaves(select,
            key == SDL_SCANCODE_LEFT || pad == SDL_GAMEPAD_BUTTON_DPAD_LEFT,
            key == SDL_SCANCODE_RIGHT || pad == SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
            key == SDL_SCANCODE_UP || pad == SDL_GAMEPAD_BUTTON_DPAD_UP,
            key == SDL_SCANCODE_DOWN || pad == SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    } else if (key == SDL_SCANCODE_UP || pad == SDL_GAMEPAD_BUTTON_DPAD_UP) {
        row = (row + rows + 2) % (rows + 3);
    } else if (key == SDL_SCANCODE_DOWN || pad == SDL_GAMEPAD_BUTTON_DPAD_DOWN) {
        row = (row + 1) % (rows + 3);
    } else if (select && row == rows) {
        if (page) capturing = true;
        else confirmExit = true;
    } else if (select && row == rows + 1) {
        Settings defaults;
        if (page == 1) {
            draft.keys = defaults.keys;
            draft.exitKey = defaults.exitKey;
        } else if (page == 2) {
            draft.buttons = defaults.buttons;
            draft.exitPad = defaults.exitPad;
        }
        else {
            defaults.keys = draft.keys;
            defaults.buttons = draft.buttons;
            defaults.exitKey = draft.exitKey;
            defaults.exitPad = draft.exitPad;
            draft = defaults;
        }
    } else if (row < rows) {
        bool left = key == SDL_SCANCODE_LEFT || pad == SDL_GAMEPAD_BUTTON_DPAD_LEFT;
        bool right = key == SDL_SCANCODE_RIGHT || pad == SDL_GAMEPAD_BUTTON_DPAD_RIGHT;
        if (!page && (left || right || select)) change(draft, row, left ? -1 : 1);
        else if (page && select) capturing = true;
    }
    return false;
}

namespace {
void badge(SDL_Renderer* r, int x, int y, std::string label) {
    SDL_FRect box{float(x), float(y - 3), float(label.size() * 8 + 12), 14};
    SDL_SetRenderDrawColor(r, 133, 224, 178, 255);
    SDL_RenderRect(r, &box);
    SDL_RenderDebugText(r, float(x + 6), float(y), label.c_str());
}

void glyph(SDL_Renderer* r, SDL_GamepadType type, SDL_GamepadButton button, int x, int y) {
    auto label = SDL_GetGamepadButtonLabelForType(type, button);
    SDL_SetRenderDrawColor(r, 241, 245, 249, 255);
    auto line = [&](int a, int b, int c, int d) {
        SDL_RenderLine(r, float(x + a), float(y + b), float(x + c), float(y + d));
    };
    switch (label) {
    case SDL_GAMEPAD_BUTTON_LABEL_CROSS:
        line(2,-1,12,9); line(12,-1,2,9); return;
    case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE:
        for (int i = -6; i <= 6; ++i) {
            int j = SDL_lroundf(SDL_sqrtf(float(36 - i*i)));
            line(7+i,4+j,7+i,4+j); line(7+i,4-j,7+i,4-j);
            line(7+j,4+i,7+j,4+i); line(7-j,4+i,7-j,4+i);
        }
        return;
    case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE:
        line(7,-2,0,9); line(0,9,14,9); line(14,9,7,-2); return;
    case SDL_GAMEPAD_BUTTON_LABEL_SQUARE:
        line(2,-1,12,-1); line(2,9,12,9); line(2,-1,2,9); line(12,-1,12,9); return;
    case SDL_GAMEPAD_BUTTON_LABEL_A: badge(r,x,y,"A"); return;
    case SDL_GAMEPAD_BUTTON_LABEL_B: badge(r,x,y,"B"); return;
    case SDL_GAMEPAD_BUTTON_LABEL_X: badge(r,x,y,"X"); return;
    case SDL_GAMEPAD_BUTTON_LABEL_Y: badge(r,x,y,"Y"); return;
    default: break;
    }
    if (button >= SDL_GAMEPAD_BUTTON_DPAD_UP && button <= SDL_GAMEPAD_BUTTON_DPAD_RIGHT) {
        auto arm = [&](SDL_GamepadButton direction, int dx, int dy) {
            SDL_FRect rect{float(x + 5 + dx * 4), float(y + 2 + dy * 4), 5, 5};
            if (button == direction) {
                SDL_SetRenderDrawColor(r, 133, 224, 178, 255);
                SDL_RenderFillRect(r, &rect);
            } else {
                SDL_SetRenderDrawColor(r, 100, 118, 141, 255);
                SDL_RenderFillRect(r, &rect);
            }
        };
        arm(SDL_GAMEPAD_BUTTON_DPAD_UP, 0, -1);
        arm(SDL_GAMEPAD_BUTTON_DPAD_DOWN, 0, 1);
        arm(SDL_GAMEPAD_BUTTON_DPAD_LEFT, -1, 0);
        arm(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, 1, 0);
        SDL_FRect center{float(x + 5), float(y + 2), 5, 5};
        SDL_SetRenderDrawColor(r, 70, 84, 105, 255);
        SDL_RenderFillRect(r, &center);
        return;
    }
    bool ps = SDL_GetGamepadButtonLabelForType(type, SDL_GAMEPAD_BUTTON_SOUTH) == SDL_GAMEPAD_BUTTON_LABEL_CROSS;
    if (button == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) return badge(r,x,y,ps ? "L1" : "LB");
    if (button == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) return badge(r,x,y,ps ? "R1" : "RB");
    if (ps && button == SDL_GAMEPAD_BUTTON_START) return badge(r,x,y,"OPTIONS");
    if (ps && button == SDL_GAMEPAD_BUTTON_BACK) return badge(r,x,y,"CREATE");
    if (ps && button == SDL_GAMEPAD_BUTTON_LEFT_STICK) return badge(r,x,y,"L3");
    auto name = SDL_GetGamepadStringForButton(button);
    std::string upper = name ? name : "UNKNOWN";
    for (char& c : upper) c = char(std::toupper(static_cast<unsigned char>(c)));
    badge(r,x,y,upper);
}
}

bool StartupHint::draw(SDL_Renderer* r, const Settings& settings, SDL_Gamepad* pad, Uint64 now) {
    if (!settings.startupHints || dismissed) return true;
    if (!started) started = now;
    float fade = opacity(now);
    if (!fade) {
        dismissed = true;
        return true;
    }
    SDL_FRect area;
    if (!SDL_GetRenderLogicalPresentationRect(r, &area)) return false;
    bool controller = gamepad && pad;
    auto type = controller ? SDL_GetGamepadType(pad) : SDL_GAMEPAD_TYPE_UNKNOWN;
    bool ps = type == SDL_GAMEPAD_TYPE_PS5 || type == SDL_GAMEPAD_TYPE_PS4;
    std::string open = controller ? (ps ? "Touchpad / R3" : "Right stick") : "F1";
    std::string exit;
    if (!controller) exit = settings.exitKey == SDL_SCANCODE_ESCAPE ? "Esc" : SDL_GetScancodeName(settings.exitKey);
    else if (settings.exitPad < 0) {
        if (settings.exitPad == Settings::leftTrigger) exit = ps ? "L2" : "LT";
        else exit = ps ? "R2" : "RT";
    }
    // Draw at output resolution so tiny GB frames don't enlarge the hint text.
    int label = 30 + 8 * int(std::max(open.size(), exit.empty() ? size_t(14) : exit.size()));
    int width = label + (controller ? 102 : 78);
    float scale = std::min({std::max(1.f, SDL_floorf(area.h / 300.f)), area.w / (width + 16), area.h / 64.f});
    if (scale <= 0) return true;
    if (!panel || controller != cachedPad || type != cachedType) {
        SDL_DestroyTexture(panel);
        panel = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, width, 46);
        if (!panel || !SDL_SetRenderTarget(r, panel)) return false;
        cachedPad = controller;
        cachedType = type;
        SDL_SetRenderDrawColor(r, 16, 21, 31, 255);
        SDL_RenderClear(r);
        badge(r, 8, 9, open);
        if (exit.empty()) glyph(r, type, static_cast<SDL_GamepadButton>(settings.exitPad), 8, 29);
        else badge(r, 8, 29, exit);
        SDL_SetRenderDrawColor(r, 241, 245, 249, 255);
        SDL_RenderDebugText(r, float(label), 9, "Settings");
        SDL_RenderDebugText(r, float(label), 29, controller ? "Exit (hold)" : "Exit");
        if (!SDL_SetRenderTarget(r, nullptr)) return false;
    }
    SDL_FRect dest{area.x + area.w - (width + 8) * scale, area.y + area.h - 54 * scale,
        width * scale, 46 * scale};
    int w, h;
    SDL_RendererLogicalPresentation mode;
    if (!SDL_GetRenderLogicalPresentation(r, &w, &h, &mode)) return false;
    bool ok = SDL_SetRenderLogicalPresentation(r, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED) &&
        SDL_SetTextureBlendMode(panel, SDL_BLENDMODE_BLEND) &&
        SDL_SetTextureScaleMode(panel, SDL_SCALEMODE_NEAREST) &&
        SDL_SetTextureAlphaModFloat(panel, 0.90f * fade) &&
        SDL_RenderTexture(r, panel, nullptr, &dest);
    return SDL_SetRenderLogicalPresentation(r, w, h, mode) && ok;
}

bool Menu::draw(SDL_Renderer* r, SDL_Gamepad* pad) const {
    const int rows = page ? int(Count) : int(std::size(options));
    auto type = pad ? SDL_GetGamepadType(pad) : SDL_GAMEPAD_TYPE_PS5;
    if (!SDL_SetRenderLogicalPresentation(r, 480, 344, SDL_LOGICAL_PRESENTATION_LETTERBOX) ||
        !SDL_SetRenderDrawColor(r, 16, 21, 31, 255) || !SDL_RenderClear(r)) return false;
    auto text = [r](int x, int y, std::string line, bool mint = false) {
        if (mint) SDL_SetRenderDrawColor(r, 133, 224, 178, 255);
        else SDL_SetRenderDrawColor(r, 241, 245, 249, 255);
        SDL_RenderDebugText(r, float(x), float(y), line.c_str());
    };
    text(24, 16, "ROMGARDEN    /    PAUSED", true);
    text(392, 16, gamepad ? "Gamepad" : "Keyboard");
    if (gamepad) {
        glyph(r, type, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, 24, 42);
        glyph(r, type, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, 428, 42);
    } else {
        badge(r, 20, 42, "Shift+Tab");
        badge(r, 424, 42, "Tab");
    }
    for (int i = 0; i < 4; ++i) {
        int x = 110 + i * 81;
        text(x, 42, pages[i], page == i);
        if (page == i) SDL_RenderLine(r, float(x), 53, float(x + SDL_strlen(pages[i])*8), 53);
    }
    if (page == 3) {
        text(24, 66, "Playing profile " + std::to_string(profile), true);
        for (int i = 0; i < int(std::size(saveRows)); ++i) {
            int y = 88 + i * 20;
            if (row == i) {
                SDL_FRect bar{18.f, float(y - 4), 444.f, 16.f};
                SDL_SetRenderDrawColor(r, 35, 52, 65, 255);
                SDL_RenderFillRect(r, &bar);
                text(24, y, ">", true);
            }
            text(42, y, saveRows[i], row == i);
            if (i == 0) text(252, y, "Profile " + std::to_string(target), row == i);
            if (i == 2) text(252, y, slot ? "Slot " + std::to_string(slot) : "Quick", row == i);
            if (i == 4) text(252, y, stateTime, row == i);
            if (i == 6) text(252, y, backups.empty() ? "None" : backups.at(backupIndex).substr(0,25), row == i);
        }
    }
    for (int i = 0; page != 3 && i < rows + 3; ++i) {
        int y = 64 + i * (page ? 16 : 15);
        if (row == i) {
            SDL_FRect bar{18.f, float(y - 4), 444.f, 16.f};
            SDL_SetRenderDrawColor(r, 35, 52, 65, 255);
            SDL_RenderFillRect(r, &bar);
            text(24, y, ">", true);
        }
        text(42, y, i == rows ? (page == 2 ? "Exit game (hold)" : "Exit game") : i == rows + 1 ? "Reset this page" : i == rows + 2 ?
            "Save and exit" : page ? actions[order[i]] : options[i], row == i);
        if (i == rows && page) {
            if (row == i && capturing) text(280,y,"Press a binding...",true);
            else if (page == 1) text(280,y,SDL_GetScancodeName(draft.exitKey),row == i);
            else if (draft.exitPad < 0)
                badge(r,280,y,draft.exitPad == Settings::leftTrigger ? "L2" : "R2");
            else glyph(r,type,static_cast<SDL_GamepadButton>(draft.exitPad),280,y);
        }
        if (i >= rows) continue;
        std::string value;
        if (capturing && row == i) value = "Press a binding...";
        else if (page == 1) value = SDL_GetScancodeName(draft.keys[order[i]]);
        else if (page == 2) {
            glyph(r, type, draft.buttons[order[i]], 280, y);
            continue;
        } else value = option(draft, i);
        if (!page && i == 0) {
            float level = 120.f * draft.volume / 100.f;
            SDL_FRect track{280, float(y + 2), 120, 4};
            SDL_SetRenderDrawColor(r, 78, 96, 114, 255);
            SDL_RenderFillRect(r, &track);
            track.w = level;
            if (draft.muted) SDL_SetRenderDrawColor(r, 145, 156, 171, 255);
            else SDL_SetRenderDrawColor(r, 133, 224, 178, 255);
            SDL_RenderFillRect(r, &track);
            SDL_FRect thumb{278 + level, float(y - 1), 4, 10};
            SDL_SetRenderDrawColor(r, 241, 245, 249, 255);
            SDL_RenderFillRect(r, &thumb);
            text(448 - int(value.size()) * 8, y, value, row == i);
        } else text(280, y, value.substr(0, 22), row == i);
    }
    if (confirmExit || pending != SaveAction::None) {
        SDL_SetRenderDrawColor(r, 16, 21, 31, 255);
        SDL_RenderClear(r);
        std::string title = "Exit game?";
        std::string detail = "Unsaved progress and settings will be lost.";
        if (pending == SaveAction::Switch) {
            title = "Start profile " + std::to_string(target) + "?";
            detail = "Restarts the game. Save in-game first.";
        } else if (pending == SaveAction::Recover) {
            title = "Restore " + backups.at(backupIndex).substr(0,19) + " and restart?";
            detail = "Current save will be backed up first.";
        } else if (pending == SaveAction::Load || pending == SaveAction::Store) {
            title = std::string(pending == SaveAction::Load ? "Load " : "Save ") +
                (slot ? "state in slot " + std::to_string(slot) : "quick state") +
                " for profile " + std::to_string(profile) + "?";
            detail = pending == SaveAction::Load ? "Replaces the current session." : "Replaces any state in this slot.";
        }
        text(48,122,title,true);
        text(48,148,detail);
        if (gamepad) {
            glyph(r,type,SDL_GAMEPAD_BUTTON_SOUTH,48,186);
            glyph(r,type,SDL_GAMEPAD_BUTTON_EAST,280,186);
        } else {
            badge(r,48,186,"Enter");
            badge(r,280,186,"Esc");
        }
        text(114,186,confirmExit ? "Exit game" : "Confirm");
        text(332,186,"Cancel");
        return SDL_RenderPresent(r);
    }
    if (!notice.empty()) text(24, 282, notice.substr(0,53), true);
    else if (disconnected) text(24, 282, pad ? "Reconnected. Resume when ready." :
        "Controller lost. Resume with keyboard or reconnect.", true);
    else if (page == 3) text(24,282,"States and backups belong to the playing profile.",true);
    else if (page && row == rows) text(24,282,page == 2 ? "Hold for 1 second to open the exit prompt." :
        "Press during gameplay to open the exit prompt.",true);
    else if (page) text(24, 282, "Assigning a used button swaps the two bindings.", true);
    if (capturing) {
        badge(r, 24, 317, gamepad ? "R3" : "Esc");
        text(72, 317, "Cancel binding");
    } else if (gamepad) {
        glyph(r, type, SDL_GAMEPAD_BUTTON_SOUTH, 24, 317);
        text(54, 317, "Select");
        glyph(r, type, SDL_GAMEPAD_BUTTON_EAST, 320, 317);
        text(350, 317, "Save and exit");
    } else {
        badge(r, 24, 317, "Enter");
        text(88, 317, "Select");
        badge(r, 306, 317, "Esc");
        text(350, 317, "Save and exit");
    }
    return SDL_RenderPresent(r);
}
