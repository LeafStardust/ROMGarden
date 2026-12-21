#pragma once
#include <SDL3/SDL.h>
#include <filesystem>

namespace shortcuts {
using Path = std::filesystem::path;
void setIcon(SDL_Window* window, const Path& game, const Path& rom);
Path desktop();
void openFolder(const Path& directory);
Path create(const Path& destination, const Path& rom, const Path& game, int profile);
}
