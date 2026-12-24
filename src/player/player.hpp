#pragma once
#include "core.hpp"
#include "menu.hpp"
#include "tempo.hpp"
#include <SDL3/SDL.h>
#include <algorithm>
#include <stdexcept>
#include <vector>

namespace fs = std::filesystem;

inline void check(bool ok) {
    if (!ok) throw std::runtime_error(SDL_GetError());
}

struct Player : Host {
    SDL_Window* window{};
    SDL_Renderer* renderer{};
    SDL_Texture* texture{};
    SDL_Texture* overlay{};
    std::vector<Uint16> frame;
    SDL_AudioStream* stream{};
    SDL_Gamepad* pad{};
    unsigned width{}, height{};
    bool failed{}, heard{};
    Settings settings;
    FastForward speed;
    float audioRate = 1.f;
    Tempo tempo;
    bool correctingPitch{};
    Uint64 lastVideo{};
    void pace(Uint64& next, Uint64 interval) const {
        auto period = speed.period(interval, settings.speedSteps);
        auto now = SDL_GetTicksNS();
        if (!period) {
            next = now;
            return;
        }
        next += period;
        if (next > now) SDL_DelayPrecise(next - now);
        else if (now - next > period * 3) next = now;
    }
    Menu menu;
    StartupHint hint;
    fs::path config, screenConfig;
    struct Screens {
        int w, h;
        SDL_FRect top, bottom;
    };
    Screens screens() const {
        auto [layout,gap,swap] = settings.screens;
        Screens s{256,192,{0,0,256,192},{}};
        if (layout == 0) {
            s.h = 384 + gap;
            s.bottom = {0,float(192+gap),256,192};
        } else if (layout != 4) {
            int size = layout == 1 ? 256 : layout == 2 ? 128 : 85;
            s.w += gap + size;
            s.bottom = {float(256+gap),96-size*.375f,float(size),size*.75f};
        }
        if (swap) std::swap(s.top,s.bottom);
        return s;
    }
    bool shortcutFree(SDL_Scancode key) const {
        return key != settings.exitKey && key != settings.shotKey && key != settings.speedKey &&
               std::find(settings.keys.begin(),settings.keys.end(),key) == settings.keys.end();
    }
    bool drawGame() {
        if (!ds) return SDL_RenderTexture(renderer,texture,nullptr,nullptr);
        auto s = screens();
        SDL_FRect top{0,0,256,192}, bottom{0,192,256,192};
        return (!s.top.w || SDL_RenderTexture(renderer,texture,&top,&s.top)) &&
               (!s.bottom.w || SDL_RenderTexture(renderer,texture,&bottom,&s.bottom));
    }
    bool paused{}, suppress{}, testing{};
    float gain = -1;
    // Keep half a second of unscaled stereo audio for previews while the core is paused.
    std::vector<int16_t> recent;
    size_t cursor{};
    bool previewing{};
    bool exitArmed{}, exitHeld{};
    Uint64 exitStart{};
    static constexpr Uint64 exitDuration = 1000;

    Uint64 notificationUntil{};
    std::string notification;
    void notify(std::string message) {
        notification = std::move(message);
        notificationUntil = SDL_GetTicks() + 2000;
    }

    bool exitShortcut(bool down, Uint64 now) {
        if (!down) {
            exitArmed = true;
            exitHeld = false;
        } else if (exitArmed && !exitHeld) {
            exitHeld = true;
            exitStart = now;
        }
        return exitArmed && exitHeld && now - exitStart >= exitDuration;
    }

    void handleExitButton(bool down, Uint64 now) {
        const bool tap = settings.exitPad == SDL_GAMEPAD_BUTTON_TOUCHPAD &&
            exitHeld && !down && now - exitStart < 350;
        if (exitShortcut(down,now)) menu.requestExit(settings, true);
        else if (tap) {
            menu.open(settings);
            menu.gamepad = true;
        }
    }

    void drawExitHold(Uint64 now) {
        if (!exitHeld || now < exitStart) return;
        const float progress = std::min(1.f,float(now-exitStart)/exitDuration);
        const bool touch = settings.exitPad == SDL_GAMEPAD_BUTTON_TOUCHPAD && pad &&
            SDL_GamepadHasButton(pad,SDL_GAMEPAD_BUTTON_TOUCHPAD);
        const float span = touch ? 142.f : 118.f;
        SDL_FRect box{((ds ? screens().w : width)-span)/2,float(ds ? screens().h : height)-27,span,22};
        SDL_SetRenderDrawColor(renderer,16,21,31,255);
        SDL_RenderFillRect(renderer,&box);
        SDL_SetRenderDrawColor(renderer,241,245,249,255);
        if (touch) {
            const float x = box.x+25, y = box.y+5;
            SDL_FPoint outline[]{{x,y},{x+20,y},{x+18,y+12},{x+2,y+12},{x,y}};
            SDL_RenderLines(renderer,outline,5);
            SDL_RenderLine(renderer,x+10,y+2,x+10,y+8);
            SDL_RenderLine(renderer,x+7,y+5,x+10,y+8);
            SDL_RenderLine(renderer,x+13,y+5,x+10,y+8);
        }
        SDL_RenderDebugText(renderer,box.x+(touch ? 50 : 25),box.y+7,"(Hold) Exit");
        for (int i=0; i<64; ++i) {
            const float angle = i * 6.2831853f/64;
            if (i < progress*64) SDL_SetRenderDrawColor(renderer,133,224,178,255);
            else SDL_SetRenderDrawColor(renderer,70,84,105,255);
            SDL_FRect dot{box.x+11+7*SDL_sinf(angle),box.y+10-7*SDL_cosf(angle),2,2};
            SDL_RenderFillRect(renderer,&dot);
        }
        SDL_SetRenderDrawColor(renderer,0,0,0,255);
    }

    bool presentation() {
        return SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255) &&
            (!width || SDL_SetRenderLogicalPresentation(renderer, ds ? screens().w : width, ds ? screens().h : height,
                settings.integerScale ? SDL_LOGICAL_PRESENTATION_INTEGER_SCALE :
                SDL_LOGICAL_PRESENTATION_LETTERBOX));
    }

    void display() {
        if (!testing) {
            check(SDL_SetWindowFullscreenMode(window, nullptr));
            check(SDL_SetWindowFullscreen(window, settings.display != 0));
            check(SDL_SyncWindow(window));
        }
        check(presentation());
    }

    ~Player() {
        if (pad) SDL_CloseGamepad(pad);
        if (stream) SDL_DestroyAudioStream(stream);
        SDL_DestroyTexture(texture);
        SDL_DestroyTexture(hint.panel);
        SDL_DestroyTexture(overlay);
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
    }

    void open(const char* title, Timing timing, bool test) {
        testing = test;
        settings = Settings::load(config, ds);
        if (ds && !screenConfig.empty()) settings.screens = DsDisplay::load(screenConfig);
        SDL_Rect usable{};
        int scale = ds && SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(),&usable) && usable.h >= 840 ? 2 : 1;
        const float zoom = scale == 2 ? 2.f : 1.5f;
        check(SDL_CreateWindowAndRenderer(title, ds ? int(screens().w*zoom) : 960, ds ? int(screens().h*zoom) : 640,
            test ? SDL_WINDOW_HIDDEN : SDL_WINDOW_RESIZABLE, &window, &renderer));
        display();
        SDL_AudioSpec spec{SDL_AUDIO_S16, 2, static_cast<int>(timing.sampleRate)};
        recent.resize((spec.freq / 2) * 2);
        tempo.configure(spec.freq);
        stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
        if (stream) check(SDL_ResumeAudioStreamDevice(stream));
        else SDL_Log("Playing without audio: %s", SDL_GetError());
    }

    void video(const void* pixels, unsigned w, unsigned h, size_t pitch) override {
        if (failed) return;
        auto now = SDL_GetTicksNS();
        if (speed.active && now - lastVideo < 12000000) return;
        lastVideo = now;
        if (width != w || height != h) {
            width = w;
            height = h;
            SDL_DestroyTexture(texture);
            texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB565,
                SDL_TEXTUREACCESS_STREAMING, w, h);
            if (!texture || !SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST) ||
                !presentation()) {
                failed = true;
                return;
            }
        }
        frame.resize(size_t(w)*h);
        for (unsigned y = 0; y < h; ++y)
            SDL_memcpy(frame.data()+y*w, static_cast<const Uint8*>(pixels)+y*pitch, w*sizeof(Uint16));
        failed = !SDL_UpdateTexture(texture, nullptr, pixels, static_cast<int>(pitch)) ||
            !SDL_RenderClear(renderer) || !drawGame() ||
            !hint.draw(renderer, settings, pad, SDL_GetTicks());
        if (speed.active && settings.speedIndicator) {
            std::string label = ">> " + settings.speedLabel();
            SDL_FRect box{3,3,float(label.size()*8+8),14};
            SDL_SetRenderDrawColor(renderer,16,21,31,255);
            SDL_RenderFillRect(renderer,&box);
            SDL_SetRenderDrawColor(renderer,133,224,178,255);
            SDL_RenderDebugText(renderer,7,6,label.c_str());
            SDL_SetRenderDrawColor(renderer,0,0,0,255);
        }
        if (SDL_GetTicks() < notificationUntil) {
            const float span = float(notification.size()*8+12);
            SDL_FRect bar{(float(ds ? screens().w : width)-span)/2, float(ds ? screens().h : height)-20, span, 16};
            SDL_SetRenderDrawColor(renderer, 20, 29, 39, 255);
            SDL_RenderFillRect(renderer, &bar);
            SDL_SetRenderDrawColor(renderer, 235, 240, 245, 255);
            SDL_RenderDebugText(renderer, bar.x + 6, bar.y + 4, notification.c_str());
            SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        }
        if (ds && pad && showPen && screens().bottom.w) {
            auto b = screens().bottom;
            float stylusX = b.x + this->stylusX*b.w/256;
            float stylusY = b.y + (this->stylusY-192)*b.h/192;
            SDL_FRect cursor{stylusX-3,stylusY-3,7,7};
            SDL_SetRenderDrawColor(renderer,0,0,0,255);
            SDL_RenderRect(renderer,&cursor);
            SDL_SetRenderDrawColor(renderer,penDown ? 133 : 255,255,penDown ? 178 : 255,255);
            SDL_RenderLine(renderer,stylusX-2,stylusY,stylusX+2,stylusY);
            SDL_RenderLine(renderer,stylusX,stylusY-2,stylusX,stylusY+2);
            SDL_SetRenderDrawColor(renderer,0,0,0,255);
        }
        if (exitHeld) drawExitHold(SDL_GetTicks());
        if (!SDL_RenderPresent(renderer)) failed = true;
    }

    void drawOverlay() {
        if (!texture) {
            check(menu.draw(renderer, pad));
            return;
        }
        check(presentation());
        check(SDL_RenderClear(renderer));
        check(drawGame());
        check(SDL_SetRenderLogicalPresentation(renderer, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED));
        check(SDL_SetRenderDrawBlendMode(renderer,SDL_BLENDMODE_BLEND));
        check(SDL_SetRenderDrawColor(renderer,6,10,18,150));
        check(SDL_RenderFillRect(renderer,nullptr));
        check(menu.draw(renderer, pad, &overlay));
        check(presentation());
    }

    void audio(const int16_t* data, size_t frames) override {
        if (!stream || !frames) return;
        if (speed.active && (!settings.speedAudio || !settings.speedSteps)) return;
        for (size_t i = 0; i < frames * 2; ++i) {
            recent[cursor++] = data[i];
            if (cursor == recent.size()) cursor = 0;
        }
        // Bound latency if playback stalls.
        if (correctingPitch) {
            const auto& clip = tempo.push(data, frames, settings.speedSteps);
            if (clip.empty()) return;
            data = clip.data();
            frames = clip.size() / 2;
        }
        if (SDL_GetAudioStreamQueued(stream) > 32768) return;
        if (SDL_PutAudioStreamData(stream, data, static_cast<int>(frames * 4))) heard = true;
        else failed = true;
    }

    void previewVolume() {
        if (!stream) return;
        check(SDL_ClearAudioStream(stream));
        previewing = !menu.draft.muted && menu.draft.volume > 0;
        gain = previewing ? menu.draft.volume / 100.f : 0.f;
        check(SDL_SetAudioStreamGain(stream, gain));
        if (!previewing) return;

        auto clip = recent;
        std::rotate(clip.begin(), clip.begin() + cursor, clip.end());
        // Silent scenes still need audible feedback. Fade the edges to avoid clicks.
        bool silent = std::ranges::none_of(clip, [](int sample) { return SDL_abs(sample) > 64; });
        int frames = int(clip.size() / 2);
        int fade = std::max(1, frames / 40);
        for (int i = 0; i < frames; ++i) {
            float envelope = float(std::min({i, frames - i - 1, fade})) / fade;
            if (silent) {
                float t = 0.5f * i / frames;
                clip[2*i] = clip[2*i+1] = int16_t(5500 * SDL_sinf(2.f * SDL_PI_F * 440 * t)
                    * std::max(0.f, 1.f - 5.f * t));
            }
            clip[2*i] = int16_t(clip[2*i] * envelope);
            clip[2*i+1] = int16_t(clip[2*i+1] * envelope);
        }
        check(SDL_PutAudioStreamData(stream, clip.data(), int(clip.size() * sizeof(int16_t))));
        check(SDL_FlushAudioStream(stream));
    }

    void resume() {
        bool modeChanged = menu.draft.display != settings.display;
        bool resized = ds && menu.draft.screens != settings.screens;
        if (menu.draft != settings) {
            try {
                if (resized && !screenConfig.empty()) menu.draft.screens.save(screenConfig);
                menu.draft.save(config);
            } catch (const std::exception&) {
                menu.notice = "Save failed. Back discards changes.";
                return;
            }
            settings = menu.draft;
        }
        menu.active = false;
        exitArmed = exitHeld = false;
        suppress = true;
        if (modeChanged) display();
        else check(presentation());
        if (resized && !testing && !settings.display && !(SDL_GetWindowFlags(window) & SDL_WINDOW_MAXIMIZED)) {
            auto s = screens();
            SDL_Rect usable{};
            float zoom = 2.f;
            if (SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(window),&usable))
                zoom = std::min({zoom,(usable.w-32.f)/s.w,(usable.h-72.f)/s.h});
            check(SDL_SetWindowSize(window,int(s.w*zoom),int(s.h*zoom)));
            check(SDL_SetWindowPosition(window,SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED));
        }
    }

    bool poll() {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
                return false;
            if (e.type == SDL_EVENT_GAMEPAD_ADDED && !pad) {
                pad = SDL_OpenGamepad(e.gdevice.which);
                hint.gamepad = pad != nullptr;
            }
            if (e.type == SDL_EVENT_GAMEPAD_REMOVED && pad &&
                e.gdevice.which == SDL_GetGamepadID(pad)) {
                SDL_CloseGamepad(pad);
                pad = nullptr;
                speed.active = false;
                menu.gamepad = false;
                exitArmed = exitHeld = false;
                if (!testing && settings.pauseDisconnect) menu.open(settings, true);
            }
            if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
                if (!settings.toggleSpeed) speed.active = false;
                suppress = true;
                exitArmed = exitHeld = false;
            }
            if (SDL_GetKeyboardFocus() != window) continue;
            if (menu.editingCodes && e.type == SDL_EVENT_TEXT_INPUT) {
                menu.typeCode(e.text.text);
                continue;
            }
            if (menu.renaming && e.type == SDL_EVENT_TEXT_INPUT) {
                menu.typeName(e.text.text);
                continue;
            }
            if (e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && menu.active && pad &&
                e.gaxis.which == SDL_GetGamepadID(pad) && e.gaxis.value > 24000 &&
                (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || e.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)) {
                if (menu.bindExit(e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ?
                    Settings::leftTrigger : Settings::rightTrigger)) menu.gamepad = true;
            }
            bool key = e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat;
            bool button = e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && pad &&
                e.gbutton.which == SDL_GetGamepadID(pad);
            if (!key && !button) continue;
            hint.gamepad = button;
            menu.gamepad = button;
            if (menu.active) {
                if (menu.notice.starts_with("Save failed.") && !menu.capturing && menu.pending == SaveAction::None &&
                    ((key && e.key.scancode == SDL_SCANCODE_ESCAPE) ||
                     (button && e.gbutton.button == SDL_GAMEPAD_BUTTON_EAST)))
                    menu.draft = settings;
                int volume = menu.draft.volume;
                bool muted = menu.draft.muted;
                if (menu.handle(e)) resume();
                else if (volume != menu.draft.volume || muted != menu.draft.muted) previewVolume();
                if (menu.quit) return false;
                if (menu.action != SaveAction::None) break;
            } else if (button && e.gbutton.button == SDL_GAMEPAD_BUTTON_TOUCHPAD &&
                       settings.exitPad == SDL_GAMEPAD_BUTTON_TOUCHPAD) {
                exitShortcut(true,SDL_GetTicks());
            } else if ((key && e.key.scancode == SDL_SCANCODE_F1) ||
                       (button && (reserved(static_cast<SDL_GamepadButton>(e.gbutton.button)) ||
                        (e.gbutton.button == SDL_GAMEPAD_BUTTON_LEFT_STICK && settings.leftStickFree())))) {
                menu.open(settings);
            } else if (ds && key && e.key.scancode == SDL_SCANCODE_F2 && shortcutFree(SDL_SCANCODE_F2)) {
                settings.screens.swap = !settings.screens.swap;
                penDown = false;
                penBlocked = true;
                try { if (!screenConfig.empty()) settings.screens.save(screenConfig); }
                catch (const std::exception&) { notify("Screen order not saved"); }
            } else if ((key && settings.shotKey && e.key.scancode == settings.shotKey) ||
                       (button && e.gbutton.button == settings.shotPad)) {
                menu.action = SaveAction::Screenshot;
                break;
            } else if (key && e.key.scancode == settings.exitKey) {
                menu.requestExit(settings, false);
                break;
            }
        }

        bool minimized = !testing && (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED);
        bool focused = !minimized && (testing || SDL_GetKeyboardFocus() == window);
        if (pad && focused && !menu.active && !testing) {
            const int binding = settings.effectiveExit(SDL_GamepadHasButton(pad,SDL_GAMEPAD_BUTTON_TOUCHPAD));
            bool down = binding < 0 ?
                SDL_GetGamepadAxis(pad, binding == Settings::leftTrigger ?
                    SDL_GAMEPAD_AXIS_LEFT_TRIGGER : SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 24000 :
                SDL_GetGamepadButton(pad, static_cast<SDL_GamepadButton>(binding));
            handleExitButton(down,SDL_GetTicks());
        } else exitArmed = exitHeld = false;
        updateInput(focused, minimized);
        if ((menu.renaming || menu.editingCodes) != SDL_TextInputActive(window)) {
            if (menu.renaming || menu.editingCodes) check(SDL_StartTextInput(window));
            else check(SDL_StopTextInput(window));
        }
        return true;
    }

    bool padDown(int binding) const {
        if (!pad || binding == SDL_GAMEPAD_BUTTON_INVALID) return false;
        if (binding >= 0) return SDL_GetGamepadButton(pad, static_cast<SDL_GamepadButton>(binding));
        return SDL_GetGamepadAxis(pad, binding == Settings::leftTrigger ?
            SDL_GAMEPAD_AXIS_LEFT_TRIGGER : SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 16000;
    }

    float stylusX = 128, stylusY = 288;
    Uint64 lastPenTime{};
    bool showPen{}, penBlocked{};
    void touch(float x, float y, bool down) {
        penDown = down && x >= 0 && x < 256 && y >= 192 && y < 384;
        if (!penDown) return;
        // Map the lower screen into the stacked Libretro pointer range.
        penX = static_cast<int16_t>((int(x)*2+1)*128-32768);
        penY = static_cast<int16_t>(((int(y)-192)*2+1)*32767/384);
        hint.dismissed = true;
    }
    void touchScreen(float x,float y) {
        auto b = screens().bottom;
        if (!b.w) { penDown = false; return; }
        touch((x-b.x)*256/b.w,192+(y-b.y)*192/b.h,true);
    }
    void updateStylus() {
        float mx, my;
        bool mouse = (SDL_GetMouseState(&mx,&my) & SDL_BUTTON_LMASK) && SDL_GetMouseFocus() == window;
        bool trigger = settings.exitPad != Settings::leftTrigger && settings.speedPad != Settings::leftTrigger &&
            padDown(Settings::leftTrigger);
        if (penBlocked) {
            penBlocked = mouse || trigger;
            if (penBlocked) return;
        }
        auto now = SDL_GetTicksNS();
        float seconds = float(std::min<Uint64>(now-lastPenTime,50000000))/1e9f;
        lastPenTime = now;
        if (mouse) {
            showPen = false;
            float x,y;
            if (SDL_RenderCoordinatesFromWindow(renderer,mx,my,&x,&y)) touchScreen(x,y);
            return;
        }
        if (!pad) return;
        auto axis = [&](SDL_GamepadAxis a) {
            float value = SDL_GetGamepadAxis(pad,a)/32768.f;
            return std::abs(value) < 0.2f ? 0.f : value*std::abs(value);
        };
        float dx = axis(SDL_GAMEPAD_AXIS_RIGHTX), dy = axis(SDL_GAMEPAD_AXIS_RIGHTY);
        if (dx || dy || trigger) showPen = true;
        stylusX = std::clamp(stylusX+dx*seconds*240,0.f,255.f);
        stylusY = std::clamp(stylusY+dy*seconds*240,192.f,383.f);
        touch(stylusX,stylusY,trigger && screens().bottom.w);
    }
    bool triggerHeld = false;
    void updateInput(bool focused, bool minimized) {
        std::fill_n(pressed, DsCount, false);
        microphone = false;
        penDown = false;
        if (!focused || minimized || menu.active || suppress) {
            penBlocked = true;
            showPen = false;
        }
        bool rt = padDown(Settings::rightTrigger);
        if (rt && !triggerHeld && focused && !minimized && !menu.active && !suppress &&
            settings.exitPad != SDL_GAMEPAD_BUTTON_TOUCHPAD && settings.triggerSettings() &&
            !SDL_GamepadHasButton(pad, SDL_GAMEPAD_BUTTON_TOUCHPAD)) {
            menu.open(settings);
            menu.gamepad = true;
        }
        triggerHeld = rt;
        if (menu.active) hint.dismissed = true;
        if (menu.active) {
            if (pad && focused && !minimized) {
                int volume = menu.draft.volume;
                bool muted = menu.draft.muted;
                menu.moveStick(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX),
                    SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY), SDL_GetTicks());
                if (volume != menu.draft.volume || muted != menu.draft.muted) previewVolume();
            } else menu.waitForCenter = true;
        }
        auto state = playback(settings, focused, minimized, menu.active);
        paused = state.paused;
        auto keys = SDL_GetKeyboardState(nullptr);
        bool down = (settings.speedKey != SDL_SCANCODE_UNKNOWN && keys[settings.speedKey]) ||
            padDown(settings.speedPad);
        // Pause the toggle with the menu. Track the button across resume so
        // a held input cannot toggle again or leak into gameplay.
        if (settings.toggleSpeed && (!focused || minimized || menu.active || suppress))
            speed.held = down;
        else speed.update(focused && !minimized && !paused && !testing && !suppress, down, settings.toggleSpeed);
        if (speed.active) hint.dismissed = true;
        float rate = !paused && speed.active && settings.speedAudio && settings.speedSteps ? settings.speedSteps / 2.f : 1.f;
        if (!paused && speed.active && rate == 1.f) state.gain = 0;
        const bool correct = rate > 1.f && settings.keepPitch;
        if (stream && (rate != audioRate || correct != correctingPitch)) {
            check(SDL_ClearAudioStream(stream));
            tempo.reset();
            correctingPitch = correct;
            check(SDL_SetAudioStreamFrequencyRatio(stream, correct ? 1.f : rate));
            audioRate = rate;
        }
        if (previewing) {
            if (menu.active && focused && !minimized) return;
            check(SDL_ClearAudioStream(stream));
            previewing = false;
        }
        if (stream && state.gain != gain) {
            if (state.gain == 0) check(SDL_ClearAudioStream(stream));
            check(SDL_SetAudioStreamGain(stream, state.gain));
            gain = state.gain;
        }
        if (!focused || paused || testing) return;
        if (ds && !suppress && !minimized) {
            updateStylus();
            microphone = keys[SDL_SCANCODE_F3] && shortcutFree(SDL_SCANCODE_F3);
        }
        for (size_t i = 0; i < settings.keys.size(); ++i)
            pressed[i] = keys[settings.keys[i]] || (pad && SDL_GetGamepadButton(pad, settings.buttons[i]));
        if (pad && settings.stick) {
            int limit = settings.deadzone * 32767 / 100;
            auto x = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX);
            auto y = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY);
            pressed[Left] |= x < -limit;
            pressed[Right] |= x > limit;
            pressed[Up] |= y < -limit;
            pressed[Down] |= y > limit;
        }
        // Don't carry a menu selection or a held direction into the game.
        if (suppress) {
            suppress = std::ranges::any_of(pressed, [](bool down) { return down; });
            std::fill_n(pressed, DsCount, false);
        }
        if (std::ranges::any_of(pressed, [](bool down) { return down; })) hint.dismissed = true;
    }
};
