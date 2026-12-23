#include "session.hpp"
#include "../shared/game_lock.hpp"
#include <nlohmann/json.hpp>
#include "save.hpp"
#define SDL_MAIN_HANDLED
#include <SDL3/SDL_main.h>
#include <fstream>
#include <iostream>
#include <memory>
#include <utility>
#include <vector>
#include <cstring>

// Validate both CPU images before the core copies them into emulated memory.
static void validateDS(std::span<const char> rom) {
    auto word = [&](size_t offset) {
        uint32_t value;
        std::memcpy(&value, rom.data()+offset, sizeof value);
        return value;
    };
    for (size_t base : {0x20,0x30}) {
        auto start = word(base), size = word(base+12);
        if (start < 0x160 || start >= rom.size() || size < 4 || size > rom.size()-start ||
            size > 4*1024*1024 || !word(base+4) || !word(base+8))
            throw std::runtime_error("Invalid or truncated Nintendo DS executable.");
    }
}

void play(const fs::path& inputPath, bool test, int profile, bool inspect) {
    auto path = fs::weakly_canonical(inputPath);
    auto version = path.parent_path();
    auto storage = version.parent_path();
    auto entry = storage.parent_path();
    if (!inspect && _wcsicmp(entry.filename().c_str(), L"Backups") == 0 && fs::exists(entry.parent_path() / "game.json"))
        throw std::runtime_error("Restore this backup through ROMGarden before playing.");
    bool managed = !inspect && _wcsicmp(storage.filename().c_str(), L"Game") == 0 &&
        (fs::exists(entry / "game.json") || entry.parent_path().filename() == L"Library");
    GameLock lock(managed ? entry : fs::path{}, false);
    auto ext = path.extension().wstring();
    std::transform(ext.begin(), ext.end(), ext.begin(), towlower);
    const bool ds = ext == L".nds";
    if (!ds && ext != L".gb" && ext != L".gbc" && ext != L".gba")
        throw std::runtime_error("Choose a .gb, .gbc, .gba or .nds file");
    std::ifstream input(storagePath(path), std::ios::binary | std::ios::ate);
    auto size = input.tellg();
    if (size < (ds ? 1024 : 0x150) || size > (ds ? 512 : 32) * 1024 * 1024)
        throw std::runtime_error("ROM missing, unreadable or outside supported size range");
    std::vector<char> rom(static_cast<size_t>(size));
    if (!input.seekg(0).read(rom.data(), size)) throw std::runtime_error("ROM read failed");
    if (ds) validateDS(rom);

    if (!inspect) check(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD));
    fs::path root = fs::u8path(SDL_GetBasePath());
    Player player;
    player.config = root / (ds ? "Config/player-nds.json" : "Config/player.json");
    const bool melon = ds && fs::exists(root / "Config/melonds-preview.flag");
    const auto dll = root / (melon ? "Cores/melondsds_libretro.dll" :
                             ds ? "Cores/skyemu_libretro.dll" : "Cores/mgba_libretro.dll");
    auto core = std::make_unique<Core>(dll, player);
    auto timing = core->load(rom);
    const size_t capacity = core->saveRam().size();
    if (inspect) {
        std::cout << capacity << '\n';
        return;
    }
    auto game = Save::gameFolder(managed ? version : root, rom);
    if (managed) game = storagePath(game);
    else fs::create_directories(game);
    GameLock progress(managed ? fs::path{} : game, false);
    if (managed) {
        std::ifstream manifest(storagePath(entry / "game.json"));
        auto meta = nlohmann::json::parse(manifest);
        if (meta.at("revision") != version.filename().string() ||
            meta.at("sha256") != game.filename().string() ||
            fs::u8path(meta.at("rom").get<std::string>()) != path.filename())
            throw std::runtime_error("This version is inactive or changed. Open the current ROM from the library.");
    }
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
    shortcuts::setIcon(player.window, game, path);
    auto interval = static_cast<Uint64>(1e9 / timing.fps);
    auto next = SDL_GetTicksNS();
    int frames = 0;
    auto checkpoint = next;
    Session session{player, dll, game, rom, capacity, std::move(core), std::move(save), fs::absolute(path)};
    const auto readyName = _wgetenv(L"ROMGARDEN_READY");
    bool pending = readyName && std::wstring_view(readyName).starts_with(L"Local\\ROMGarden.Ready.");
    const std::wstring readyEvent = pending ? readyName : L"";
    while (player.poll()) {
        if (!player.menu.active && player.menu.action == SaveAction::Screenshot)
            session.processMenu();
        if (player.paused) {
            if (checkpoint != 0) {
                session.save->flush(session.core->saveRam());
                checkpoint = 0;
                session.refresh = true;
            }
            session.processMenu();
            if (player.menu.active) player.drawOverlay();
            SDL_Delay(30);
            next = SDL_GetTicksNS();
            continue;
        }
        if (!checkpoint) checkpoint = SDL_GetTicksNS();
        session.core->run();
        if (SDL_GetTicksNS() - checkpoint >= 5000000000ULL) {
            session.save->flush(session.core->saveRam());
            checkpoint = SDL_GetTicksNS();
        }
        check(!player.failed);
        if (pending && player.texture) {
            pending = false;
            if (HANDLE event = OpenEventW(EVENT_MODIFY_STATE, FALSE, readyEvent.c_str())) {
                SetEvent(event);
                CloseHandle(event);
            }
        }
        if (test && ++frames == 30) break;
        player.pace(next, interval);
    }
    session.save->flush(session.core->saveRam());
    // Grant activation while the game still owns the foreground. Once its
    // window is destroyed Windows can give focus to an unrelated application.
    if (!test && !readyEvent.empty() && SDL_GetKeyboardFocus() == player.window) {
        if (const auto value = _wgetenv(L"ROMGARDEN_LIBRARY_PID")) {
            wchar_t* end = nullptr;
            const auto pid = std::wcstoul(value, &end, 10);
            if (pid && pid != ASFW_ANY && !*end) AllowSetForegroundWindow(pid);
        }
    }
    if (test) {
        if (!player.texture || !player.heard || frames != 30)
            throw std::runtime_error("Incomplete video or audio smoke test");
        std::cout << player.width << "x" << player.height << " audio OK\n";
    }
}

int wmain(int argc, wchar_t** argv) {
    SDL_SetMainReady();
    bool test = argc >= 3 && std::wstring_view(argv[argc-1]) == L"--smoke";
    bool inspect = argc == 3 && std::wstring_view(argv[2]) == L"--inspect";
    int result = 0;
    try {
        int count = argc - int(test || inspect);
        int profile = 0;
        if (count == 4 && std::wstring_view(argv[2]) == L"--profile" &&
            std::wstring_view(argv[3]).size() == 1 && argv[3][0] >= L'1' && argv[3][0] <= L'9')
            profile = argv[3][0] - L'0';
        else if (count != 2)
            throw std::runtime_error("Drop a ROM onto ROMGarden.Player.exe or use ROM [--profile 1-9]");
        play(argv[1], test, profile, inspect);
    } catch (const std::exception& e) {
        std::cerr << "ROMGarden: " << e.what() << '\n';
        if (!test && !inspect) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "ROMGarden Player", e.what(), nullptr);
        result = 1;
    }
    SDL_Quit();
    return result;
}
