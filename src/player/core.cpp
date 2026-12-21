#include "core.hpp"
#define NOMINMAX
#include <windows.h>
#include <libretro.h>
#include <stdexcept>

namespace {
// Libretro callbacks have no context parameter. Each Player owns exactly one core.
Host* output;
bool rgb565;

bool environment(unsigned cmd, void* data) {
    switch (cmd) {
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
        rgb565 = *static_cast<retro_pixel_format*>(data) == RETRO_PIXEL_FORMAT_RGB565;
        return rgb565;
    case RETRO_ENVIRONMENT_GET_CAN_DUPE:
        *static_cast<bool*>(data) = true;
        return true;
    default:
        return false;
    }
}

int16_t input(unsigned port, unsigned device, unsigned index, unsigned id) {
    if (port || device != RETRO_DEVICE_JOYPAD || index) return 0;
    switch (id) {
    case RETRO_DEVICE_ID_JOYPAD_A: return output->pressed[A];
    case RETRO_DEVICE_ID_JOYPAD_B: return output->pressed[B];
    case RETRO_DEVICE_ID_JOYPAD_SELECT: return output->pressed[Select];
    case RETRO_DEVICE_ID_JOYPAD_START: return output->pressed[Start];
    case RETRO_DEVICE_ID_JOYPAD_UP: return output->pressed[Up];
    case RETRO_DEVICE_ID_JOYPAD_DOWN: return output->pressed[Down];
    case RETRO_DEVICE_ID_JOYPAD_LEFT: return output->pressed[Left];
    case RETRO_DEVICE_ID_JOYPAD_RIGHT: return output->pressed[Right];
    case RETRO_DEVICE_ID_JOYPAD_L: return output->pressed[L];
    case RETRO_DEVICE_ID_JOYPAD_R: return output->pressed[R];
    default: return 0;
    }
}

template<class T> T symbol(HMODULE module, const char* name) {
    auto proc = GetProcAddress(module, name);
    if (!proc) throw std::runtime_error(std::string("Missing core export: ") + name);
    return reinterpret_cast<T>(proc);
}
}

struct Core::Api {
    HMODULE module;
#define ENTRY(fn) decltype(&retro_##fn) fn = symbol<decltype(&retro_##fn)>(module, "retro_" #fn)
    ENTRY(api_version);
    ENTRY(init);
    ENTRY(deinit);
    ENTRY(set_environment);
    ENTRY(set_video_refresh);
    ENTRY(set_audio_sample);
    ENTRY(set_audio_sample_batch);
    ENTRY(set_input_poll);
    ENTRY(set_input_state);
    ENTRY(load_game);
    ENTRY(unload_game);
    ENTRY(get_system_av_info);
    ENTRY(get_system_info);
    ENTRY(serialize_size);
    ENTRY(serialize);
    ENTRY(unserialize);
    ENTRY(get_memory_data);
    ENTRY(get_memory_size);
    ENTRY(run);
    decltype(&retro_cheat_reset) clearCheats = reinterpret_cast<decltype(&retro_cheat_reset)>(GetProcAddress(module,"retro_cheat_reset"));
    decltype(&retro_cheat_set) addCheat = reinterpret_cast<decltype(&retro_cheat_set)>(GetProcAddress(module,"retro_cheat_set"));
#undef ENTRY
};

Core::Core(const std::filesystem::path& dll, Host& host) : api(nullptr) {
    auto module = LoadLibraryExW(dll.c_str(), nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!module) throw std::runtime_error("Cannot load Cores/mgba_libretro.dll (Windows error "
        + std::to_string(GetLastError()) + "). Extract the complete x64 package.");
    try {
        api = new Api{module};
        if (api->api_version() != RETRO_API_VERSION)
            throw std::runtime_error("Unsupported Libretro API version");
    } catch (...) {
        delete api;
        FreeLibrary(module);
        throw;
    }
    output = &host;
    api->set_environment(environment);
    api->set_video_refresh([](const void* data, unsigned w, unsigned h, size_t pitch) {
        if (data) output->video(data, w, h, pitch);
    });
    api->set_audio_sample([](int16_t l, int16_t r) {
        int16_t pair[]{l, r};
        output->audio(pair, 1);
    });
    api->set_audio_sample_batch([](const int16_t* data, size_t frames) {
        output->audio(data, frames);
        return frames;
    });
    api->set_input_poll([] {});
    api->set_input_state(input);
    api->init();
}

Timing Core::load(std::span<const char> rom) {
    retro_game_info game{nullptr, rom.data(), rom.size(), nullptr};
    loaded = api->load_game(&game);
    if (!loaded) throw std::runtime_error("mGBA could not load this ROM");
    if (!rgb565) throw std::runtime_error("Expected mGBA RGB565 video");
    retro_system_av_info info{};
    api->get_system_av_info(&info);
    return {info.timing.fps, info.timing.sample_rate};
}

void Core::run() { api->run(); }

void Core::setCheats(const std::vector<std::string>& lines) {
    if (!api->clearCheats || !api->addCheat) throw std::runtime_error("Cheats unavailable for this core.");
    api->clearCheats();
    for (unsigned i=0; i<lines.size(); ++i) api->addCheat(i,true,lines[i].c_str());
}

std::string Core::version() const {
    retro_system_info info{};
    api->get_system_info(&info);
    return std::string(info.library_name) + " " + info.library_version;
}

std::vector<char> Core::snapshot() {
    auto size = api->serialize_size();
    if (!size || size > 16 * 1024 * 1024) throw std::runtime_error("Unsupported state size");
    std::vector<char> bytes(size);
    if (!api->serialize(bytes.data(), size)) throw std::runtime_error("Could not capture state");
    return bytes;
}

bool Core::loadState(std::span<const char> bytes) {
    return api->unserialize(bytes.data(), bytes.size());
}

std::span<char> Core::saveRam() {
    auto data = static_cast<char*>(api->get_memory_data(RETRO_MEMORY_SAVE_RAM));
    return {data, data ? api->get_memory_size(RETRO_MEMORY_SAVE_RAM) : 0};
}

Core::~Core() {
    if (loaded) api->unload_game();
    api->deinit();
    FreeLibrary(api->module);
    delete api;
    output = nullptr;
}
