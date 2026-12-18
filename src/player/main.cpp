#include "player.hpp"
#include "save.hpp"
#define SDL_MAIN_HANDLED
#include <SDL3/SDL_main.h>
#include <fstream>
#include <iostream>
#include <vector>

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
    auto game = Save::gameFolder(root, rom);
    Save save(game, Save::selected(game), core.version());
    save.restore(core.saveRam());
    save.remember();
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
            if (player.menu.active) check(player.menu.draw(player.renderer, player.pad));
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
