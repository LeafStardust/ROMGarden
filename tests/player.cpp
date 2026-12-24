#include "session.hpp"
#define SDL_MAIN_HANDLED
#include <SDL3/SDL_main.h>
#include <fstream>
#include <iostream>
#include <process.h>
#include <atomic>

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

void pitchTest() {
    Tempo tempo;
    tempo.configure(48000);
    std::vector<int16_t> chunk(2880 * 2, 100);
    EXPECT(tempo.push(chunk.data(), 2880, 6).empty());
    EXPECT(tempo.push(chunk.data(), 2880, 6).empty());
    tempo.reset();
    std::ranges::fill(chunk, 200);
    EXPECT(tempo.push(chunk.data(), 2880, 6).empty());
    EXPECT(tempo.push(chunk.data(), 2880, 6).empty());
    const auto& first = tempo.push(chunk.data(), 2880, 6);
    EXPECT(first.size() == 3 * 960 * 2);
    EXPECT(std::ranges::all_of(first, [](int sample){return sample == 200;}));
    EXPECT(tempo.push(chunk.data(), 2880, 6).size() == 960 * 2);
    for (int rate : {32768, 48000}) {
        tempo.configure(rate);
        for (int steps : {3, 6, 16}) {
            tempo.reset();
            int frames = 0, crossings = 0, last = 0;
            const int total = rate * steps / 2;
            int16_t block[514];
            for (int offset = 0; offset < total; offset += 257) {
                int count = std::min(257, total - offset);
                for (int i = 0; i < count; ++i) {
                    block[2*i] = int16_t(12000 * std::sin(6.28318530718 * 440 * (offset+i) / rate));
                    block[2*i+1] = -block[2*i];
                }
                const auto& out = tempo.push(block, count, steps);
                for (size_t i = 0; i < out.size(); i += 2) {
                    EXPECT(out[i] == -out[i+1]);
                    if (last <= 0 && out[i] > 0) ++crossings;
                    last = out[i];
                    ++frames;
                }
            }
            EXPECT(std::abs(frames - rate) < rate / 25);
            EXPECT(std::abs(double(crossings) * rate / frames - 440) < 3);
        }
    }
}

void exercise(const fs::path& file) {
    pitchTest();
    Player p;
    p.config = file;
    p.open("ROMGarden test", {60, 48000}, true);
    EXPECT(p.settings.startupHints);
    EXPECT(p.settings.toggleSpeed && p.settings.speedLabel() == "3x");
    p.hint.started = 100;
    EXPECT(p.hint.opacity(3500) == 1.f);
    EXPECT(p.hint.opacity(3800) == 0.5f);
    EXPECT(p.hint.opacity(4100) == 0.f);
    p.hint.started = 0;
    p.testing = false;
    p.updateInput(true, false);
    EXPECT(!p.paused && p.stream && SDL_GetAudioStreamGain(p.stream) == 0.5f);
    p.updateInput(false, true);
    EXPECT(p.paused && SDL_GetAudioStreamGain(p.stream) == 0);
    p.updateInput(false, false);
    EXPECT(!p.paused && p.gain == 0.5f);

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
    EXPECT(speed.draft.speedLabel() == "3.5x");
    speed.speedRow = 2;
    EXPECT(speed.draft.keepPitch);
    speed.handle(key(SDL_SCANCODE_RIGHT));
    EXPECT(speed.draft.speedAudio && !speed.draft.keepPitch);
    speed.handle(key(SDL_SCANCODE_RIGHT));
    EXPECT(!speed.draft.speedAudio);
    speed.handle(key(SDL_SCANCODE_RIGHT));
    EXPECT(speed.draft.speedAudio && speed.draft.keepPitch);
    speed.speedRow = 4;
    speed.handle(key(SDL_SCANCODE_RETURN));
    speed.handle(key(SDL_SCANCODE_Z));
    EXPECT(speed.capturing);
    speed.handle(key(SDL_SCANCODE_F3));
    EXPECT(!speed.capturing && speed.draft.speedKey == SDL_SCANCODE_F3);
    check(speed.draw(p.renderer, nullptr));
    EXPECT(p.settings.exitPad == SDL_GAMEPAD_BUTTON_TOUCHPAD);
    EXPECT(p.settings.effectiveExit(false) == Settings::rightTrigger);
    EXPECT(p.settings.buttons[Start] == SDL_GAMEPAD_BUTTON_START);
    EXPECT(p.settings.buttons[Select] == SDL_GAMEPAD_BUTTON_BACK);
    Settings nds(true);
    EXPECT(nds.volume == 50 && nds.toggleSpeed && nds.speedLabel() == "3x");
    EXPECT(nds.buttons[DsX] == SDL_GAMEPAD_BUTTON_NORTH && nds.buttons[DsY] == SDL_GAMEPAD_BUTTON_WEST);
    nds.keepPitch = false;
    nds.save(file);
    EXPECT(Settings::load(file,true) == nds);
    p.touch(10,191,true);
    EXPECT(!p.penDown);
    p.touch(0,192,true);
    EXPECT(p.penDown && p.penX < -32000 && p.penY > 0 && p.penY < 200);
    p.touch(255,383,true);
    EXPECT(p.penDown && p.penX > 32000 && p.penY > 32000);
    p.touch(256,383,true);
    EXPECT(!p.penDown);
    Menu displayMenu;
    displayMenu.open(nds);
    displayMenu.handle(key(SDL_SCANCODE_TAB));
    for (int i=0;i<12;++i) displayMenu.handle(key(SDL_SCANCODE_DOWN));
    displayMenu.handle(key(SDL_SCANCODE_RIGHT));
    EXPECT(displayMenu.draft.screens.layout == 1);
    p.ds = true;
    std::vector<Uint16> pixels(256*384,0xf800);
    std::fill(pixels.begin()+256*192,pixels.end(),0x001f);
    for (int layout=0; layout<5; ++layout) for (bool swap : {false,true}) {
        p.settings.screens = {layout,12,swap};
        auto s = p.screens();
        check(p.presentation());
        p.video(pixels.data(),256,384,512);
        int w,h;
        SDL_RendererLogicalPresentation mode;
        check(SDL_GetRenderLogicalPresentation(p.renderer,&w,&h,&mode));
        EXPECT(!p.failed && w == s.w && h == s.h);
        auto b = s.bottom;
        p.touchScreen(b.x+b.w/2,b.y+b.h/2);
        EXPECT(p.penDown == (layout != 4 || swap));
        if (p.penDown) EXPECT(p.penX >= 0 && p.penX < 256 && p.penY > 16000 && p.penY < 17000);
        p.touchScreen(-1,0);
        EXPECT(!p.penDown);
        if (s.top.w) {
            p.touchScreen(s.top.x+1,s.top.y+1);
            EXPECT(!p.penDown);
        }
        auto screenFile = file.parent_path()/"screens.json";
        p.settings.screens.save(screenFile);
        EXPECT(DsDisplay::load(screenFile) == p.settings.screens);
    }
    p.ds = false;
    p.settings.screens = {};
    EXPECT(cheatLines("01234567 12345678+ABCDEF00 12345678",false,true).size() == 2);
    bool badCode = false;
    try { cheatLines("12345678",false,true); } catch (const std::runtime_error&) { badCode = true; }
    EXPECT(badCode);
    p.handleExitButton(false,0);
    p.handleExitButton(true,10);
    p.handleExitButton(false,110);
    EXPECT(p.menu.active && p.menu.gamepad && !p.menu.confirmExit);
    EXPECT(p.menu.handle(button(SDL_GAMEPAD_BUTTON_EAST)));
    p.resume();
    p.handleExitButton(false,120);
    p.handleExitButton(true,130);
    p.handleExitButton(false,630);
    EXPECT(!p.menu.active);
    p.exitArmed = false;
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
    saves.row = 4;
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
    saves.row = 0;
    saves.handle(key(SDL_SCANCODE_RETURN));
    saves.handle(key(SDL_SCANCODE_LEFT));
    EXPECT(saves.slot == 9 && saves.pending == SaveAction::Store);
    saves.handle(button(SDL_GAMEPAD_BUTTON_SOUTH));
    EXPECT(saves.confirmState && saves.action == SaveAction::None);
    check(saves.draw(p.renderer,nullptr));
    saves.handle(button(SDL_GAMEPAD_BUTTON_EAST));
    EXPECT(!saves.confirmState && saves.pending == SaveAction::Store);
    saves.handle(button(SDL_GAMEPAD_BUTTON_SOUTH));
    saves.handle(button(SDL_GAMEPAD_BUTTON_SOUTH));
    EXPECT(saves.action == SaveAction::Store);
    saves.action = SaveAction::None;
    saves.handle(key(SDL_SCANCODE_DOWN));
    saves.handle(key(SDL_SCANCODE_RETURN));
    saves.handle(key(SDL_SCANCODE_RETURN));
    EXPECT(saves.action == SaveAction::None && saves.pending == SaveAction::Load);
    saves.stateTimes[9] = "Occupied";
    saves.handle(key(SDL_SCANCODE_RETURN));
    EXPECT(saves.confirmState && saves.action == SaveAction::None);
    saves.handle(key(SDL_SCANCODE_RETURN));
    EXPECT(saves.action == SaveAction::Load);
    saves.action = SaveAction::None;
    saves.row = 3;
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
    EXPECT(menu.draft.volume == 45);
    menu.row = 11;
    menu.handle(key(SDL_SCANCODE_RETURN));
    EXPECT(!menu.draft.startupHints);
    check(SDL_PauseAudioStreamDevice(p.stream));
    p.previewVolume();
    p.updateInput(true, false);
    EXPECT(p.paused && p.previewing && SDL_GetAudioStreamGain(p.stream) == 0.45f);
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
    EXPECT(menu.draft.speedPad == SDL_GAMEPAD_BUTTON_LEFT_STICK);
    EXPECT(menu.draft.triggerSettings());
    menu.draft.speedPad = Settings::rightTrigger;
    menu.draft.exitPad = Settings::leftTrigger;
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
    const auto beforeDS = p.settings;
    p.ds = true;
    p.settings = nds;
    trigger(-32768);
    check(SDL_SetJoystickVirtualButton(joystick,SDL_GAMEPAD_BUTTON_NORTH,true));
    check(SDL_SetJoystickVirtualButton(joystick,SDL_GAMEPAD_BUTTON_WEST,true));
    check(SDL_SetJoystickVirtualAxis(joystick,SDL_GAMEPAD_AXIS_RIGHTX,32767));
    p.lastPenTime = SDL_GetTicksNS()-40000000;
    trigger(32767);
    EXPECT(p.pressed[DsX] && p.pressed[DsY] && p.penDown && p.penX > 0);
    p.updateInput(false,false);
    EXPECT(!p.penDown && !p.pressed[DsX] && !p.pressed[DsY]);
    trigger(32767);
    EXPECT(!p.penDown);
    check(SDL_SetJoystickVirtualButton(joystick,SDL_GAMEPAD_BUTTON_NORTH,false));
    check(SDL_SetJoystickVirtualButton(joystick,SDL_GAMEPAD_BUTTON_WEST,false));
    check(SDL_SetJoystickVirtualAxis(joystick,SDL_GAMEPAD_AXIS_RIGHTX,0));
    trigger(-32768);
    p.settings = beforeDS;
    p.ds = false;
    p.settings.toggleSpeed = false;
    trigger(-32768);
    trigger(32767);
    EXPECT(p.speed.active && p.audioRate == 3.f && p.gain > 0);
    EXPECT(p.correctingPitch && SDL_GetAudioStreamFrequencyRatio(p.stream) == 1.f);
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
    p.settings.toggleSpeed = true;
    trigger(32767);
    trigger(-32768);
    EXPECT(p.speed.active);
    p.menu.open(p.settings);
    p.updateInput(true,false);
    EXPECT(p.paused && p.speed.active);
    p.resume();
    p.updateInput(true,false);
    p.updateInput(true,false);
    EXPECT(!p.paused && p.speed.active);
    p.updateInput(false,true);
    EXPECT(p.paused && p.speed.active);
    p.updateInput(true,false);
    EXPECT(!p.paused && p.speed.active);
    trigger(32767);
    trigger(-32768);
    EXPECT(!p.speed.active);
    const auto originalBindings = p.settings;
    p.settings.speedPad = SDL_GAMEPAD_BUTTON_LEFT_STICK;
    p.settings.exitPad = Settings::leftTrigger;
    auto buttons = [&](bool l3, bool l1, bool r1) {
        check(SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_LEFT_STICK,l3));
        check(SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,l1));
        check(SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,r1));
        SDL_UpdateJoysticks();
        p.updateInput(true,false);
    };
    for (bool toggle : {false,true}) {
        p.settings.toggleSpeed = toggle;
        buttons(true,false,false);
        buttons(true,true,false);
        EXPECT(p.speed.active && p.pressed[L] && !p.pressed[R]);
        EXPECT(p.settings.speedSteps == originalBindings.speedSteps);
        buttons(true,false,true);
        EXPECT(p.speed.active && !p.pressed[L] && p.pressed[R]);
        EXPECT(p.settings.speedSteps == originalBindings.speedSteps);
        buttons(false,true,true);
        EXPECT(p.speed.active == toggle && p.pressed[L] && p.pressed[R]);
        if (toggle) buttons(true,false,false);
        buttons(false,false,false);
        EXPECT(!p.speed.active);
    }
    p.settings = originalBindings;
    p.settings.toggleSpeed = false;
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

    Settings legacy;
    legacy.buttons[Select] = SDL_GAMEPAD_BUTTON_WEST;
    legacy.buttons[Start] = SDL_GAMEPAD_BUTTON_NORTH;
    legacy.exitPad = Settings::leftTrigger;
    legacy.save(file);
    EXPECT(Settings::load(file) == legacy);
    std::ifstream input(file);
    std::string json, line;
    while (std::getline(input,line))
        if (line.find("touchpadExitLayout") == std::string::npos) json += line + "\n";
    input.close();
    std::ofstream(file) << json;
    legacy.exitPad = SDL_GAMEPAD_BUTTON_TOUCHPAD;
    EXPECT(Settings::load(file) == legacy);
    std::ofstream(file) << "{broken";
    bool rejected = false;
    try { Settings::load(file); } catch (const std::runtime_error&) { rejected = true; }
    EXPECT(rejected && fs::file_size(file) == 7);
}

void verifyLink(const fs::path&, const fs::path&, const fs::path&, const fs::path&, int profile = 2);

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
    auto fallback = shortcuts::create(root,fixture,game,3);
    verifyLink(fallback,fixture,game / "game.ico",fs::u8path(SDL_GetBasePath()) / "ROMGarden.Player.exe",3);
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
    EXPECT(!menu.active && p.notification == "Screenshot saved" && p.notificationUntil > SDL_GetTicks());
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
    EXPECT(menu.cheats && !menu.codesEnabled);
    EXPECT(cheatLines("12345678+abc-def-123",false).at(1) == "ABC-DEF-123");
    EXPECT(cheatLines("0123456789abcdef",true).front() == "01234567 89ABCDEF");
    confirm();
    menu.typeCode("invalid!");
    EXPECT(!menu.notice.empty() && menu.codeDraft.empty());
    menu.typeCode("1234");
    confirm();
    EXPECT(menu.editingCodes && !menu.notice.empty() && session.save->cheatCodes().empty());
    press(SDL_GAMEPAD_BUTTON_WEST);
    menu.typeCode("82000000 0001\r\n82000002 0002");
    confirm();
    EXPECT(!menu.editingCodes && !menu.codesEnabled && session.save->cheatCodes()=="82000000 0001+82000002 0002");
    press(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    confirm();
    EXPECT(menu.codesEnabled);
    session.core->run();
    EXPECT(!p.failed);
    confirm();
    EXPECT(!menu.codesEnabled);
    press(SDL_GAMEPAD_BUTTON_EAST);
    menu.row = 9;
    confirm();
    EXPECT(menu.confirmRestart && menu.active);
    press(SDL_GAMEPAD_BUTTON_EAST);
    EXPECT(!menu.confirmRestart && menu.active);
    confirm();
    confirm();
    EXPECT(!menu.active && session.core->saveRam()[17] == 31);
    open();
    menu.row = 4;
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
    EXPECT(session.save->cheatCodes().empty() && !menu.codesEnabled);
    session.core->run();
    EXPECT(session.core->saveRam()[17] != 31);
    session.core->saveRam()[17] = 42;
    open();
    menu.row = 2;
    confirm();
    EXPECT(menu.backups.size() == 1);
    session.core->saveRam()[17] = 54;
    session.save->flush(session.core->saveRam());
    menu.row = 3;
    confirm();
    confirm();
    EXPECT(!menu.active && session.core->saveRam()[17] == 42);
    open();
    menu.row = 4;
    confirm();
    press(SDL_GAMEPAD_BUTTON_DPAD_UP);
    confirm();
    EXPECT(menu.confirmSwitch && Save::selected(game) == 2);
    confirm();
    EXPECT(!menu.active && menu.profile == 1 && session.core->saveRam()[17] == 31);
    for (int slot : {0,9}) {
        open();
        menu.slot = slot;
        menu.row = 0;
        confirm();
        confirm();
        EXPECT(menu.confirmState && menu.notice.empty());
        confirm();
        EXPECT(menu.active && menu.notice == (slot ? "State saved to Slot 9." : "State saved to Quick."));
        p.drawOverlay();
        menu.row = 1;
        confirm();
        confirm();
        EXPECT(menu.confirmState);
        confirm();
        EXPECT(!menu.active && p.notification == (slot ? "Loaded Slot 9" : "Loaded Quick"));
        EXPECT(p.notificationUntil > SDL_GetTicks());
    }
    // The file can disappear after the picker has listed a populated slot.
    open();
    menu.slot = 9;
    menu.row = 1;
    confirm();
    confirm();
    EXPECT(menu.confirmState);
    const auto states = game / "Profiles/default/States";
    fs::remove(states / "slot-9.state");
    confirm();
    EXPECT(menu.active && menu.notice == "Empty state slot" && !p.notificationUntil);
    // Block the destination without touching any user data.
    fs::create_directory(states / "slot-9.state");
    menu.row = 0;
    confirm();
    confirm();
    confirm();
    EXPECT(menu.active && !menu.notice.empty() && !menu.notice.starts_with("State saved"));
    EXPECT(!p.notificationUntil && !session.save->readState(0).empty());
    p.resume();
    p.notificationUntil = 0;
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

// Local opt-in only. Never open a user's profile or write beside their ROM.
void dsPreview(const fs::path& root) {
    auto dll = _wgetenv(L"ROMGARDEN_TEST_DLL");
    auto path = _wgetenv(L"ROMGARDEN_TEST_NDS");
    EXPECT(dll && path);
    std::ifstream source(path, std::ios::binary | std::ios::ate);
    EXPECT(source && source.tellg() > 1024 && source.tellg() <= 512*1024*1024);
    std::vector<char> rom(static_cast<size_t>(source.tellg()));
    EXPECT(source.seekg(0).read(rom.data(), rom.size()));
    auto game = Save::gameFolder(root,rom);
    {
        std::atomic<int> shortReads{};
        Player p;
        Core core(dll,p);
        auto timing = core.load(rom);
        Save save(game,1,core.version());
        save.restore(core.saveRam());
        // melonDS copies frontend save RAM into its cartridge on the first frame.
        EXPECT(!core.saveRam().empty());
        core.saveRam().front() = 10;
        save.flush(core.saveRam());
        p.config = root / "preview.json";
        p.open("DS test",timing,true);
        p.testing = false;
        for (int i = 0; i < 180; ++i) core.run();
        EXPECT(p.texture && p.heard && p.width == 256 && p.height == 384);
        p.speed.active = true;
        p.updateInput(true,false);
        EXPECT(p.correctingPitch && p.audioRate == 3.f);
        check(SDL_SetAudioStreamGetCallback(p.stream, [](void* data, SDL_AudioStream*, int missing, int) {
            if (missing > 0) ++*static_cast<std::atomic<int>*>(data);
        }, &shortReads));
        auto start = SDL_GetTicksNS(), next = start;
        for (int i = 0; i < 1080; ++i) {
            if (i == 36) shortReads = 0; // Ignore the first 200 ms of startup.
            core.run();
            p.pace(next, Uint64(1e9 / timing.fps));
        }
        check(SDL_SetAudioStreamGetCallback(p.stream, nullptr, nullptr));
        std::cout << "Audio requests short of samples after warmup: " << shortReads.load() << '\n';
        std::cout << "3x test, 1080 frames in " << (SDL_GetTicksNS()-start)/1000000 << " ms\n";
        p.speed.active = false;
        p.updateInput(true,false);
        EXPECT(!p.failed && !p.correctingPitch);
        EXPECT(core.saveRam().front() == 10);
        save.backup();
        save.writeState(1,core.snapshot());
        EXPECT(core.loadState(save.readState(1)));
        core.run();
        EXPECT(core.saveRam().front() == 10);
    }
    Player second;
    Core reopened(dll,second);
    auto timing = reopened.load(rom);
    Save save(game,1,reopened.version());
    save.restore(reopened.saveRam());
    EXPECT(reopened.saveRam().front() == 10);
    second.config = root / "preview.json";
    second.open("Reopen",timing,true);
    reopened.run();
    EXPECT(reopened.loadState(save.readState(1)));
    reopened.run();
    EXPECT(reopened.saveRam().front() == 10);
    std::cout << "Save and state reopened\n";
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
        if (argc == 2 && std::string_view(argv[1]) == "--ds-preview") {
            dsPreview(dir);
        } else if (argc == 2 && std::string_view(argv[1]) == "--preview") {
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
            preview.confirmState = true;
            check(preview.draw(renderer,nullptr));
            check(SDL_SaveBMP(surface,"save-confirm.bmp"));
            preview.confirmState = false;
            preview.pending = SaveAction::None;
            preview.cheats = true;
            check(preview.draw(renderer,nullptr));
            check(SDL_SaveBMP(surface,"cheats.bmp"));
            preview.editingCodes = true;
            check(preview.draw(renderer,nullptr));
            check(SDL_SaveBMP(surface,"edit-codes.bmp"));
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
        if (argc != 2 || std::string_view(argv[1]) != "--ds-preview") {
            exercise(dir / "player.json");
            switchProfiles(dir, argc == 2 && std::string_view(argv[1]) == "--benchmark");
        }
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        status = 1;
    }
    SDL_Quit();
    fs::remove(dir / "player.json");
    fs::remove_all(dir);
    return status;
}
