#include "menu_canvas.hpp"
#include "menu.hpp"
#include <algorithm>
#include <cctype>

namespace {
constexpr const char* pages[] = {"Playback", "Keyboard", "Gamepad", "Saves"};
constexpr const char* saveRows[] = {"Save state", "Load state",
    "Back up in-game save", "Restore backup", "Switch profile", "Take screenshot", "Open screenshots folder",
    "Create desktop shortcut",
    "Cheat codes", "Restart game", "Exit game", "Save and exit"};
constexpr const char* options[] = {
    "Fast-forward", "Volume", "Mute", "Display", "Integer scaling", "Pause unfocused",
    "Mute unfocused", "Pause minimized", "Pause on disconnect", "Left stick", "Stick deadzone",
    "Show startup hints","DS layout","Screen gap","Swap screens"};
constexpr const char* layouts[] = {"Vertical","Horizontal","Hybrid 2:1","Hybrid 3:1","Single"};
int optionCount(const Settings& s) { return int(std::size(options)) - (s.isDS() ? 0 : 3); }
constexpr const char* speedRows[] = {"Speed", "Activation", "Audio", "Show indicator",
    "Keyboard", "Gamepad", "Back"};
constexpr const char* actions[] = {"B", "Select", "Start", "Up", "Down", "Left", "Right", "A", "L", "R", "X", "Y"};
constexpr Button order[] = {Up, Down, Left, Right, A, B, Select, Start, L, R, DsX, DsY};
constexpr const char* modes[] = {"Windowed", "Borderless fullscreen"};
static_assert(std::size(order) == DsCount);

template<class T> void bind(std::vector<T>& values, int row, T value) {
    auto found = std::find(values.begin(), values.end(), value);
    if (found != values.end()) *found = values[row];
    values[row] = value;
}

void change(Settings& s, int row, int direction) {
    switch (row) {
    case 1: s.volume = std::clamp(s.volume + direction * 5, 0, 100); break;
    case 2: s.muted = !s.muted; break;
    case 3: s.display = !s.display; break;
    case 4: s.integerScale = !s.integerScale; break;
    case 5: s.pauseBackground = !s.pauseBackground; break;
    case 6: s.muteBackground = !s.muteBackground; break;
    case 7: s.pauseMinimized = !s.pauseMinimized; break;
    case 8: s.pauseDisconnect = !s.pauseDisconnect; break;
    case 9: s.stick = !s.stick; break;
    case 10: s.deadzone = std::clamp(s.deadzone + direction * 5, 5, 95); break;
    case 11: s.startupHints = !s.startupHints; break;
    case 12: s.screens.layout = (s.screens.layout + direction + 5) % 5; break;
    case 13: s.screens.gap = std::clamp(s.screens.gap + direction * 4,0,32); break;
    case 14: s.screens.swap = !s.screens.swap; break;
    }
}

std::string option(const Settings& s, int row) {
    auto flag = [](bool v) { return v ? "On" : "Off"; };
    switch (row) {
    case 1: return std::to_string(s.volume) + "%";
    case 2: return flag(s.muted);
    case 3: return modes[s.display];
    case 4: return flag(s.integerScale);
    case 5: return flag(s.pauseBackground);
    case 6: return flag(s.muteBackground);
    case 7: return flag(s.pauseMinimized);
    case 8: return flag(s.pauseDisconnect);
    case 9: return flag(s.stick);
    case 10: return std::to_string(s.deadzone) + "%";
    case 11: return flag(s.startupHints);
    case 12: return layouts[s.screens.layout];
    case 13: return s.screens.layout == 4 ? "Hidden" : std::to_string(s.screens.gap) + " px";
    case 14: return flag(s.screens.swap);
    default: return s.speedLabel() + "  >";
    }
}
}

void Menu::open(const Settings& settings, bool lostPad) {
    if (!active) {
        draft = settings;
        page = 3; // Saves
        row = 0;
        notice.clear();
    }
    active = true;
    pending = action = SaveAction::None;
    renaming = false;
    cheats = editingCodes = false;
    speedMenu = false;
    target = profile;
    confirmExit = false;
    confirmRestart = confirmShortcut = false;
    confirmSwitch = confirmState = false;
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
    if (capturing || confirmExit || confirmSwitch || confirmRestart || confirmShortcut) {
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
    bool adjustable = (speedMenu ? speedRow == 0 : !page && (row == 1 || row == 10)) || pending != SaveAction::None;
    if (repeat && (now < repeatAt || (!vertical && !adjustable))) return;
    held = direction;
    repeatAt = now + (repeat ? 125 : 380);
    SDL_Event e{};
    e.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    e.gbutton.button = static_cast<Uint8>(direction);
    handle(e);
}

bool Menu::bindExit(int button) {
    if (button == draft.shotPad) {
        notice = "Assigned to screenshot. Choose another button.";
        return false;
    }
    if (speedMenu && capturing && speedRow == 5) {
        if (button == draft.exitPad || std::ranges::find(draft.buttons,button) != draft.buttons.end()) {
            notice = "Already assigned. Choose another button.";
            return false;
        }
        draft.speedPad = button;
        notice.clear();
        capturing = false;
        return true;
    }
    if (!capturing || page != 2 || row != int(draft.buttons.size())) return false;
    if (std::ranges::find(draft.buttons, button) != draft.buttons.end()) {
        notice = "Already assigned. Choose an unused button.";
        return false;
    }
    if (button == draft.speedPad && draft.exitPad == SDL_GAMEPAD_BUTTON_TOUCHPAD) {
        notice = "Assigned to fast-forward. Choose another button.";
        return false;
    }
    if (button == draft.speedPad) draft.speedPad = draft.exitPad;
    draft.exitPad = button;
    notice.clear();
    capturing = false;
    return true;
}

bool Menu::handleSaves(bool select, bool up, bool down) {
    if (action != SaveAction::None) return false;
    constexpr int count = int(std::size(saveRows));
    if (up || down) row = (row + count + (up ? -1 : 1)) % count;
    if (!select) return false;
    notice.clear();
    waitForCenter = true;
    switch (row) {
    case 0: pending = SaveAction::Store; break;
    case 1: pending = SaveAction::Load; break;
    case 2: action = SaveAction::Backup; break;
    case 3:
        if (backups.empty()) notice = "No backups for this profile.";
        else { backupIndex = 0; pending = SaveAction::Recover; }
        break;
    case 4: target = profile; pending = SaveAction::Switch; break;
    case 5: action = SaveAction::Screenshot; break;
    case 6: action = SaveAction::OpenScreenshots; break;
    case 7: confirmShortcut = true; break;
    case 8:
        action = SaveAction::ReadCodes;
        break;
    case 9: confirmRestart = true; break;
    case 10: confirmExit = true; break;
    case 11: return true;
    }
    return false;
}

void Menu::typeCode(std::string_view input) {
    std::string next;
    for (unsigned char c : input) {
        if (c == '\r') c = '\n';
        if (c == '\n' || c == '+') {
            if ((!next.empty() && next.back() == '+') || (next.empty() && codeDraft.ends_with('+'))) continue;
            c = '+';
        }
        if (!std::isxdigit(c) && c != '+' && c != '-' && c != ' ' && c != '\t') {
            notice = "Use hex digits, spaces, hyphens and + only.";
            return;
        }
        if (next.size()+codeDraft.size() >= 4096) { notice = "Code group too long."; return; }
        next += c == '\t' ? ' ' : char(std::toupper(c));
    }
    codeDraft += next;
    notice.clear();
}

void Menu::typeName(std::string_view input) {
    for (unsigned char c : input)
        if (c >= 32 && c <= 126 && editName.size() < 22) editName += char(c);
    notice.clear();
}

namespace {
constexpr std::string_view letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -_.";
char characterAt(int index, bool lower) {
    char c = letters[index];
    return lower ? char(std::tolower(static_cast<unsigned char>(c))) : c;
}
}

void Menu::handlePicker(const SDL_Event& e, bool select, bool cancel) {
    auto key = e.type == SDL_EVENT_KEY_DOWN ? e.key.scancode : SDL_SCANCODE_UNKNOWN;
    int pad = e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ? e.gbutton.button : -1;
    bool up = key == SDL_SCANCODE_UP || pad == SDL_GAMEPAD_BUTTON_DPAD_UP;
    bool down = key == SDL_SCANCODE_DOWN || pad == SDL_GAMEPAD_BUTTON_DPAD_DOWN;
    bool left = key == SDL_SCANCODE_LEFT || pad == SDL_GAMEPAD_BUTTON_DPAD_LEFT;
    bool right = key == SDL_SCANCODE_RIGHT || pad == SDL_GAMEPAD_BUTTON_DPAD_RIGHT;
    int delta = (up || left) ? -1 : (down || right) ? 1 : 0;
    notice.clear();
    if (confirmState) {
        if (select) {
            action = pending;
            pending = SaveAction::None;
        }
        if (select || cancel) { confirmState = false; waitForCenter = true; }
        return;
    }
    if (confirmSwitch) {
        if (select) {
            action = SaveAction::Switch;
            pending = SaveAction::None;
        }
        if (select || cancel) {
            confirmSwitch = false;
            waitForCenter = true;
        }
        return;
    }
    if (cancel) {
        if (renaming) renaming = false;
        else pending = SaveAction::None;
        waitForCenter = true;
        return;
    }
    if (renaming) {
        if (key == SDL_SCANCODE_RETURN || pad == SDL_GAMEPAD_BUTTON_START) {
            if (editName.find_first_not_of(' ') == std::string::npos) {
                notice = "Enter a name first.";
                return;
            }
            editName = editName.substr(0, editName.find_last_not_of(' ') + 1);
            editName.erase(0, editName.find_first_not_of(' '));
            action = SaveAction::Rename;
            renaming = false;
        } else if (key == SDL_SCANCODE_BACKSPACE || pad == SDL_GAMEPAD_BUTTON_NORTH) {
            if (!editName.empty()) editName.pop_back();
        } else if (pad == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) lowercase = !lowercase;
        else if (pad == SDL_GAMEPAD_BUTTON_SOUTH) typeName(std::string(1,characterAt(character, lowercase)));
        else if (delta) character = (character + 40 + delta * ((up || down) ? 10 : 1)) % 40;
        return;
    }
    if (pending == SaveAction::Switch) {
        target = 1 + (target - 1 + delta + 9) % 9;
        if (key == SDL_SCANCODE_F2 || pad == SDL_GAMEPAD_BUTTON_WEST) {
            renaming = true;
            editName = names[target];
            character = 0;
            lowercase = false;
            waitForCenter = true;
            return;
        }
        if (select) {
            if (target == profile) notice = "This profile is already active.";
            else confirmSwitch = true;
        }
        return;
    } else if (pending == SaveAction::Recover) {
        int count = int(backups.size());
        backupIndex = (backupIndex + delta + count) % count;
    } else {
        slot = (slot + delta + 10) % 10;
        if (select && pending == SaveAction::Load && stateTimes[slot] == "Empty") {
            notice = "Empty slot. Choose a saved state.";
            return;
        }
        if (select) { confirmState = true; waitForCenter = true; }
        return;
    }
    if (select) {
        action = pending;
        pending = SaveAction::None;
        waitForCenter = true;
    }
}

void Menu::handleSpeed(SDL_Scancode key, SDL_GamepadButton pad, bool select, bool back) {
    notice.clear();
    if (capturing) {
        if (back) capturing = false;
        else if (speedRow == 4 && key != SDL_SCANCODE_UNKNOWN && *SDL_GetScancodeName(key)) {
            if (key == draft.shotKey || key == draft.exitKey || std::ranges::find(draft.keys,key) != draft.keys.end())
                notice = "Already assigned. Choose another key.";
            else {
                draft.speedKey = key;
                capturing = false;
            }
        } else if (speedRow == 5 && pad != SDL_GAMEPAD_BUTTON_INVALID) bindExit(pad);
        return;
    }
    if (back || pad == SDL_GAMEPAD_BUTTON_EAST || (speedRow == 6 && select)) {
        speedMenu = false;
        waitForCenter = true;
        return;
    }
    if (key == SDL_SCANCODE_UP || pad == SDL_GAMEPAD_BUTTON_DPAD_UP) speedRow = (speedRow+6)%7;
    if (key == SDL_SCANCODE_DOWN || pad == SDL_GAMEPAD_BUTTON_DPAD_DOWN) speedRow = (speedRow+1)%7;
    bool left = key == SDL_SCANCODE_LEFT || pad == SDL_GAMEPAD_BUTTON_DPAD_LEFT;
    bool right = key == SDL_SCANCODE_RIGHT || pad == SDL_GAMEPAD_BUTTON_DPAD_RIGHT;
    if (!left && !right && !select) return;
    switch (speedRow) {
    case 0:
        if (left) draft.speedSteps = !draft.speedSteps ? 16 : std::max(3, draft.speedSteps-1);
        else if (draft.speedSteps) draft.speedSteps = draft.speedSteps == 16 ? 0 : draft.speedSteps+1;
        break;
    case 1: draft.toggleSpeed = !draft.toggleSpeed; break;
    case 2: if (draft.speedSteps) {
        int mode = !draft.speedAudio ? 2 : draft.keepPitch ? 0 : 1;
        mode = (mode + (left ? 2 : 1)) % 3;
        draft.speedAudio = mode != 2;
        draft.keepPitch = mode == 0;
    } break;
    case 3: draft.speedIndicator = !draft.speedIndicator; break;
    case 4: case 5: capturing = select; break;
    }
}

bool Menu::handle(const SDL_Event& e) {
    const int rows = page ? int(draft.keys.size()) : optionCount(draft);
    const int resetRow = rows + (page ? 2 : 1);
    auto key = e.type == SDL_EVENT_KEY_DOWN ? e.key.scancode : SDL_SCANCODE_UNKNOWN;
    auto pad = e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ?
        static_cast<SDL_GamepadButton>(e.gbutton.button) : SDL_GAMEPAD_BUTTON_INVALID;
    if (e.type == SDL_EVENT_KEY_DOWN && e.key.repeat) return false;
    gamepad = pad != SDL_GAMEPAD_BUTTON_INVALID;
    bool back = key == SDL_SCANCODE_ESCAPE || reserved(pad) || key == SDL_SCANCODE_F1 ||
        (pad == SDL_GAMEPAD_BUTTON_LEFT_STICK && draft.leftStickFree());
    bool select = key == SDL_SCANCODE_RETURN || pad == SDL_GAMEPAD_BUTTON_SOUTH;
    if (cheats) {
        notice.clear();
        if (back || pad == SDL_GAMEPAD_BUTTON_EAST) {
            if (editingCodes) editingCodes = false;
            else cheats = false;
        } else if (editingCodes) {
            if (select) action = SaveAction::WriteCodes;
            else if (key == SDL_SCANCODE_DELETE || pad == SDL_GAMEPAD_BUTTON_WEST) codeDraft.clear();
            else if (key == SDL_SCANCODE_BACKSPACE && !codeDraft.empty()) codeDraft.pop_back();
            else if ((key == SDL_SCANCODE_V && (e.key.mod & SDL_KMOD_CTRL)) || pad == SDL_GAMEPAD_BUTTON_NORTH) {
                if (auto text = SDL_GetClipboardText()) {
                    typeCode(text);
                    SDL_free(text);
                }
            }
        } else if (key == SDL_SCANCODE_UP || pad == SDL_GAMEPAD_BUTTON_DPAD_UP) cheatRow = (cheatRow+2)%3;
        else if (key == SDL_SCANCODE_DOWN || pad == SDL_GAMEPAD_BUTTON_DPAD_DOWN) cheatRow = (cheatRow+1)%3;
        else if (select && cheatRow == 0) {
            editingCodes = true;
            codeDraft = codes;
        } else if (select && cheatRow == 1) action = SaveAction::ToggleCodes;
        else if (select) cheats = false;
        return false;
    }
    if (speedMenu) {
        handleSpeed(key,pad,select,back);
        return false;
    }
    if (pending != SaveAction::None) {
        handlePicker(e, select, back || pad == SDL_GAMEPAD_BUTTON_EAST);
        return false;
    }
    if (confirmRestart || confirmShortcut) {
        if (select) action = confirmRestart ? SaveAction::Restart : SaveAction::Shortcut;
        if (select || back || pad == SDL_GAMEPAD_BUTTON_EAST)
            confirmRestart = confirmShortcut = false;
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
            if (key == draft.speedKey) {
                notice = "Assigned to fast-forward. Choose another key.";
                return false;
            }
            if (row == rows + 1 && key != draft.exitKey && std::ranges::find(draft.keys,key) == draft.keys.end())
                draft.shotKey = key;
            else if (key == draft.shotKey) {
                notice = "Assigned to screenshot. Choose another key.";
                return false;
            }
            else if (row == rows && std::ranges::find(draft.keys, key) == draft.keys.end())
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
            if (pad == draft.exitPad || pad == draft.speedPad) {
                notice = "Assigned to a shortcut. Choose another button.";
                return false;
            }
            if (row == rows + 1 && std::ranges::find(draft.buttons,pad) == draft.buttons.end())
                draft.shotPad = pad;
            else if (row >= rows || pad == draft.shotPad) {
                notice = "Already assigned. Choose another button.";
                return false;
            }
            else bind(draft.buttons, order[row], pad);
            capturing = false;
        }
        return false;
    }
    if (back || pad == SDL_GAMEPAD_BUTTON_EAST || (page != 3 && select && row == resetRow + 1)) return true;
    if (key == SDL_SCANCODE_TAB || pad == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER ||
        pad == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) {
        bool previous = pad == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER ||
            (key == SDL_SCANCODE_TAB && (e.key.mod & SDL_KMOD_SHIFT));
        page = (page + (previous ? 3 : 1)) % 4;
        notice.clear();
        row = 0;
    } else if (page == 3) {
        return handleSaves(select,
            key == SDL_SCANCODE_UP || pad == SDL_GAMEPAD_BUTTON_DPAD_UP,
            key == SDL_SCANCODE_DOWN || pad == SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    } else if (key == SDL_SCANCODE_UP || pad == SDL_GAMEPAD_BUTTON_DPAD_UP) {
        row = (row + resetRow + 1) % (resetRow + 2);
    } else if (key == SDL_SCANCODE_DOWN || pad == SDL_GAMEPAD_BUTTON_DPAD_DOWN) {
        row = (row + 1) % (resetRow + 2);
    } else if (select && row >= rows && row < resetRow) {
        if (page) capturing = true;
        else confirmExit = true;
    } else if (select && row == resetRow) {
        Settings defaults(draft.isDS());
        if (page == 1) {
            draft.keys = defaults.keys;
            draft.exitKey = defaults.exitKey;
            draft.speedKey = defaults.speedKey;
            draft.shotKey = defaults.shotKey;
        } else if (page == 2) {
            draft.buttons = defaults.buttons;
            draft.exitPad = defaults.exitPad;
            draft.speedPad = defaults.speedPad;
            draft.shotPad = defaults.shotPad;
        }
        else {
            defaults.keys = draft.keys;
            defaults.buttons = draft.buttons;
            defaults.exitKey = draft.exitKey;
            defaults.exitPad = draft.exitPad;
            defaults.speedKey = draft.speedKey;
            defaults.speedPad = draft.speedPad;
            defaults.shotKey = draft.shotKey;
            defaults.shotPad = draft.shotPad;
            draft = defaults;
        }
    } else if (row < rows) {
        bool left = key == SDL_SCANCODE_LEFT || pad == SDL_GAMEPAD_BUTTON_DPAD_LEFT;
        bool right = key == SDL_SCANCODE_RIGHT || pad == SDL_GAMEPAD_BUTTON_DPAD_RIGHT;
        if (!page && row == 0 && select) {
            speedMenu = true;
            speedRow = 0;
            waitForCenter = true;
            notice.clear();
        } else if (!page && (left || right || select)) change(draft, row, left ? -1 : 1);
        else if (page && select) capturing = true;
    }
    return false;
}

namespace {
void badge(ui::Canvas& r, int x, int y, std::string label) {
    SDL_FRect box{float(x), float(y - 2), float(label.size() * 8 + 12), 12};
    r.color(133, 224, 178);
    r.outline(box);
    r.text(float(x + 6), float(y), label);
}

void glyph(ui::Canvas& r, SDL_GamepadType type, SDL_GamepadButton button, int x, int y) {
    auto label = SDL_GetGamepadButtonLabelForType(type, button);
    r.color(241, 245, 249);
    auto line = [&](int a, int b, int c, int d) {
        r.line(float(x + a), float(y + b), float(x + c), float(y + d));
    };
    switch (label) {
    case SDL_GAMEPAD_BUTTON_LABEL_CROSS:
        line(1,-2,13,10); line(13,-2,1,10); return;
    case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE:
        r.circle(float(x+1),float(y-2));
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
                r.color(133, 224, 178);
                r.fill(rect);
            } else {
                r.color(100, 118, 141);
                r.fill(rect);
            }
        };
        arm(SDL_GAMEPAD_BUTTON_DPAD_UP, 0, -1);
        arm(SDL_GAMEPAD_BUTTON_DPAD_DOWN, 0, 1);
        arm(SDL_GAMEPAD_BUTTON_DPAD_LEFT, -1, 0);
        arm(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, 1, 0);
        SDL_FRect center{float(x + 5), float(y + 2), 5, 5};
        r.color(70, 84, 105);
        r.fill(center);
        return;
    }
    bool ps = SDL_GetGamepadButtonLabelForType(type, SDL_GAMEPAD_BUTTON_SOUTH) == SDL_GAMEPAD_BUTTON_LABEL_CROSS;
    if (button == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) return badge(r,x,y,ps ? "L1" : "LB");
    if (button == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) return badge(r,x,y,ps ? "R1" : "RB");
    if (ps && button == SDL_GAMEPAD_BUTTON_START) {
        for (int offset : {0,4,8}) line(0,offset,14,offset);
        return;
    }
    if (ps && button == SDL_GAMEPAD_BUTTON_BACK) {
        line(0,1,4,8); line(7,-2,7,6); line(14,1,10,8);
        return;
    }
    if (ps && button == SDL_GAMEPAD_BUTTON_TOUCHPAD) {
        line(0,-2,20,-2); line(0,-2,2,10); line(20,-2,18,10); line(2,10,18,10);
        line(10,0,10,6); line(7,3,10,6); line(13,3,10,6);
        return;
    }
    if (button == SDL_GAMEPAD_BUTTON_LEFT_STICK) return badge(r,x,y,ps ? "L3" : "LS");
    if (button == SDL_GAMEPAD_BUTTON_RIGHT_STICK) return badge(r,x,y,ps ? "R3" : "RS");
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
    std::string open = controller ? (ps ? "Touchpad" : settings.leftStickFree() ? "Left stick" :
        settings.triggerSettings() ? "RT" : "F1") : "F1";
    std::string exit;
    if (!controller) exit = settings.exitKey == SDL_SCANCODE_ESCAPE ? "Esc" : SDL_GetScancodeName(settings.exitKey);
    else if (settings.effectiveExit(SDL_GamepadHasButton(pad,SDL_GAMEPAD_BUTTON_TOUCHPAD)) == Settings::rightTrigger)
        exit = ps ? "R2" : "RT";
    else if (settings.exitPad < 0) {
        if (settings.exitPad == Settings::leftTrigger) exit = ps ? "L2" : "LT";
        else exit = ps ? "R2" : "RT";
    }
    // Draw at output resolution so tiny GB frames don't enlarge the hint text.
    bool showSpeed = controller ? settings.speedPad != SDL_GAMEPAD_BUTTON_INVALID :
        settings.speedKey != SDL_SCANCODE_UNKNOWN;
    std::string speed;
    if (!controller) speed = SDL_GetScancodeName(settings.speedKey);
    else if (settings.speedPad == Settings::rightTrigger) speed = ps ? "R2" : "RT";
    else if (settings.speedPad == Settings::leftTrigger) speed = ps ? "L2" : "LT";
    int label = 30 + 8 * int(std::max({open.size(), exit.empty() ? size_t(14) : exit.size(),
        speed.empty() && showSpeed ? size_t(14) : speed.size()}));
    int width = label + (showSpeed ? 108 : controller ? 102 : 78);
    int height = showSpeed ? 66 : 46;
    float scale = std::min({std::max(1.f, SDL_floorf(area.h / 300.f)), area.w / (width + 16), area.h / (height + 16)});
    if (scale <= 0) return true;
    const int pixelWidth = std::max(1, int(SDL_roundf(width * scale)));
    const int pixelHeight = std::max(1, int(SDL_roundf(height * scale)));
    if (!panel || controller != cachedPad || type != cachedType ||
        panel->w != pixelWidth || panel->h != pixelHeight) {
        SDL_DestroyTexture(panel);
        panel = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, pixelWidth, pixelHeight);
        if (!panel) return false;
        cachedPad = controller;
        cachedType = type;
        if (!ui::paint(panel, scale, [&](ui::Canvas& canvas) {
            if (controller && ps) glyph(canvas,type,SDL_GAMEPAD_BUTTON_TOUCHPAD,8,9);
            else badge(canvas, 8, 9, open);
            if (exit.empty()) glyph(canvas, type, static_cast<SDL_GamepadButton>(settings.exitPad), 8, 29);
            else badge(canvas, 8, 29, exit);
            canvas.color(241, 245, 249);
            canvas.text(float(label), 9, "Settings");
            canvas.text(float(label), 29, controller ? "(Hold) Exit" : "Exit");
            if (showSpeed) {
                if (speed.empty()) glyph(canvas,type,static_cast<SDL_GamepadButton>(settings.speedPad),8,49);
                else badge(canvas,8,49,speed);
                canvas.color(241, 245, 249);
                canvas.text(float(label),49,"Fast-forward");
            }
        })) return false;
    }
    SDL_FRect dest{SDL_roundf(area.x + area.w - 8 * scale) - pixelWidth,
                   SDL_roundf(area.y + area.h - 8 * scale) - pixelHeight,
                   float(pixelWidth), float(pixelHeight)};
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

bool Menu::draw(SDL_Renderer* r, SDL_Gamepad* pad, SDL_Texture** cache) const {
    int w, h;
    if (!SDL_SetRenderLogicalPresentation(r, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED) ||
        !SDL_GetCurrentRenderOutputSize(r, &w, &h)) return false;
    if (w <= 0 || h <= 0) return true;
    float scale = cache ? std::min(w/510.f,h/370.f) : std::min(w/480.f,h/344.f);
    int width = std::max(1, int(SDL_roundf(480*scale)));
    int height = std::max(1, int(SDL_roundf(344*scale)));
    SDL_Texture* local = nullptr;
    auto& panel = cache ? *cache : local;
    if (!panel || panel->w != width || panel->h != height) {
        SDL_DestroyTexture(panel);
        panel = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, width, height);
        if (!panel) return false;
    }
    SDL_FRect dest{float((w-width)/2),float((h-height)/2),float(width),float(height)};
    bool ok = ui::paint(panel, scale, [&](ui::Canvas& canvas) {
        paint(canvas, pad);
    });
    if (!cache) ok = ok && SDL_SetRenderDrawColor(r,16,21,31,255) && SDL_RenderClear(r);
    ok = ok && SDL_SetTextureBlendMode(panel, SDL_BLENDMODE_BLEND) &&
        SDL_SetTextureAlphaMod(panel, cache ? 244 : 255) &&
        SDL_RenderTexture(r, panel, nullptr, &dest) && SDL_RenderPresent(r);
    if (local) SDL_DestroyTexture(local);
    return ok;
}

void Menu::paint(ui::Canvas& r, SDL_Gamepad* pad) const {
    auto type = pad ? SDL_GetGamepadType(pad) : SDL_GAMEPAD_TYPE_PS5;
    const int rows = page ? int(draft.keys.size()) : optionCount(draft);
    const int resetRow = rows + (page ? 2 : 1);
    auto text = [&r](int x, int y, std::string line, bool mint = false) {
        if (mint) r.color(133, 224, 178);
        else r.color(241, 245, 249);
        r.text(float(x), float(y), line);
    };
    if (cheats) {
        text(24,18,"Cheat codes   /   Profile " + std::to_string(profile),true);
        text(380,18,codesEnabled ? "Enabled" : "Off",codesEnabled);
        const auto& buffer = editingCodes ? codeDraft : codes;
        auto tail = buffer.size() > 180 ? "..."+buffer.substr(buffer.size()-177) : buffer;
        if (editingCodes) tail += "_";
        if (tail.empty()) tail = "No saved codes";
        for (int i=0; i*48<int(tail.size()); ++i) text(24,54+i*17,tail.substr(i*48,48));
        if (editingCodes) {
            text(24,154,draft.isDS() ? "DS Action Replay: 16 hex digits per line." :
                "Type or paste codes. Use + between lines.");
            text(24,180,"Save an empty field to remove all codes.");
            text(24,205,"Editing switches active codes off.");
            if (gamepad) {
                glyph(r,type,SDL_GAMEPAD_BUTTON_NORTH,24,232);
                text(54,232,"Paste");
                glyph(r,type,SDL_GAMEPAD_BUTTON_WEST,184,232);
                text(214,232,"Clear");
            } else text(24,232,"Ctrl+V   Paste     Del   Clear     Backspace   Erase");
        } else {
            const char* rows[]{"Edit codes",codesEnabled ? "Disable codes" : "Enable for this session","Back"};
            for (int i=0;i<3;++i) text(24,148+i*23,std::string(cheatRow == i ? "> " : "  ")+rows[i],i == cheatRow);
            text(24,232,"Back up first. Codes can damage game progress.");
            text(24,250,"Disabling cannot undo changes already made.");
        }
        text(24,278,notice.substr(0,53),true);
        if (gamepad) {
            glyph(r,type,SDL_GAMEPAD_BUTTON_SOUTH,24,313);
            glyph(r,type,SDL_GAMEPAD_BUTTON_EAST,314,313);
        } else { badge(r,24,313,"Enter"); badge(r,314,313,"Esc"); }
        text(86,313,editingCodes ? "Save" : "Select");
        text(364,313,editingCodes ? "Cancel" : "Back");
        return;
    }
    if (speedMenu) {
        text(24,20,"Playback   /   Fast-forward",true);
        for (int i = 0; i < 7; ++i) {
            int y = 62 + i * 28;
            if (i == speedRow) {
                SDL_FRect bar{18.f,float(y-5),444.f,18.f};
                r.color(35, 52, 65);
                r.fill(bar);
                text(24,y,">",true);
            }
            text(44,y,speedRows[i],i == speedRow);
            std::string value;
            if (capturing && i == speedRow) value = "Press a binding...";
            else if (i == 0) value = draft.speedLabel();
            else if (i == 1) value = draft.toggleSpeed ? "Toggle" : "Hold";
            else if (i == 2) value = !draft.speedAudio || !draft.speedSteps ? "Muted" :
                                    draft.keepPitch ? "Keep pitch" : "Accelerated";
            else if (i == 3) value = draft.speedIndicator ? "On" : "Off";
            else if (i == 4) value = draft.speedKey ? SDL_GetScancodeName(draft.speedKey) : "Unassigned";
            else if (i == 5) {
                if (draft.speedPad == Settings::rightTrigger) badge(r,280,y,"R2");
                else if (draft.speedPad == Settings::leftTrigger) badge(r,280,y,"L2");
                else if (draft.speedPad >= 0) glyph(r,type,static_cast<SDL_GamepadButton>(draft.speedPad),280,y);
                else value = "Unassigned";
            }
            text(280,y,value.substr(0,22),i == speedRow);
        }
        text(24,270,!notice.empty() ? notice : "1.5x to 8x in 0.5x steps. Unlimited mutes audio.",true);
        if (gamepad) {
            glyph(r,type,SDL_GAMEPAD_BUTTON_SOUTH,24,313);
            if (capturing) badge(r,342,313,draft.leftStickFree() ? "L3" : "Esc");
            else glyph(r,type,SDL_GAMEPAD_BUTTON_EAST,342,313);
        } else {
            badge(r,24,313,"Enter");
            badge(r,342,313,"Esc");
        }
        text(88,313,"Select");
        text(392,313,"Back");
        return;
    }
    text(24, 16, "ROMGARDEN    /    PAUSED", true);
    text(392, 16, gamepad ? "Gamepad" : "Keyboard");
    if (gamepad) {
        glyph(r, type, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, 24, 42);
        glyph(r, type, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, 428, 42);
    } else {
        badge(r, 20, 42, "Shift+Tab");
        badge(r, 424, 42, "Tab");
    }
    int tabX = 119;
    for (int position = 0; position < 4; ++position) {
        int i = (position + 3) % 4; // Saves, Playback, Keyboard, Gamepad
        int width = int(SDL_strlen(pages[i])) * 8;
        text(tabX, 42, pages[i], page == i);
        if (page == i) r.line(float(tabX), 53, float(tabX + width), 53);
        tabX += width + 20;
    }
    if (page == 3) {
        text(24, 72, "Playing   " + std::to_string(profile) + " / " + names[profile], true);
        for (int i = 0; i < int(std::size(saveRows)); ++i) {
            int y = 92 + i * 15;
            if (row == i) {
                SDL_FRect bar{18.f, float(y - 4), 444.f, 16.f};
                r.color(35, 52, 65);
                r.fill(bar);
                text(24, y, ">", true);
            }
            text(42, y, saveRows[i], row == i);
            if (i == 0 || i == 1 || i == 3 || i == 4 || i == 8) text(434, y, ">", row == i);
        }
    }
    for (int i = 0; page != 3 && i < resetRow + 2; ++i) {
        int y = 64 + i * (page ? (draft.isDS() ? 13 : 15) : draft.isDS() ? 12 : 14);
        if (row == i) {
            SDL_FRect bar{18.f, float(y - 4), 444.f, 16.f};
            r.color(35, 52, 65);
            r.fill(bar);
            text(24, y, ">", true);
        }
        if (page && i == rows + 1) {
            text(42,y,"Take screenshot",row == i);
            if (capturing && row == i) text(280,y,"Press input",true);
            else if (page == 1) text(280,y,draft.shotKey ? SDL_GetScancodeName(draft.shotKey) : "Unassigned",row == i);
            else if (draft.shotPad >= 0) glyph(r,type,draft.shotPad,280,y);
            else text(280,y,"Unassigned",row == i);
            continue;
        }
        text(42, y, i == rows ? (page == 2 ? "Exit game (hold)" : "Exit game") : i == resetRow ? "Reset this page" : i == resetRow + 1 ?
            "Save and exit" : page ? actions[order[i]] : options[i], row == i);
        if (i == rows && page) {
            if (row == i && capturing) text(280,y,"Press a binding...",true);
            else if (page == 1) text(280,y,SDL_GetScancodeName(draft.exitKey),row == i);
            else if (pad && !SDL_GamepadHasButton(pad,SDL_GAMEPAD_BUTTON_TOUCHPAD) &&
                     draft.effectiveExit(false) == Settings::rightTrigger) badge(r,280,y,"RT");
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
        if (!page && i == 1) {
            float level = 120.f * draft.volume / 100.f;
            SDL_FRect track{280, float(y + 2), 120, 4};
            r.color(78, 96, 114);
            r.fill(track);
            track.w = level;
            if (draft.muted) r.color(145, 156, 171);
            else r.color(133, 224, 178);
            r.fill(track);
            SDL_FRect thumb{278 + level, float(y - 1), 4, 10};
            r.color(241, 245, 249);
            r.fill(thumb);
            text(448 - int(value.size()) * 8, y, value, row == i);
        } else text(280, y, value.substr(0, 22), row == i);
    }
    if (pending != SaveAction::None) {
        r.color(16, 21, 31);
        r.clear();
        auto prompt = [&](int x, int y, SDL_GamepadButton button, const char* key, const char* label) {
            if (gamepad) glyph(r,type,button,x,y);
            else badge(r,x,y,key);
            text(x + (gamepad ? 30 : 62),y,label);
        };
        if (confirmState) {
            const bool store = pending == SaveAction::Store;
            const bool empty = stateTimes[slot] == "Empty";
            text(32,86,store ? (empty ? "Save state?" : "Overwrite save state?") : "Load state?",true);
            text(32,124,"Profile " + std::to_string(profile) + " / " + names[profile]);
            text(32,148,(slot ? "Slot " + std::to_string(slot) : "Quick") + " / " + stateTimes[slot],true);
            text(32,190,store ? (empty ? "Capture this moment in the selected slot." :
                "The previous state in this slot will be lost.") : "Current unsaved progress will be lost.");
            prompt(32,262,SDL_GAMEPAD_BUTTON_SOUTH,"Enter",store ? "Save" : "Load");
            prompt(300,262,SDL_GAMEPAD_BUTTON_EAST,"Esc","Cancel");
            return;
        }
        if (confirmSwitch) {
            text(32, 86, "Switch profile?", true);
            text(32, 124, "Current   " + std::to_string(profile) + " / " + names[profile]);
            text(32, 148, "Switch to " + std::to_string(target) + " / " +
                (names[target].empty() ? "New profile" : names[target]), true);
            text(32, 190, "The game will restart.");
            text(32, 208, "Unsaved progress will be lost.");
            prompt(32,262,SDL_GAMEPAD_BUTTON_SOUTH,"Enter","Confirm");
            prompt(300,262,SDL_GAMEPAD_BUTTON_EAST,"Esc","Cancel");
            return;
        }
        if (renaming) {
            text(24, 22, "Rename profile " + std::to_string(target), true);
            text(24, 54, editName + (editName.size() < 22 ? "_" : ""));
            text(375,54,std::to_string(editName.size()) + " / 22");
            for (int i = 0; i < 40; ++i) {
                int x = 44 + (i % 10) * 43, y = 100 + (i / 10) * 32;
                if (i == character) {
                    SDL_FRect box{float(x - 12),float(y - 8),32,24};
                    r.color(39, 71, 78);
                    r.fill(box);
                }
                if (i == 36) text(x - 8,y,"SPC",i == character);
                else text(x,y,std::string(1,characterAt(i,lowercase)),i == character);
            }
            if (gamepad) {
                prompt(24,244,SDL_GAMEPAD_BUTTON_SOUTH,"","Add");
                prompt(158,244,SDL_GAMEPAD_BUTTON_NORTH,"","Delete");
                glyph(r,type,SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,310,244);
                text(352,244,"Case");
                glyph(r,type,SDL_GAMEPAD_BUTTON_START,24,314);
                text(106,314,"Save name");
            } else {
                text(24,244,"Type a name. Backspace deletes a character.");
                prompt(24,314,SDL_GAMEPAD_BUTTON_START,"Enter","Save name");
            }
            text(24,278,notice.empty() ? "Use up to 22 characters." : notice,true);
            prompt(316,314,SDL_GAMEPAD_BUTTON_EAST,"Esc","Cancel");
            return;
        }
        bool profiles = pending == SaveAction::Switch;
        bool restore = pending == SaveAction::Recover;
        bool store = pending == SaveAction::Store;
        text(24, 19, profiles ? "Switch profile" : restore ? "Restore backup" :
            store ? "Save state" : "Load state", true);
        if (profiles) prompt(315,19,SDL_GAMEPAD_BUTTON_WEST,"F2","Rename");
        else text(226,19,names[profile]);
        int count = profiles ? 9 : restore ? int(backups.size()) : 10;
        int selected = profiles ? target - 1 : restore ? backupIndex : slot;
        int first = std::clamp(selected - 4, 0, std::max(0, count - 10));
        for (int i = first; i < std::min(count, first + 10); ++i) {
            int y = 54 + (i - first) * 20;
            bool highlight = selected == i;
            if (highlight) {
                SDL_FRect bar{18.f,float(y-5),444.f,18.f};
                r.color(35, 52, 65);
                r.fill(bar);
                text(24,y,">",true);
            }
            if (profiles) {
                text(44,y,std::to_string(i+1),highlight);
                text(80,y,names[i+1].empty() ? "New profile" : names[i+1],highlight);
                if (profile == i+1) text(376,y,"Playing",true);
            } else if (restore) {
                text(44,y,backups[i].substr(0,28),highlight);
                if (highlight) text(333,y,std::to_string(i+1)+" / "+std::to_string(count));
            } else {
                text(44,y,i ? "Slot " + std::to_string(i) : "Quick",highlight);
                text(244,y,stateTimes[i],highlight);
            }
        }
        std::string help;
        if (profiles) help = target == profile ? "Choose another profile to switch." : "Switching restarts the game. Save in-game first.";
        else if (restore) help = "Back up current progress, restore and restart.";
        else if (store) help = stateTimes[slot] == "Empty" ? "Save this moment in the selected slot." :
            "Confirm to overwrite the selected state.";
        else help = stateTimes[slot] == "Empty" ? "Choose a slot with a saved state." : "Loading replaces the current session.";
        text(24,267,notice.empty() ? help : notice.substr(0,53),true);
        prompt(24,313,SDL_GAMEPAD_BUTTON_SOUTH,"Enter",restore ? "Confirm" : "Select");
        prompt(315,313,SDL_GAMEPAD_BUTTON_EAST,"Esc","Cancel");
        return;
    }
    if (confirmExit || confirmRestart || confirmShortcut) {
        r.color(16, 21, 31);
        r.clear();
        text(48,122,confirmRestart ? "Restart this game?" :
            confirmShortcut ? "Create a desktop shortcut?" : "Exit game?",true);
        text(48,148,confirmShortcut ? "Launch this game with profile " + std::to_string(profile) + "." :
            confirmRestart ? "Unsaved game progress will be lost." : "Unsaved progress and settings will be lost.");
        if (gamepad) {
            glyph(r,type,SDL_GAMEPAD_BUTTON_SOUTH,48,186);
            glyph(r,type,SDL_GAMEPAD_BUTTON_EAST,280,186);
        } else {
            badge(r,48,186,"Enter");
            badge(r,280,186,"Esc");
        }
        text(114,186,confirmShortcut ? "Create" : confirmRestart ? "Restart" : "Exit game");
        text(332,186,"Cancel");
        return;
    }
    if (notice.starts_with("State saved to ")) {
        r.color(31,60,54);
        SDL_FRect banner{18,273,444,26};
        r.fill(banner);
        r.color(133,224,178);
        SDL_FRect edge{18,273,3,26};
        r.fill(edge);
        text(28,282,notice.substr(0,53),true);
    }
    else if (!notice.empty()) text(24, 282, notice.substr(0,53), true);
    else if (disconnected) text(24, 282, pad ? "Reconnected. Resume when ready." :
        "Controller lost. Resume with keyboard or reconnect.", true);
    else if (page == 3) {
        constexpr const char* help[] = {
            "Capture this exact moment in a state slot.", "Return to a moment saved in a state slot.",
            "Copy the progress saved through the game menu.", "Restart from an earlier in-game save.",
            "Choose a playthrough or rename a profile.",
            "Save the game image without menu graphics.", "View this game's screenshots in File Explorer.",
            "Open this game and profile directly from Windows.",
            "Edit or enable codes for this profile.",
            "Reboot with the current in-game save.", "Close the Player.",
            "Return to gameplay."};
        text(24,282,draft.isDS() && row == 8 ? "Edit DS Action Replay codes for this profile." : help[row],true);
    }
    else if (!page && draft.isDS() && row >= 12 && row <= 14)
        text(24,282,"This game only. F2 swaps screens during play.",true);
    else if (page && row == rows + 1) text(24,282,"Capture the game image without pausing.",true);
    else if (page && row == rows) text(24,282,page == 2 ? "Hold for 1 second to open the exit prompt." :
        "Press during gameplay to open the exit prompt.",true);
    else if (page && draft.isDS()) text(24,282,page == 2 ?
        "Stylus: Right stick + unassigned L2." : "F2: Swap screens    F3: Hold to blow into mic",true);
    else if (page) text(24, 282, "Assigning a used button swaps the two bindings.", true);
    if (capturing) {
        badge(r, 24, 317, gamepad && draft.leftStickFree() ? "L3" : "Esc");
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
    return;
}
