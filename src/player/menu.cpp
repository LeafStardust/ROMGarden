#include "menu.hpp"
#include <algorithm>

namespace {
constexpr const char* pages[] = {"Playback", "Keyboard", "Gamepad"};
constexpr const char* options[] = {
    "Volume", "Mute", "Display", "Integer scaling", "Pause unfocused",
    "Mute unfocused", "Pause minimized", "Pause on disconnect", "Left stick", "Stick deadzone"};
constexpr const char* actions[] = {"B", "Select", "Start", "Up", "Down", "Left", "Right", "A", "L", "R"};
constexpr const char* modes[] = {"Windowed", "Borderless", "Fullscreen"};
constexpr int rows = Count;
static_assert(std::size(options) == rows);

template<class T> void bind(std::array<T, Count>& values, int row, T value) {
    auto found = std::find(values.begin(), values.end(), value);
    if (found != values.end()) *found = values[row];
    values[row] = value;
}

void change(Settings& s, int row, int direction) {
    switch (row) {
    case 0: s.volume = std::clamp(s.volume + direction * 5, 0, 100); break;
    case 1: s.muted = !s.muted; break;
    case 2: s.display = (s.display + direction + 3) % 3; break;
    case 3: s.integerScale = !s.integerScale; break;
    case 4: s.pauseBackground = !s.pauseBackground; break;
    case 5: s.muteBackground = !s.muteBackground; break;
    case 6: s.pauseMinimized = !s.pauseMinimized; break;
    case 7: s.pauseDisconnect = !s.pauseDisconnect; break;
    case 8: s.stick = !s.stick; break;
    case 9: s.deadzone = std::clamp(s.deadzone + direction * 5, 5, 95); break;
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
    default: return std::to_string(s.deadzone) + "%";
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
    capturing = false;
    disconnected = lostPad;
}

bool Menu::handle(const SDL_Event& e) {
    auto key = e.type == SDL_EVENT_KEY_DOWN ? e.key.scancode : SDL_SCANCODE_UNKNOWN;
    auto pad = e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ?
        static_cast<SDL_GamepadButton>(e.gbutton.button) : SDL_GAMEPAD_BUTTON_INVALID;
    if (e.type == SDL_EVENT_KEY_DOWN && e.key.repeat) return false;
    bool back = key == SDL_SCANCODE_ESCAPE || reserved(pad) || key == SDL_SCANCODE_F1;
    if (capturing) {
        if (back) capturing = false;
        else if (page == 1 && key != SDL_SCANCODE_UNKNOWN && *SDL_GetScancodeName(key)) {
            bind(draft.keys, row, key);
            capturing = false;
        } else if (page == 2 && pad != SDL_GAMEPAD_BUTTON_INVALID) {
            bind(draft.buttons, row, pad);
            capturing = false;
        }
        return false;
    }
    bool select = key == SDL_SCANCODE_RETURN || pad == SDL_GAMEPAD_BUTTON_SOUTH;
    if (back || pad == SDL_GAMEPAD_BUTTON_EAST || (select && row == rows + 1)) return true;
    if (key == SDL_SCANCODE_TAB || pad == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER ||
        pad == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) {
        page = (page + (pad == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER ? 2 : 1)) % 3;
        row = 0;
    } else if (key == SDL_SCANCODE_UP || pad == SDL_GAMEPAD_BUTTON_DPAD_UP) {
        row = (row + rows + 1) % (rows + 2);
    } else if (key == SDL_SCANCODE_DOWN || pad == SDL_GAMEPAD_BUTTON_DPAD_DOWN) {
        row = (row + 1) % (rows + 2);
    } else if (select && row == rows) {
        Settings defaults;
        if (page == 1) draft.keys = defaults.keys;
        else if (page == 2) draft.buttons = defaults.buttons;
        else {
            defaults.keys = draft.keys;
            defaults.buttons = draft.buttons;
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

bool Menu::draw(SDL_Renderer* r, bool connected) const {
    if (!SDL_SetRenderLogicalPresentation(r, 480, 344, SDL_LOGICAL_PRESENTATION_LETTERBOX) ||
        !SDL_SetRenderDrawColor(r, 16, 21, 31, 255) || !SDL_RenderClear(r)) return false;
    auto text = [r](int x, int y, std::string line, bool mint = false) {
        if (mint) SDL_SetRenderDrawColor(r, 133, 224, 178, 255);
        else SDL_SetRenderDrawColor(r, 241, 245, 249, 255);
        SDL_RenderDebugText(r, float(x), float(y), line.c_str());
    };
    text(24, 16, "ROMGARDEN    /    PAUSED", true);
    text(312, 16, connected ? "Gamepad connected" : "Keyboard");
    for (int i = 0; i < 3; ++i)
        text(24 + i * 150, 42, std::string(page == i ? "> " : "  ") + pages[i], page == i);
    for (int i = 0; i < rows + 2; ++i) {
        int y = 68 + i * 17;
        if (row == i) {
            SDL_FRect bar{18.f, float(y - 4), 444.f, 16.f};
            SDL_SetRenderDrawColor(r, 35, 52, 65, 255);
            SDL_RenderFillRect(r, &bar);
            text(24, y, ">", true);
        }
        text(42, y, i == rows ? "Reset this page" : i == rows + 1 ?
            "Save and resume" : page ? actions[i] : options[i], row == i);
        if (i >= rows) continue;
        std::string value;
        if (capturing && row == i) value = "Press a binding...";
        else if (page == 1) value = SDL_GetScancodeName(draft.keys[i]);
        else if (page == 2) {
            auto name = SDL_GetGamepadStringForButton(draft.buttons[i]);
            value = name ? name : "Unknown";
            if (draft.buttons[i] == SDL_GAMEPAD_BUTTON_SOUTH) value += " / Cross";
            if (draft.buttons[i] == SDL_GAMEPAD_BUTTON_EAST) value += " / Circle";
        } else value = option(draft, i);
        text(280, y, value.substr(0, 22), row == i);
    }
    if (!notice.empty()) text(24, 282, notice, true);
    else if (disconnected) text(24, 282, connected ? "Reconnected. Resume when ready." :
        "Controller lost. Resume with keyboard or reconnect.", true);
    else if (page) text(24, 282, "Assigning a used button swaps the two bindings.", true);
    text(24, 304, "Tab / L1 R1   Pages     Arrows / D-pad   Adjust");
    text(24, 322, capturing ? "Esc / touchpad   Cancel binding" :
        "Enter / Cross   Select     Esc / Circle   Save & play");
    return SDL_RenderPresent(r);
}
