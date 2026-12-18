#pragma once
#include "settings.hpp"
#include <string>

struct Menu {
    bool active{}, disconnected{}, capturing{}, gamepad{};
    int page{}, row{};
    Settings draft;
    std::string notice;

    void open(const Settings& settings, bool lostPad = false);
    // Returns true when the user chooses Save and resume.
    bool handle(const SDL_Event& event);
    bool draw(SDL_Renderer* renderer, SDL_Gamepad* pad) const;
};
