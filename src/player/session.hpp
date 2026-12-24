#pragma once
#include "player.hpp"
#include "save.hpp"
#include "shortcut.hpp"
#include "cheats.hpp"
#include <memory>
#include <utility>
#include <chrono>

// The emulator stops advancing while the menu holds the current profile lock.
struct Session {
    Player& player;
    fs::path dll, game;
    std::span<char> rom;
    size_t capacity;
    std::unique_ptr<Core> core;
    std::unique_ptr<Save> save;
    fs::path romPath;
    bool refresh = true;

    bool gbaCodes() const {
        if (!romPath.empty()) return _wcsicmp(romPath.extension().c_str(),L".gba") == 0;
        return rom.size() > 0xb2 && uint8_t(rom[0xb2]) == 0x96;
    }

    void processMenu() {
        auto& menu = player.menu;
        auto action = std::exchange(menu.action, SaveAction::None);
        if (action == SaveAction::Store || action == SaveAction::Load)
            player.notificationUntil = 0;
        bool screenshotSaved = false;
        bool restart = false;
        try {
            if (action == SaveAction::ReadCodes) {
                menu.codes = save->cheatCodes();
                menu.cheatRow = 0;
                menu.cheats = true;
            } else if (action == SaveAction::WriteCodes) {
                std::string codes;
                if (!menu.codeDraft.empty()) {
                    for (const auto& line : cheatLines(menu.codeDraft,gbaCodes(),player.ds)) {
                        if (!codes.empty()) codes += '+';
                        codes += line;
                    }
                }
                save->saveCheats(codes);
                if (menu.codesEnabled) core->setCheats({});
                menu.codesEnabled = menu.editingCodes = false;
                menu.codes = codes;
                menu.notice = codes.empty() ? "Codes removed." : "Saved. Enable codes to apply them.";
            } else if (action == SaveAction::ToggleCodes) {
                if (menu.codesEnabled) core->setCheats({});
                else {
                    auto lines = cheatLines(menu.codes,gbaCodes(),player.ds);
                    if (player.ds) {
                        // A multi-line Action Replay program must share one execution context.
                        for (size_t i=1; i<lines.size(); ++i) lines.front() += "+" + lines[i];
                        lines.resize(1);
                    }
                    core->setCheats(lines);
                }
                menu.codesEnabled = !menu.codesEnabled;
                menu.notice = menu.codesEnabled ? "Sent to core. Check the effect in-game." : "Codes disabled.";
            } else if (action == SaveAction::Shortcut) {
                shortcuts::create(shortcuts::desktop(), romPath, game, save->profile);
                menu.notice = "Desktop shortcut created for this profile.";
            } else if (action == SaveAction::Restart) {
                restart = true;
            } else if (action == SaveAction::OpenScreenshots) {
                shortcuts::openFolder(game / "Screenshots");
            } else if (action == SaveAction::Screenshot) {
                if (player.frame.empty()) throw std::runtime_error("Wait for the first game frame.");
                auto dir = game / "Screenshots";
                fs::create_directories(dir);
                auto path = dir / ("P" + std::to_string(save->profile) + "-" +
                    std::to_string(std::chrono::system_clock::now().time_since_epoch().count()) + ".bmp");
                if (fs::exists(path)) throw std::runtime_error("Screenshot already exists. Try again.");
                auto image = SDL_CreateSurfaceFrom(player.width, player.height, SDL_PIXELFORMAT_RGB565,
                    player.frame.data(), int(player.width * 2));
                check(image != nullptr);
                bool ok = SDL_SaveBMP(image, reinterpret_cast<const char*>(path.u8string().c_str()));
                SDL_DestroySurface(image);
                check(ok);
                screenshotSaved = true;
                menu.notice = "Saved. Choose Open screenshots folder to view.";
            } else if (action == SaveAction::Rename) {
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
                menu.notice = "State saved to " + (menu.slot ? "Slot " + std::to_string(menu.slot) : "Quick") + ".";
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
                if (!menu.active)
                    player.notify(menu.slot ? "Loaded Slot " + std::to_string(menu.slot) : "Loaded Quick");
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
        if (!menu.active && action == SaveAction::Screenshot)
            player.notify(screenshotSaved ? "Screenshot saved" : "Screenshot failed");
        if (restart) {
            // Unload all mGBA globals before opening another profile.
            core.reset();
            core = std::make_unique<Core>(dll, player);
            core->load(rom);
            menu.codesEnabled = false;
            menu.codes.clear();
            save->restore(core->saveRam());
            menu.profile = menu.target = save->profile;
            menu.backups.clear();
            menu.backupIndex = 0;
            refresh = true;
            std::ranges::fill(player.recent, 0);
            player.resume();
        }
    }
};
