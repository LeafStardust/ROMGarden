#include "core.hpp"
#define NOMINMAX
#include <windows.h>
#include <libretro.h>
#include <stdexcept>
#include <cstring>
#include <map>

namespace {
// Libretro callbacks have no context parameter. Each Player owns exactly one core.
Host* output;
bool melon;
std::string systemDir;
std::map<std::string,std::string,std::less<>> options;

void configureMelon(const retro_core_options_v2* definitions) {
    options.clear();
    for (auto option = definitions->definitions; option->key; ++option)
        if (option->default_value) options.emplace(option->key, option->default_value);
    options["melonds_network_mode"] = "disabled";
    options["melonds_mic_input"] = "silence";
    options["melonds_homebrew_sdcard"] = "disabled";
    options["melonds_dsi_sdcard"] = "disabled";
    options["melonds_console_mode"] = "ds";
    options["melonds_touch_mode"] = "touch";
    options["melonds_show_cursor"] = "disabled";
    options["melonds_number_of_screen_layouts"] = "1";
    options["melonds_screen_layout1"] = "top-bottom";
    options["melonds_render_mode"] = "software";
    options["melonds_jit_enable"] = "enabled";
}
retro_pixel_format format = RETRO_PIXEL_FORMAT_UNKNOWN;
void RETRO_CALLCONV quietLog(retro_log_level, const char*, ...) {}

bool environment(unsigned cmd, void* data) {
    if (melon) switch (cmd) {
    case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
    case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
        *static_cast<const char**>(data) = systemDir.c_str();
        return true;
    case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION:
        *static_cast<unsigned*>(data) = 2;
        return true;
    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2_INTL:
        configureMelon(static_cast<const retro_core_options_v2_intl*>(data)->us);
        return true;
    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2:
        configureMelon(static_cast<const retro_core_options_v2*>(data));
        return true;
    case RETRO_ENVIRONMENT_GET_VARIABLE: {
        auto var = static_cast<retro_variable*>(data);
        auto it = options.find(var->key);
        var->value = it == options.end() ? nullptr : it->second.c_str();
        return var->value != nullptr;
    }
    case RETRO_ENVIRONMENT_SET_GEOMETRY: {
        auto geometry = static_cast<retro_game_geometry*>(data);
        return geometry->base_width == 256 && geometry->base_height == 384;
    }
    }
    if (output->ds) switch (cmd) {
    case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
        static_cast<retro_log_callback*>(data)->log = quietLog;
        return true;
    case RETRO_ENVIRONMENT_GET_LANGUAGE:
        *static_cast<unsigned*>(data) = RETRO_LANGUAGE_ENGLISH;
        return true;
    case RETRO_ENVIRONMENT_GET_AUDIO_VIDEO_ENABLE:
        *static_cast<int*>(data) = 3;
        return true;
    case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
        *static_cast<const char**>(data) = nullptr;
        return false;
    case RETRO_ENVIRONMENT_GET_VARIABLE: {
        auto var = static_cast<retro_variable*>(data);
        var->value = std::strcmp(var->key,"system_core_override") == 0 ? "Nintendo DS" : "OFF";
        return true;
    }
    }
    switch (cmd) {
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
        format = *static_cast<retro_pixel_format*>(data);
        return format == (output->ds ? RETRO_PIXEL_FORMAT_XRGB8888 : RETRO_PIXEL_FORMAT_RGB565);
    case RETRO_ENVIRONMENT_GET_CAN_DUPE:
        *static_cast<bool*>(data) = true;
        return true;
    default:
        return false;
    }
}

int16_t input(unsigned port, unsigned device, unsigned index, unsigned id) {
    if (port || index) return 0;
    if (device == RETRO_DEVICE_POINTER && output->ds) {
        if (id == RETRO_DEVICE_ID_POINTER_X) return output->penX;
        if (id == RETRO_DEVICE_ID_POINTER_Y) return output->penY;
        return id == RETRO_DEVICE_ID_POINTER_PRESSED && output->penDown;
    }
    if (device != RETRO_DEVICE_JOYPAD) return 0;
    switch (id) {
    case RETRO_DEVICE_ID_JOYPAD_A: return output->pressed[A];
    case RETRO_DEVICE_ID_JOYPAD_B: return output->pressed[B];
    case RETRO_DEVICE_ID_JOYPAD_X: return output->pressed[DsX];
    case RETRO_DEVICE_ID_JOYPAD_Y: return output->pressed[DsY];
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
    melon = dll.filename() == L"melondsds_libretro.dll";
    if (melon) {
        const auto dir = dll.parent_path().parent_path() / "Data" / "melon-system";
        std::filesystem::create_directories(dir);
        auto utf8 = dir.u8string();
        systemDir.assign(utf8.begin(),utf8.end());
    }
    auto module = LoadLibraryExW(dll.c_str(), nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!module) throw std::runtime_error("Cannot load Cores/" + dll.filename().string() + " (Windows error "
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
    host.ds = melon || dll.filename() == L"skyemu_libretro.dll";
    format = RETRO_PIXEL_FORMAT_UNKNOWN;
    api->set_environment(environment);
    api->set_video_refresh([](const void* data, unsigned w, unsigned h, size_t pitch) {
        if (!data) return;
        if (!output->ds) return output->video(data,w,h,pitch);
        if (w != 256 || h != 384 || pitch < w*4) return;
        static uint16_t frame[256*384];
        for (unsigned y=0; y<h; ++y) {
            auto row = static_cast<const unsigned char*>(data) + y*pitch;
            for (unsigned x=0; x<w; ++x, row+=4)
                frame[y*w+x] = uint16_t((row[2]>>3)<<11 | (row[1]>>2)<<5 | row[0]>>3);
        }
        output->video(frame,w,h,w*2);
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
    retro_game_info game{output->ds ? "game.nds" : nullptr, rom.data(), rom.size(), ""};
    loaded = api->load_game(&game);
    if (!loaded) throw std::runtime_error(version() + " could not load this ROM");
    if (format != (output->ds ? RETRO_PIXEL_FORMAT_XRGB8888 : RETRO_PIXEL_FORMAT_RGB565))
        throw std::runtime_error("Unexpected core video format");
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
    if (!size || size > 32 * 1024 * 1024) throw std::runtime_error("Unsupported state size");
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
