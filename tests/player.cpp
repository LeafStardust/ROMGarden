#include "session.hpp"
#define SDL_MAIN_HANDLED
#include <SDL3/SDL_main.h>
#include <fstream>
#include <iostream>
#include <process.h>

#define EXPECT(cond) do { if (!(cond)) throw std::runtime_error(#cond); } while (false)

SDL_Event key(SDL_Scancode code) {
    SDL_Event e{};
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.scancode = code;
    return e;
}

SDL_Event button(SDL_GamepadButton code) {
    SDL_Event e{};
    e.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    e.gbutton.button = static_cast<Uint8>(code);
    return e;
}

SDL_JoystickID attach() {
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    auto id = SDL_AttachVirtualJoystick(&desc);
    check(id != 0);
    return id;
}

void exercise(const fs::path& file) {
    Player p;
    p.config = file;
    p.open("ROMGarden test", {60, 48000}, true);
    EXPECT(p.settings.startupHints);
    p.hint.started = 100;
    EXPECT(p.hint.opacity(3500) == 1.f);
    EXPECT(p.hint.opacity(3800) == 0.5f);
    EXPECT(p.hint.opacity(4100) == 0.f);
    p.hint.started = 0;
    p.testing = false;
    p.updateInput(true, false);
    EXPECT(!p.paused && p.stream && SDL_GetAudioStreamGain(p.stream) == 0.7f);
    p.updateInput(false, true);
    EXPECT(p.paused && SDL_GetAudioStreamGain(p.stream) == 0);
    p.updateInput(false, false);
    EXPECT(!p.paused && p.gain == 0.7f);

    auto& menu = p.menu;
    FastForward fast;
    fast.update(true,true,false);
    EXPECT(fast.active && fast.period(15000, 4) == 7500 && fast.period(15000, 0) == 0);
    fast.update(true,false,false);
    EXPECT(!fast.active);
    fast.update(true,true,true);
    fast.update(true,false,true);
    EXPECT(fast.active);
    fast.update(true,true,true);
    EXPECT(!fast.active);
    Menu speed;
    speed.open(p.settings);
    speed.handle(key(SDL_SCANCODE_TAB));
    EXPECT(speed.row == 0 && speed.draft.speedAudio);
    speed.handle(key(SDL_SCANCODE_RETURN));
    EXPECT(speed.speedMenu);
    speed.handle(key(SDL_SCANCODE_RIGHT));
    EXPECT(speed.draft.speedLabel() == "2.5x");
    speed.speedRow = 4;
    speed.handle(key(SDL_SCANCODE_RETURN));
    speed.handle(key(SDL_SCANCODE_Z));
    EXPECT(speed.capturing);
    speed.handle(key(SDL_SCANCODE_F3));
    EXPECT(!speed.capturing && speed.draft.speedKey == SDL_SCANCODE_F3);
    check(speed.draw(p.renderer, nullptr));
    EXPECT(p.settings.exitPad == Settings::leftTrigger);
    EXPECT(!p.exitShortcut(true, 0));
    EXPECT(!p.exitShortcut(false, 1));
    EXPECT(!p.exitShortcut(true, 100));
    EXPECT(!p.exitShortcut(true, 1099));
    EXPECT(p.exitShortcut(true, 1100));
    p.menu.requestExit(p.settings, true);
    p.updateInput(true, false);
    EXPECT(p.paused && p.menu.confirmExit && p.menu.gamepad && !p.menu.quit);
    EXPECT(p.menu.handle(button(SDL_GAMEPAD_BUTTON_EAST)));
    p.resume();
    EXPECT(!p.exitShortcut(true, 2500));
    EXPECT(!p.exitShortcut(false, 1101));
    Menu prompt;
    prompt.requestExit(p.settings, false);
    auto heldKey = key(SDL_SCANCODE_RETURN);
    heldKey.key.repeat = true;
    prompt.handle(heldKey);
    EXPECT(prompt.confirmExit && !prompt.quit && !prompt.gamepad);
    EXPECT(prompt.handle(key(SDL_SCANCODE_ESCAPE)));
    prompt.requestExit(p.settings, true);
    prompt.handle(button(SDL_GAMEPAD_BUTTON_SOUTH));
    EXPECT(prompt.quit);
    Menu close;
    close.open(p.settings);
    close.handle(key(SDL_SCANCODE_TAB));
    close.row = Count + 2;
    close.handle(key(SDL_SCANCODE_RETURN));
    EXPECT(close.confirmExit && !close.quit);
    close.handle(key(SDL_SCANCODE_ESCAPE));
    EXPECT(!close.confirmExit && !close.quit);
    close.handle(button(SDL_GAMEPAD_BUTTON_SOUTH));
    close.handle(button(SDL_GAMEPAD_BUTTON_SOUTH));
    EXPECT(close.quit);
    Menu saves;
    saves.open(p.settings);
    saves.names[1] = "First";
    saves.stateTimes.fill("Empty");
    EXPECT(saves.page == 3 && saves.target == 1);
    saves.handle(button(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER));
    EXPECT(saves.page == 2);
    saves.handle(button(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER));
    EXPECT(saves.page == 3);
    saves.handle(key(SDL_SCANCODE_RETURN));
    saves.handle(key(SDL_SCANCODE_DOWN));
    EXPECT(saves.pending == SaveAction::Switch && saves.target == 2 && saves.profile == 1);
    check(saves.draw(p.renderer, nullptr));
    saves.handle(button(SDL_GAMEPAD_BUTTON_WEST));
    EXPECT(saves.renaming);
    saves.handle(button(SDL_GAMEPAD_BUTTON_SOUTH));
    saves.handle(button(SDL_GAMEPAD_BUTTON_START));
    EXPECT(!saves.renaming && saves.action == SaveAction::Rename && saves.editName == "A");
    saves.action = SaveAction::None;
    saves.handle(key(SDL_SCANCODE_F2));
    saves.typeName("Test profile");
    saves.handle(key(SDL_SCANCODE_RETURN));
    EXPECT(saves.action == SaveAction::Rename && saves.editName == "Test profile");
    saves.action = SaveAction::None;
    saves.handle(button(SDL_GAMEPAD_BUTTON_SOUTH));
    EXPECT(saves.confirmSwitch && saves.action == SaveAction::None);
    saves.handle(key(SDL_SCANCODE_DOWN));
    EXPECT(saves.target == 2);
    saves.handle(key(SDL_SCANCODE_ESCAPE));
    EXPECT(!saves.confirmSwitch && saves.pending == SaveAction::Switch && saves.profile == 1);
    saves.handle(key(SDL_SCANCODE_RETURN));
    saves.handle(button(SDL_GAMEPAD_BUTTON_SOUTH));
    EXPECT(saves.pending == SaveAction::None && saves.action == SaveAction::Switch);
    saves.action = SaveAction::None;
    saves.handle(key(SDL_SCANCODE_DOWN));
    saves.handle(key(SDL_SCANCODE_RETURN));
    saves.handle(key(SDL_SCANCODE_LEFT));
    EXPECT(saves.slot == 9 && saves.pending == SaveAction::Store);
    saves.handle(button(SDL_GAMEPAD_BUTTON_SOUTH));
    EXPECT(saves.action == SaveAction::Store);
    saves.action = SaveAction::None;
    saves.handle(key(SDL_SCANCODE_DOWN));
    saves.handle(key(SDL_SCANCODE_RETURN));
    saves.handle(key(SDL_SCANCODE_RETURN));
    EXPECT(saves.action == SaveAction::None && saves.pending == SaveAction::Load);
    saves.stateTimes[9] = "Occupied";
    saves.handle(key(SDL_SCANCODE_RETURN));
    EXPECT(saves.action == SaveAction::Load);
    saves.action = SaveAction::None;
    saves.row = 4;
    saves.handle(key(SDL_SCANCODE_RETURN));
    EXPECT(saves.pending == SaveAction::None);
    saves.backups = {"2026-01-01 12-00-01-000", "2026-01-01 12-00-00-000"};
    saves.handle(key(SDL_SCANCODE_RETURN));
    saves.handle(key(SDL_SCANCODE_RIGHT));
    EXPECT(saves.backupIndex == 1 && saves.pending == SaveAction::Recover);
    check(saves.draw(p.renderer, nullptr));
    saves.handle(key(SDL_SCANCODE_RETURN));
    EXPECT(saves.action == SaveAction::Recover);
    menu.open(p.settings);
    menu.handle(key(SDL_SCANCODE_TAB));
    EXPECT(menu.page == 0);
    check(menu.draw(p.renderer, nullptr));
    menu.handle(key(SDL_SCANCODE_DOWN));
    menu.handle(key(SDL_SCANCODE_LEFT));
    EXPECT(menu.draft.volume == 65);
    menu.row = 11;
    menu.handle(key(SDL_SCANCODE_RETURN));
    EXPECT(!menu.draft.startupHints);
    check(SDL_PauseAudioStreamDevice(p.stream));
    p.previewVolume();
    p.updateInput(true, false);
    EXPECT(p.paused && p.previewing && SDL_GetAudioStreamGain(p.stream) == 0.65f);
    EXPECT(SDL_GetAudioStreamQueued(p.stream) > 0);
    menu.draft.muted = true;
    p.previewVolume();
    EXPECT(!p.previewing && p.gain == 0 && SDL_GetAudioStreamQueued(p.stream) == 0);
    menu.draft.muted = false;
    std::vector<int16_t> samples(48000, 900);
    p.audio(samples.data(), samples.size() / 2);
    p.previewVolume();
    EXPECT(SDL_GetAudioStreamQueued(p.stream) == int(samples.size() * sizeof(int16_t)));
    p.updateInput(false, false);
    EXPECT(!p.previewing && p.gain == 0 && SDL_GetAudioStreamQueued(p.stream) == 0);
    menu.draft.volume = 0;
    p.previewVolume();
    EXPECT(!p.previewing && SDL_GetAudioStreamQueued(p.stream) == 0);
    menu.draft.volume = 65;
    p.previewVolume();
    check(SDL_ResumeAudioStreamDevice(p.stream));
    menu.row = 3;
    menu.handle(key(SDL_SCANCODE_LEFT));
    EXPECT(menu.draft.display == 1);
    menu.handle(key(SDL_SCANCODE_RIGHT));
    menu.handle(key(SDL_SCANCODE_DOWN));
    menu.handle(key(SDL_SCANCODE_RETURN));
    EXPECT(menu.draft.integerScale);
    menu.handle(key(SDL_SCANCODE_TAB));
    for (int i = 0; i < 5; ++i) menu.handle(key(SDL_SCANCODE_DOWN));
    menu.handle(key(SDL_SCANCODE_RETURN));
    menu.handle(key(SDL_SCANCODE_Z));
    EXPECT(menu.draft.keys[B] == SDL_SCANCODE_Z && menu.draft.keys[A] == SDL_SCANCODE_X);
    EXPECT(!menu.gamepad);
    check(menu.draw(p.renderer, nullptr));
    menu.handle(button(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER));
    for (int i = 0; i < 5; ++i) menu.handle(button(SDL_GAMEPAD_BUTTON_DPAD_DOWN));
    menu.handle(button(SDL_GAMEPAD_BUTTON_SOUTH));
    menu.handle(button(SDL_GAMEPAD_BUTTON_SOUTH));
    EXPECT(menu.draft.buttons[B] == SDL_GAMEPAD_BUTTON_SOUTH);
    EXPECT(menu.draft.buttons[A] == SDL_GAMEPAD_BUTTON_EAST);
    EXPECT(menu.gamepad);
    check(menu.draw(p.renderer, nullptr));
    menu.row = Count;
    menu.handle(button(SDL_GAMEPAD_BUTTON_SOUTH));
    EXPECT(!menu.bindExit(SDL_GAMEPAD_BUTTON_SOUTH));
    EXPECT(menu.bindExit(Settings::rightTrigger));
    menu.page = 1;
    menu.handle(key(SDL_SCANCODE_RETURN));
    menu.handle(key(SDL_SCANCODE_F10));
    EXPECT(menu.draft.exitKey == SDL_SCANCODE_F10 && menu.draft.exitPad == Settings::rightTrigger);
    EXPECT(menu.draft.speedPad == Settings::leftTrigger);
    EXPECT(menu.handle(key(SDL_SCANCODE_ESCAPE)));
    p.width = 240;
    p.height = 160;
    p.resume();
    p.updateInput(true, false);
    EXPECT(!p.previewing && !p.paused && p.gain == 0.65f);
    SDL_RendererLogicalPresentation mode;
    check(SDL_GetRenderLogicalPresentation(p.renderer, nullptr, nullptr, &mode));
    EXPECT(mode == SDL_LOGICAL_PRESENTATION_INTEGER_SCALE);
    EXPECT(!menu.active && Settings::load(file) == p.settings);
    p.settings.muteBackground = true;
    p.updateInput(false, false);
    EXPECT(!p.paused && p.gain == 0);
    p.settings.pauseBackground = true;
    p.updateInput(false, false);
    EXPECT(p.paused);

    // Ignore startup notifications for real controllers on the developer's PC.
    SDL_PumpEvents();
    SDL_FlushEvent(SDL_EVENT_GAMEPAD_ADDED);
    auto id = attach();
    check(p.poll());
    EXPECT(p.pad && SDL_GetGamepadID(p.pad) == id);
    p.updateInput(true, false);
    auto joystick = SDL_GetGamepadJoystick(p.pad);
    auto trigger = [&](int value) {
        check(SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, Sint16(value)));
        SDL_UpdateJoysticks();
        p.updateInput(true, false);
    };
    trigger(-32768);
    trigger(32767);
    EXPECT(p.speed.active && p.audioRate == 2.f && p.gain > 0);
    p.updateInput(false,false);
    EXPECT(!p.speed.active);
    trigger(32767);
    EXPECT(!p.speed.active);
    trigger(-32768);
    p.settings.speedAudio = false;
    trigger(32767);
    EXPECT(p.speed.active && p.gain == 0);
    trigger(-32768);
    EXPECT(!p.speed.active && p.audioRate == 1.f);
    p.hint.dismissed = false;
    p.hint.gamepad = true;
    p.settings.startupHints = true;
    check(p.hint.draw(p.renderer, p.settings, p.pad, 100));
    EXPECT(p.hint.cachedPad && p.hint.panel);
    p.hint.gamepad = false;
    check(p.hint.draw(p.renderer, p.settings, p.pad, 200));
    EXPECT(!p.hint.cachedPad);
    SDL_FRect area;
    check(SDL_GetRenderLogicalPresentationRect(p.renderer, &area));
    EXPECT(p.hint.panel->h == 66 * SDL_floorf(area.h / 300.f));
    check(p.hint.draw(p.renderer, p.settings, p.pad, 4100));
    EXPECT(p.hint.dismissed);
    p.hint.dismissed = false;
    check(SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_SOUTH, true));
    check(SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTX, 24000));
    SDL_UpdateJoysticks();
    p.updateInput(true, false);
    EXPECT(p.pressed[B] && p.pressed[Right] && p.hint.dismissed);
    p.settings.deadzone = 90;
    p.updateInput(true, false);
    EXPECT(!p.pressed[Right]);
    p.settings.deadzone = 45;
    p.updateInput(false, false);
    EXPECT(!p.pressed[B] && !p.pressed[Right]);
    p.settings.stick = false;
    p.updateInput(true, false);
    EXPECT(!p.pressed[Right]);
    menu.open(p.settings);
    menu.handle(button(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER));
    menu.handle(button(SDL_GAMEPAD_BUTTON_DPAD_DOWN));
    p.updateInput(true, false);
    EXPECT(menu.draft.volume == 65);
    check(SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTX, 0));
    SDL_UpdateJoysticks();
    p.updateInput(true, false);
    check(SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTX, 25000));
    SDL_UpdateJoysticks();
    p.updateInput(true, false);
    EXPECT(menu.gamepad && menu.draft.volume == 70 && p.previewing);
    auto due = menu.repeatAt;
    menu.moveStick(25000, 0, due - 1);
    EXPECT(menu.draft.volume == 70);
    menu.moveStick(25000, 0, due);
    EXPECT(menu.draft.volume == 75);
    menu.moveStick(0, 23000, due + 1);
    EXPECT(menu.row == 2);
    menu.moveStick(-25000, 0, due + 2);
    menu.moveStick(-25000, 0, due + 1000);
    EXPECT(menu.draft.muted);
    menu.draft = p.settings;
    p.resume();
    check(SDL_DetachVirtualJoystick(id));
    check(p.poll());
    EXPECT(!p.pad && menu.active && menu.disconnected && p.paused);
    id = attach();
    check(p.poll());
    EXPECT(p.pad && menu.active && p.paused);
    EXPECT(menu.handle(button(SDL_GAMEPAD_BUTTON_EAST)));
    p.resume();
    p.updateInput(true, false);
    EXPECT(!menu.active && !p.paused);
    p.settings.pauseDisconnect = false;
    check(SDL_DetachVirtualJoystick(id));
    check(p.poll());
    EXPECT(!p.pad && !menu.active);

    std::ofstream(file) << "{broken";
    bool rejected = false;
    try { Settings::load(file); } catch (const std::runtime_error&) { rejected = true; }
    EXPECT(rejected && fs::file_size(file) == 7);
}

void verifyLink(const fs::path&, const fs::path&, const fs::path&, const fs::path&);

void switchProfiles(const fs::path& root, bool benchmark) {
    // A tiny GBA program writes the first byte of SRAM once and loops.
    std::vector<char> rom(32768);
    const unsigned char branch[] = {0x2e,0,0,0xea};
    const unsigned char arm[] = {0x0e,4,0xa0,0xe3,0,0x10,0xc0,0xe5,0xfe,0xff,0xff,0xea};
    std::ranges::copy(branch,rom.begin());
    std::ranges::copy(arm,rom.begin()+192);
    rom[0xb2] = char(0x96);
    Player p;
    p.config = root / "session.json";
    auto dll = fs::u8path(SDL_GetBasePath()) / "Cores/mgba_libretro.dll";
    auto game = Save::gameFolder(root, rom);
    auto fixture = root / L"Local test game.gba";
    std::ofstream(fixture, std::ios::binary).write(rom.data(), rom.size());
    auto link = shortcuts::create(root, fixture, game, 2);
    EXPECT(fs::is_regular_file(link) && fs::file_size(game / "game.ico") == 4286);
    verifyLink(link,fixture,game / "game.ico",fs::u8path(SDL_GetBasePath()) / "ROMGarden.Player.exe");
    bool duplicate = false;
    try { shortcuts::create(root, fixture, game, 2); }
    catch (const std::runtime_error&) { duplicate = true; }
    EXPECT(duplicate);
    // Generated solid red cover and green icon, both 32x32 PNG.
    auto png = [](const fs::path& path, std::string hex) {
        std::ofstream out(path,std::ios::binary);
        for (size_t i=0;i<hex.size();i+=2) out.put(char(std::stoi(hex.substr(i,2),nullptr,16)));
    };
    auto art = root / L"Local test game.png";
    auto custom = root / L"Local test game.icon.png";
    png(art,"89504e470d0a1a0a0000000d4948445200000020000000200802000000fc18eda30000002849444154789cedcdb10d00000cc230fe7fba7d02364b99e35c326d7b07000000000000000000c51e32c3fc2e3cbe90900000000049454e44ae426082");
    auto checkArt = [&](int profile, unsigned color) {
        shortcuts::create(root,fixture,game,profile);
        std::array<unsigned,1024> pixels;
        pixels.fill(color);
        auto name = "art-" + std::to_string(SDL_crc32(0,pixels.data(),sizeof pixels)) + ".ico";
        EXPECT(fs::is_regular_file(game/name));
    };
    std::ofstream(custom) << "unreadable";
    checkArt(3,0xffff0000);
    png(custom,"89504e470d0a1a0a0000000d4948445200000020000000200802000000fc18eda30000002649444154789cedcdb109000008c0b0feffb45ee12004b2a7a65b028140201008040281e04bb03687fc2e41abc5220000000049454e44ae426082");
    checkArt(4,0xff00ff00);
    auto core = std::make_unique<Core>(dll, p);
    p.open("Switch test", core->load(rom), true);
    shortcuts::setIcon(p.window, game, fixture);
    auto save = std::make_unique<Save>(game, 1, core->version());
    save->restore(core->saveRam());
    save->remember();
    Session session{p,dll,game,rom,core->saveRam().size(),std::move(core),std::move(save)};
    auto& menu = p.menu;
    auto open = [&] {
        session.core->run();
        session.save->flush(session.core->saveRam());
        menu.open(p.settings);
        EXPECT(menu.page == 3);
        session.refresh = true;
        session.processMenu();
    };
    auto press = [&](SDL_GamepadButton b) {
        menu.handle(button(b));
        session.processMenu();
    };
    auto confirm = [&] { press(SDL_GAMEPAD_BUTTON_SOUTH); };
    session.core->run();
    session.core->saveRam()[17] = 31;
    EXPECT(p.settings.shotKey == SDL_SCANCODE_F12);
    EXPECT(p.settings.shotPad == SDL_GAMEPAD_BUTTON_RIGHT_STICK && !reserved(p.settings.shotPad));
    menu.action = SaveAction::Screenshot;
    session.processMenu();
    EXPECT(!menu.active && p.shotSaved && p.shotUntil > SDL_GetTicks());
    open();
    for (auto size : {SDL_Point{960,640}, SDL_Point{640,720}, SDL_Point{1920,1080}}) {
        check(SDL_SetWindowSize(p.window, size.x, size.y));
        check(SDL_SyncWindow(p.window));
        p.drawOverlay();
        int outputW, outputH;
        check(SDL_GetRenderOutputSize(p.renderer, &outputW, &outputH));
        float scale = std::min(outputW / 510.f, outputH / 370.f);
        EXPECT(p.overlay && p.overlay->w == SDL_roundf(480 * scale) && p.overlay->h == SDL_roundf(344 * scale));
        EXPECT(p.width == 240 && p.height == 160);
    }
    menu.row = 5;
    confirm();
    auto shot = fs::directory_iterator(game / "Screenshots")->path();
    EXPECT(std::distance(fs::directory_iterator(game / "Screenshots"), fs::directory_iterator{}) == 2);
    auto image = SDL_LoadBMP(reinterpret_cast<const char*>(shot.u8string().c_str()));
    EXPECT(image && image->w == 240 && image->h == 160);
    SDL_DestroySurface(image);
    menu.row = 8;
    confirm();
    EXPECT(menu.confirmRestart && menu.active);
    press(SDL_GAMEPAD_BUTTON_EAST);
    EXPECT(!menu.confirmRestart && menu.active);
    confirm();
    confirm();
    EXPECT(!menu.active && session.core->saveRam()[17] == 31);
    open();
    confirm();
    press(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    press(SDL_GAMEPAD_BUTTON_WEST);
    menu.typeName("Second");
    press(SDL_GAMEPAD_BUTTON_START);
    EXPECT(menu.names[2] == "Second" && menu.profile == 1);
    confirm();
    EXPECT(menu.confirmSwitch && Save::selected(game) == 1);
    press(SDL_GAMEPAD_BUTTON_EAST);
    EXPECT(menu.target == 2 && !menu.confirmSwitch && Save::selected(game) == 1);
    confirm();
    confirm();
    EXPECT(!menu.active && menu.profile == 2 && Save::selected(game) == 2);
    session.core->run();
    EXPECT(session.core->saveRam()[17] != 31);
    session.core->saveRam()[17] = 42;
    open();
    menu.row = 3;
    confirm();
    EXPECT(menu.backups.size() == 1);
    session.core->saveRam()[17] = 54;
    session.save->flush(session.core->saveRam());
    menu.row = 4;
    confirm();
    confirm();
    EXPECT(!menu.active && session.core->saveRam()[17] == 42);
    open();
    confirm();
    press(SDL_GAMEPAD_BUTTON_DPAD_UP);
    confirm();
    EXPECT(menu.confirmSwitch && Save::selected(game) == 2);
    confirm();
    EXPECT(!menu.active && menu.profile == 1 && session.core->saveRam()[17] == 31);
    if (benchmark) {
        for (int multiplier : {1, 2, 4}) {
            p.speed.active = multiplier != 1;
            p.settings.speedSteps = multiplier * 2;
            auto start = SDL_GetTicksNS();
            auto next = start;
            for (int i = 0; i < 120; ++i) {
                session.core->run();
                check(!p.failed);
                p.pace(next, 16742706);
            }
            std::cout << multiplier << "x, 120 frames: " << (SDL_GetTicksNS()-start)/1000000 << " ms\n";
        }
    }
}

int main(int argc, char** argv) {
    SDL_SetMainReady();
    auto dir = fs::temp_directory_path() / ("ROMGarden-test-" + std::to_string(_getpid()));
    if (!fs::create_directory(dir)) return 1;
    int status = 0;
    try {
        // The dummy window cannot receive OS focus. Exercise the Player's own focus gate.
        check(SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1"));
        check(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD));
        if (argc == 2 && std::string_view(argv[1]) == "--preview") {
            auto surface = SDL_CreateSurface(960, 688, SDL_PIXELFORMAT_RGBA32);
            auto renderer = SDL_CreateSoftwareRenderer(surface);
            Menu preview;
            preview.open(Settings{});
            preview.page = 2;
            preview.gamepad = true;
            check(preview.draw(renderer, nullptr));
            check(SDL_SaveBMP(surface, "gamepad.bmp"));
            preview.page = 0;
            preview.gamepad = false;
            preview.draft.display = 1;
            check(preview.draw(renderer, nullptr));
            check(SDL_SaveBMP(surface, "keyboard.bmp"));
            preview.speedMenu = true;
            check(preview.draw(renderer, nullptr));
            check(SDL_SaveBMP(surface, "speed.bmp"));
            preview.speedMenu = false;
            preview.page = 3;
            preview.row = 2;
            preview.target = 2;
            preview.slot = 3;
            preview.names[1] = "Main";
            preview.names[2] = "Challenge";
            preview.stateTimes.fill("Empty");
            preview.stateTimes[3] = "2026-01-01 12-00-00";
            preview.backups = {"2026-01-01 12-02-31-031"};
            check(preview.draw(renderer, nullptr));
            check(SDL_SaveBMP(surface, "saves.bmp"));
            preview.gamepad = true;
            preview.pending = SaveAction::Switch;
            check(preview.draw(renderer, nullptr));
            check(SDL_SaveBMP(surface, "profiles.bmp"));
            preview.confirmSwitch = true;
            check(preview.draw(renderer, nullptr));
            check(SDL_SaveBMP(surface, "switch.bmp"));
            preview.confirmSwitch = false;
            preview.renaming = true;
            check(preview.draw(renderer, nullptr));
            check(SDL_SaveBMP(surface, "rename.bmp"));
            preview.renaming = false;
            preview.pending = SaveAction::Store;
            check(preview.draw(renderer, nullptr));
            check(SDL_SaveBMP(surface, "slots.bmp"));
            for (int w : {160, 240}) {
                StartupHint hint;
                check(SDL_SetRenderLogicalPresentation(renderer, w, w == 160 ? 144 : 160,
                    SDL_LOGICAL_PRESENTATION_LETTERBOX));
                SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
                SDL_RenderClear(renderer);
                SDL_SetRenderDrawColor(renderer, 122, 144, 158, 255);
                SDL_RenderFillRect(renderer, nullptr);
                Settings settings;
                if (w == 160) settings.exitKey = SDL_SCANCODE_F10;
                check(hint.draw(renderer, settings, nullptr, 100));
                check(SDL_RenderPresent(renderer));
                check(SDL_SaveBMP(surface, w == 160 ? "gb.bmp" : "gba.bmp"));
                SDL_DestroyTexture(hint.panel);
            }
            SDL_DestroyRenderer(renderer);
            SDL_DestroySurface(surface);
        }
        exercise(dir / "player.json");
        switchProfiles(dir, argc == 2 && std::string_view(argv[1]) == "--benchmark");
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        status = 1;
    }
    SDL_Quit();
    fs::remove(dir / "player.json");
    fs::remove_all(dir);
    return status;
}
