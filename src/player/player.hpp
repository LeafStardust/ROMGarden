#pragma once
#include "core.hpp"
#include "menu.hpp"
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
    bool triggerHeld{}, triggerTap{};
    unsigned shoulderMask{}, consumed{};
    Uint64 speedNotice{};
    float audioRate = 1.f;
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
    fs::path config;
    bool paused{}, suppress{}, testing{};
    float gain = -1;
    // Keep half a second of unscaled stereo audio for previews while the core is paused.
    std::vector<int16_t> recent;
    size_t cursor{};
    bool previewing{};
    bool exitArmed{}, exitHeld{};
    Uint64 exitStart{};
    static constexpr Uint64 exitDuration = 1000;

    Uint64 shotUntil{};
    bool shotSaved{};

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

    void drawExitHold(Uint64 now) {
        if (!exitHeld || now < exitStart) return;
        const float progress = std::min(1.f,float(now-exitStart)/exitDuration);
        SDL_FRect box{float(width)/2-50,float(height)-27,100,22};
        SDL_SetRenderDrawColor(renderer,16,21,31,255);
        SDL_RenderFillRect(renderer,&box);
        SDL_SetRenderDrawColor(renderer,241,245,249,255);
        SDL_RenderDebugText(renderer,box.x+25,box.y+7,"Hold exit");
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
            (!width || SDL_SetRenderLogicalPresentation(renderer, width, height,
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
        settings = Settings::load(config);
        check(SDL_CreateWindowAndRenderer(title, 960, 640,
            test ? SDL_WINDOW_HIDDEN : SDL_WINDOW_RESIZABLE, &window, &renderer));
        display();
        SDL_AudioSpec spec{SDL_AUDIO_S16, 2, static_cast<int>(timing.sampleRate)};
        recent.resize((spec.freq / 2) * 2);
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
            !SDL_RenderClear(renderer) || !SDL_RenderTexture(renderer, texture, nullptr, nullptr) ||
            !hint.draw(renderer, settings, pad, SDL_GetTicks());
        if ((speed.active && settings.speedIndicator) || SDL_GetTicks() < speedNotice) {
            std::string label = (speed.active ? ">> " : "FF ") + settings.speedLabel();
            SDL_FRect box{3,3,float(label.size()*8+8),14};
            SDL_SetRenderDrawColor(renderer,16,21,31,255);
            SDL_RenderFillRect(renderer,&box);
            SDL_SetRenderDrawColor(renderer,133,224,178,255);
            SDL_RenderDebugText(renderer,7,6,label.c_str());
            SDL_SetRenderDrawColor(renderer,0,0,0,255);
        }
        if (SDL_GetTicks() < shotUntil) {
            SDL_FRect bar{0, float(height)-16, 148, 16};
            SDL_SetRenderDrawColor(renderer, 20, 29, 39, 255);
            SDL_RenderFillRect(renderer, &bar);
            SDL_SetRenderDrawColor(renderer, 235, 240, 245, 255);
            SDL_RenderDebugText(renderer, 4, bar.y + 4, shotSaved ? "Screenshot saved" : "Screenshot failed");
            SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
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
        check(SDL_RenderTexture(renderer, texture, nullptr, nullptr));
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
        if (menu.draft != settings) {
            try {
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
                speed.active = false;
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
            } else if ((key && e.key.scancode == SDL_SCANCODE_F1) ||
                       (button && (reserved(static_cast<SDL_GamepadButton>(e.gbutton.button)) ||
                        (e.gbutton.button == SDL_GAMEPAD_BUTTON_LEFT_STICK && settings.leftStickFree())))) {
                menu.open(settings);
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
            bool down = settings.exitPad < 0 ?
                SDL_GetGamepadAxis(pad, settings.exitPad == Settings::leftTrigger ?
                    SDL_GAMEPAD_AXIS_LEFT_TRIGGER : SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 24000 :
                SDL_GetGamepadButton(pad, static_cast<SDL_GamepadButton>(settings.exitPad));
            if (exitShortcut(down, SDL_GetTicks())) menu.requestExit(settings, true);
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

    bool speedButton(bool enabled) {
        const bool trigger = padDown(settings.speedPad);
        const bool modifier = settings.speedPad == Settings::rightTrigger;
        const auto left = SDL_GAMEPAD_BUTTON_LEFT_SHOULDER;
        const auto right = SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER;
        const unsigned shoulders = unsigned(padDown(left)) | (unsigned(padDown(right)) << 1);
        const unsigned pressedNow = shoulders & ~shoulderMask;
        shoulderMask = shoulders;
        consumed &= shoulders;
        if (!enabled || !modifier) {
            triggerHeld = trigger;
            triggerTap = false;
            return trigger;
        }
        if (trigger && !triggerHeld) triggerTap = true;
        if (trigger && pressedNow) {
            const int button = pressedNow == 1 ? left : right;
            if (pressedNow != 3 && settings.exitPad != button && settings.shotPad != button) {
                consumed |= pressedNow;
                triggerTap = false;
                int steps = settings.speedSteps ? settings.speedSteps + (pressedNow == 1 ? -1 : 1) : 16;
                settings.speedSteps = std::clamp(steps,3,16);
                speedNotice = SDL_GetTicks()+1250;
            }
        }
        // In Toggle mode only a release without a speed adjustment toggles.
        const bool tap = !trigger && triggerHeld && triggerTap;
        triggerHeld = trigger;
        return settings.toggleSpeed ? tap : trigger;
    }

    void updateInput(bool focused, bool minimized) {
        std::fill_n(pressed, Count, false);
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
        const bool enabled = focused && !minimized && !paused && !testing && !suppress;
        const bool down = speedButton(enabled) ||
            (settings.speedKey != SDL_SCANCODE_UNKNOWN && keys[settings.speedKey]);
        // Pause the toggle with the menu. Track the button across resume so
        // a held input cannot toggle again or leak into gameplay.
        if (settings.toggleSpeed && focused && !minimized && (menu.active || suppress))
            speed.held = down;
        else speed.update(enabled, down, settings.toggleSpeed);
        if (speed.active) hint.dismissed = true;
        float rate = !paused && speed.active && settings.speedAudio && settings.speedSteps ? settings.speedSteps / 2.f : 1.f;
        if (!paused && speed.active && rate == 1.f) state.gain = 0;
        if (stream && rate != audioRate) {
            check(SDL_ClearAudioStream(stream));
            check(SDL_SetAudioStreamFrequencyRatio(stream, rate));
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
        for (int i = 0; i < Count; ++i) {
            const auto button = settings.buttons[i];
            const bool used = (button == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER && (consumed & 1)) ||
                              (button == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER && (consumed & 2));
            pressed[i] = keys[settings.keys[i]] || (!used && pad && SDL_GetGamepadButton(pad,button));
        }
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
            std::fill_n(pressed, Count, false);
        }
        if (std::ranges::any_of(pressed, [](bool down) { return down; })) hint.dismissed = true;
    }
};
