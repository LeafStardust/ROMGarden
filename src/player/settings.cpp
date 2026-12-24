#include "settings.hpp"
#define NOMINMAX
#include <windows.h>
#include <nlohmann/json.hpp>
#include <fstream>
#include <set>
#include <algorithm>

namespace fs = std::filesystem;
using Json = nlohmann::json;

namespace {
constexpr const char* actions[DsCount] = {"B","Select","Start","Up","Down","Left","Right","A","L","R","X","Y"};

void require(bool condition) {
    if (!condition) throw std::runtime_error("Invalid setting");
}

int number(const Json& j, const char* name, int min, int max) {
    auto& value = j.at(name);
    require(value.is_number_integer() && value >= min && value <= max);
    return value.get<int>();
}
}

DsDisplay DsDisplay::load(const fs::path& path) {
    std::ifstream in(path);
    if (!in) return {};
    try {
        auto j = Json::parse(in);
        return {number(j,"layout",0,4),number(j,"gap",0,32),j.at("swap").get<bool>()};
    } catch (const std::exception&) { return {}; }
}

static void writeSettings(const fs::path& file, const Json& j);
void DsDisplay::save(const fs::path& file) const {
    writeSettings(file,{{"layout",layout},{"gap",gap},{"swap",swap}});
}

Settings Settings::load(const fs::path& file, bool ds) {
    Settings s(ds);
    if (!fs::exists(file)) return s;
    try {
        std::ifstream input(file);
        auto j = Json::parse(input);
        number(j, "version", 1, 1);
        s.volume = number(j, "volume", 0, 100);
        if (j.contains("startupHints")) j.at("startupHints").get_to(s.startupHints);
        // Both previous non-windowed choices now mean desktop fullscreen.
        s.display = number(j, "display", 0, 2) != 0;
        s.deadzone = number(j, "deadzone", 5, 95);
        j.at("muted").get_to(s.muted);
        j.at("integerScale").get_to(s.integerScale);
        j.at("pauseBackground").get_to(s.pauseBackground);
        j.at("muteBackground").get_to(s.muteBackground);
        j.at("pauseMinimized").get_to(s.pauseMinimized);
        j.at("pauseDisconnect").get_to(s.pauseDisconnect);
        j.at("stick").get_to(s.stick);
        for (size_t i = 0; i < s.keys.size(); ++i) {
            s.keys[i] = static_cast<SDL_Scancode>(number(j.at("keyboard"), actions[i], 1, SDL_SCANCODE_COUNT-1));
            s.buttons[i] = static_cast<SDL_GamepadButton>(number(j.at("gamepad"), actions[i], 0, SDL_GAMEPAD_BUTTON_COUNT-1));
            require(!reserved(s.keys[i]) && !reserved(s.buttons[i]) && *SDL_GetScancodeName(s.keys[i]));
        }
        require(std::set(s.keys.begin(), s.keys.end()).size() == s.keys.size());
        require(std::set(s.buttons.begin(), s.buttons.end()).size() == s.buttons.size());
        if (j.contains("exitKey")) s.exitKey = static_cast<SDL_Scancode>(
            number(j, "exitKey", 1, SDL_SCANCODE_COUNT-1));
        if (j.contains("exitPad")) s.exitPad = number(j, "exitPad", Settings::rightTrigger, SDL_GAMEPAD_BUTTON_COUNT-1);
        require(s.exitKey != SDL_SCANCODE_F1 && *SDL_GetScancodeName(s.exitKey) &&
            std::ranges::find(s.keys, s.exitKey) == s.keys.end());
        if (!j.contains("touchpadExitLayout") && s.exitPad == leftTrigger)
            s.exitPad = SDL_GAMEPAD_BUTTON_TOUCHPAD;
        require(s.exitPad == SDL_GAMEPAD_BUTTON_TOUCHPAD || s.exitPad == Settings::leftTrigger || s.exitPad == Settings::rightTrigger ||
            (s.exitPad >= 0 && !reserved(static_cast<SDL_GamepadButton>(s.exitPad)) &&
             std::ranges::find(s.buttons, s.exitPad) == s.buttons.end()));
        if (j.contains("speedSteps")) {
            s.speedSteps = number(j, "speedSteps", 0, 16);
            require(!s.speedSteps || s.speedSteps >= 3);
            s.speedKey = static_cast<SDL_Scancode>(number(j, "speedKey", 0, SDL_SCANCODE_COUNT-1));
            s.speedPad = number(j, "speedPad", rightTrigger, SDL_GAMEPAD_BUTTON_COUNT-1);
            j.at("toggleSpeed").get_to(s.toggleSpeed);
            j.at("speedAudio").get_to(s.speedAudio);
            if (j.contains("keepPitch")) j.at("keepPitch").get_to(s.keepPitch);
            j.at("speedIndicator").get_to(s.speedIndicator);
        }
        // Never take over an existing gameplay or exit binding during an upgrade.
        if (reserved(s.speedKey) || s.speedKey == s.exitKey ||
            std::ranges::find(s.keys, s.speedKey) != s.keys.end()) s.speedKey = SDL_SCANCODE_UNKNOWN;
        if (s.speedPad == s.exitPad || (s.speedPad >= 0 && reserved(static_cast<SDL_GamepadButton>(s.speedPad))) ||
            std::ranges::find(s.buttons, s.speedPad) != s.buttons.end()) s.speedPad = SDL_GAMEPAD_BUTTON_INVALID;
        if (j.contains("shotKey")) s.shotKey = static_cast<SDL_Scancode>(
            number(j, "shotKey", 0, SDL_SCANCODE_COUNT-1));
        if (j.contains("shotPad")) s.shotPad = static_cast<SDL_GamepadButton>(
            number(j, "shotPad", SDL_GAMEPAD_BUTTON_INVALID, SDL_GAMEPAD_BUTTON_COUNT-1));
        if (reserved(s.shotKey) || s.shotKey == s.exitKey || s.shotKey == s.speedKey ||
            std::ranges::find(s.keys, s.shotKey) != s.keys.end()) s.shotKey = SDL_SCANCODE_UNKNOWN;
        if (reserved(s.shotPad) || s.shotPad == s.exitPad || s.shotPad == s.speedPad ||
            std::ranges::find(s.buttons, s.shotPad) != s.buttons.end()) s.shotPad = SDL_GAMEPAD_BUTTON_INVALID;
        if (!j.contains("stickSpeedLayout") && s.speedPad == rightTrigger && s.leftStickFree())
            s.speedPad = SDL_GAMEPAD_BUTTON_LEFT_STICK;
        return s;
    } catch (const std::exception&) {
        throw std::runtime_error("Cannot read Config/" + file.filename().string() + ". Move it aside to restore defaults.");
    }
}

void Settings::save(const fs::path& file) const {
    Json j = {{"version",1}, {"volume",volume}, {"display",display}, {"deadzone",deadzone},
        {"muted",muted}, {"integerScale",integerScale}, {"pauseBackground",pauseBackground},
        {"muteBackground",muteBackground}, {"pauseMinimized",pauseMinimized},
        {"pauseDisconnect",pauseDisconnect}, {"stick",stick}};
    for (size_t i = 0; i < keys.size(); ++i) {
        j["keyboard"][actions[i]] = int(keys[i]);
        j["gamepad"][actions[i]] = int(buttons[i]);
    }
    j["exitKey"] = int(exitKey);
    j["startupHints"] = startupHints;
    j["exitPad"] = exitPad;
    j["speedSteps"] = speedSteps;
    j["speedKey"] = int(speedKey);
    j["stickSpeedLayout"] = true;
    j["touchpadExitLayout"] = true;
    j["speedPad"] = speedPad;
    j["shotKey"] = int(shotKey);
    j["shotPad"] = int(shotPad);
    j["toggleSpeed"] = toggleSpeed;
    j["speedAudio"] = speedAudio;
    j["keepPitch"] = keepPitch;
    j["speedIndicator"] = speedIndicator;
    writeSettings(file,j);
}
static void writeSettings(const fs::path& file, const Json& j) {
    fs::create_directories(file.parent_path());
    auto temp = file;
    temp += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    out << j.dump(2) << '\n';
    out.close();
    if (!out || !MoveFileExW(temp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        throw std::runtime_error("Could not save settings. Check folder permissions.");
}
