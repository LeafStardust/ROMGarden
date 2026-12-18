#include "player.hpp"
#include "save.hpp"
#define SDL_MAIN_HANDLED
#include <SDL3/SDL_main.h>
#include <fstream>
#include <iostream>
#include <memory>
#include <utility>
#include <vector>

void play(const fs::path& path, bool test, int profile) {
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
    const auto dll = root / "Cores/mgba_libretro.dll";
    auto core = std::make_unique<Core>(dll, player);
    auto timing = core->load(rom);
    const size_t capacity = core->saveRam().size();
    auto game = Save::gameFolder(root, rom);
    auto save = std::make_unique<Save>(game, profile ? profile : Save::selected(game), core->version());
    try {
        save->restore(core->saveRam());
    } catch (const std::exception&) {
        if (test) throw;
        auto name = save->latestUsable(capacity);
        if (name.empty()) throw;
        auto message = "Cannot read the in-game save for profile " + std::to_string(save->profile) +
            ".\nRestore the verified backup from " + name.substr(0,19) +
            "?\nThe current file must be preserved before restoring.";
        const SDL_MessageBoxButtonData buttons[] = {
            {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT | SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 0, "Cancel"},
            {0, 1, "Restore backup"}};
        SDL_MessageBoxData dialog{SDL_MESSAGEBOX_WARNING, nullptr, "Recover in-game save",
            message.c_str(), 2, buttons, nullptr};
        int choice = 0;
        if (!SDL_ShowMessageBox(&dialog, &choice) || choice != 1) return;
        save->recover(name, capacity);
        save->restore(core->saveRam());
    }
    save->remember();
    auto& menu = player.menu;
    menu.profile = menu.target = save->profile;
    auto title = path.stem().u8string();
    player.open(reinterpret_cast<const char*>(title.c_str()), timing, test);
    auto interval = static_cast<Uint64>(1e9 / timing.fps);
    auto next = SDL_GetTicksNS();
    int frames = 0;
    auto checkpoint = next;
    bool refresh = true;
    while (player.poll()) {
        if (player.paused) {
            if (checkpoint != 0) {
                save->flush(core->saveRam());
                checkpoint = 0;
                refresh = true;
            }
            auto action = std::exchange(menu.action, SaveAction::None);
            bool restart = false;
            try {
                if (action == SaveAction::Rename) {
                    save->renameProfile(menu.target, menu.editName);
                    menu.notice = "Profile name saved.";
                } else if (action == SaveAction::Switch) {
                    // Lock and validate the destination while the original session is still intact.
                    auto target = std::make_unique<Save>(game, menu.target, core->version());
                    std::vector<char> scratch(capacity);
                    target->restore(scratch);
                    target->remember();
                    save = std::move(target);
                    restart = true;
                } else if (action == SaveAction::Recover) {
                    save->recover(menu.backups.at(menu.backupIndex), capacity);
                    restart = true;
                } else if (action == SaveAction::Backup) {
                    save->backup();
                    menu.notice = "In-game save backed up and verified.";
                } else if (action == SaveAction::Store) {
                    save->writeState(menu.slot, core->snapshot());
                    menu.notice = "State saved.";
                } else if (action == SaveAction::Load) {
                    auto state = save->readState(menu.slot);
                    auto before = core->snapshot();
                    save->protect();
                    if (!core->loadState(state)) {
                        if (!core->loadState(before)) {
                            core.reset();
                            throw std::runtime_error("Cannot restore session. Restart the Player.");
                        }
                        throw std::runtime_error("Core rejected this state.");
                    }
                    player.resume();
                    next = SDL_GetTicksNS();
                }
                if (!restart && menu.active && menu.page == 3 &&
                    (refresh || action != SaveAction::None)) {
                    refresh = false;
                    for (int i = 0; i < 10; ++i) {
                        menu.stateTimes[i] = save->stateTime(i);
                        if (i) menu.names[i] = save->profileName(i);
                    }
                    menu.backups = save->backups();
                    menu.backupIndex = 0;
                }
            } catch (const std::exception& e) {
                if (!core) throw;
                menu.notice = e.what();
            }
            if (restart) {
                // Unload all mGBA globals before opening another profile.
                core.reset();
                core = std::make_unique<Core>(dll, player);
                core->load(rom);
                save->restore(core->saveRam());
                menu.profile = menu.target = save->profile;
                menu.backups.clear();
                menu.backupIndex = 0;
                refresh = true;
                std::ranges::fill(player.recent, 0);
                player.resume();
                next = SDL_GetTicksNS();
            }
            if (player.menu.active) check(player.menu.draw(player.renderer, player.pad));
            SDL_Delay(30);
            next = SDL_GetTicksNS();
            continue;
        }
        if (!checkpoint) checkpoint = SDL_GetTicksNS();
        core->run();
        if (SDL_GetTicksNS() - checkpoint >= 5000000000ULL) {
            save->flush(core->saveRam());
            checkpoint = SDL_GetTicksNS();
        }
        check(!player.failed);
        if (test && ++frames == 30) break;
        next += interval;
        auto now = SDL_GetTicksNS();
        if (next > now) SDL_DelayPrecise(next - now);
        else if (now - next > interval * 3) next = now;
    }
    save->flush(core->saveRam());
    if (test) {
        if (!player.texture || !player.heard || frames != 30)
            throw std::runtime_error("Incomplete video or audio smoke test");
        std::cout << player.width << "x" << player.height << " audio OK\n";
    }
}

int wmain(int argc, wchar_t** argv) {
    SDL_SetMainReady();
    bool test = argc >= 3 && std::wstring_view(argv[argc-1]) == L"--smoke";
    int result = 0;
    try {
        int count = argc - int(test);
        int profile = 0;
        if (count == 4 && std::wstring_view(argv[2]) == L"--profile" &&
            std::wstring_view(argv[3]).size() == 1 && argv[3][0] >= L'1' && argv[3][0] <= L'9')
            profile = argv[3][0] - L'0';
        else if (count != 2)
            throw std::runtime_error("Drop a ROM onto ROMGarden.Player.exe or use ROM [--profile 1-9]");
        play(argv[1], test, profile);
    } catch (const std::exception& e) {
        std::cerr << "ROMGarden: " << e.what() << '\n';
        if (!test) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "ROMGarden Player", e.what(), nullptr);
        result = 1;
    }
    SDL_Quit();
    return result;
}
