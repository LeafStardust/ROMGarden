#define NOMINMAX
#include "shortcut.hpp"
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <wrl/client.h>
#include <gdiplus.h>
#include <nlohmann/json.hpp>
#include "../shared/game_lock.hpp"
#include <algorithm>
#include <array>
#include <fstream>
#include <memory>
#include <stdexcept>

namespace shortcuts {
namespace fs = std::filesystem;

void openFolder(const Path& directory) {
    fs::create_directories(directory);
    if (reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", fs::absolute(directory).c_str(),
                                               nullptr, nullptr, SW_SHOWNORMAL)) <= 32)
        throw std::runtime_error("Could not open the screenshots folder.");
}
using Microsoft::WRL::ComPtr;

namespace {
struct Apartment {
    HRESULT status = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    ~Apartment() { if (SUCCEEDED(status)) CoUninitialize(); }
};

void require(HRESULT result) {
    if (FAILED(result)) throw std::runtime_error("Windows could not create this shortcut.");
}

// A small sprout and stars. The game hash selects the gradient and constellation.
using Pixels = std::array<DWORD, 32 * 32>;
Pixels sprout(const Path& game) {
    auto id = game.filename().string();
    unsigned seed = std::stoul(id.substr(0,8), nullptr, 16);
    Pixels data{};
    for (int y=0; y<32; ++y) for (int x=0; x<32; ++x) {
        int dx = std::max(0, std::abs(2*x-31)-19);
        int dy = std::max(0, std::abs(2*y-31)-19);
        if (dx*dx + dy*dy > 144) continue;
        int tint = 32-y;
        auto channel = [&](int shift) { return ((seed >> shift) & 0x7f) * tint / 32; };
        data[y*32+x] = 0xff10151f + (channel(16)<<16) + (channel(8)<<8) + channel(0);
    }
    auto dot = [&](int x, int y, DWORD color) { data[y*32+x] = color; };
    for (int i=0;i<5;++i) {
        seed = seed * 1664525u + 1013904223u;
        dot(4 + seed%24, 3 + (seed>>12)%7, 0xfff1f5f9);
    }
    constexpr const char* sprout[]{
        "        ####","       #####","      ##### ","####  ####  ",
        " ##### #    ","  #####     ","    ##      ","     #      ",
        "     #      ","   #####    "};
    for (int y=0; y<10; ++y) for (int x=0;x<12;++x)
        if (sprout[y][x]=='#') for (int a=0;a<2;++a) for (int b=0;b<2;++b)
            dot(4+2*x+a,8+2*y+b, y<4 ? 0xffa6ffce : 0xff85e0b2);
    return data;
}

struct ImageRuntime {
    ULONG_PTR token{};
    ImageRuntime() {
        Gdiplus::GdiplusStartupInput input;
        Gdiplus::GdiplusStartup(&token,&input,nullptr);
    }
    ~ImageRuntime() { if (token) Gdiplus::GdiplusShutdown(token); }
};

bool thumbnail(const Path& path, Pixels& pixels) {
    const auto file = storagePath(path);
    const auto flags = GetFileAttributesW(file.c_str());
    if (flags == INVALID_FILE_ATTRIBUTES || flags & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY))
        return false;
    if (fs::file_size(file) > 16*1024*1024) return false;
    static ImageRuntime runtime;
    if (!runtime.token) return false;
    Gdiplus::Bitmap source(file.c_str());
    if (source.GetLastStatus() != Gdiplus::Ok) return false;
    const auto w = source.GetWidth(), h = source.GetHeight();
    if (!w || !h || uint64_t(w)*h > 32000000) return false;
    const double scale = 32.0 / std::max(w,h);
    const int width = std::max(1,int(w*scale+.5)), height = std::max(1,int(h*scale+.5));
    pixels.fill(0);
    Gdiplus::Bitmap target(32,32,128,PixelFormat32bppARGB,reinterpret_cast<BYTE*>(pixels.data()));
    Gdiplus::Graphics graphics(&target);
    graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    if (graphics.DrawImage(&source,(32-width)/2,(32-height)/2,width,height) != Gdiplus::Ok) return false;
    graphics.Flush(Gdiplus::FlushIntentionSync);
    return std::any_of(pixels.begin(),pixels.end(),[](DWORD p){ return p >> 24; });
}

// Resolve locally even when the Player was opened by a desktop shortcut.
bool artwork(const Path& game, const Path& rom, Pixels& pixels) {
    try {
        const auto version = rom.parent_path();
        if (game.parent_path().parent_path().filename() == version.filename() &&
            version.parent_path().filename() == L"Game") {
            const auto entry = version.parent_path().parent_path();
            std::ifstream manifest(storagePath(entry/L"game.json"));
            const auto meta = nlohmann::json::parse(manifest);
            for (auto key : {"icon","cover"}) {
                if (!meta.contains(key) || !meta[key].is_string()) continue;
                auto name = fs::u8path(meta[key].get<std::string>());
                if (name != name.filename() || name.native().find(L':') != std::wstring::npos) continue;
                const auto ext = name.extension();
                if ((ext == L".png" || ext == L".jpg" || ext == L".jpeg") &&
                    thumbnail(entry/name,pixels)) return true;
            }
        } else {
            for (auto suffix : {L".icon.png",L".png",L".jpg",L".jpeg"}) {
                auto candidate = rom;
                if (thumbnail(candidate.replace_extension(suffix),pixels)) return true;
            }
        }
    } catch (const std::exception&) {
        // Optional artwork must never prevent boot or shortcut creation.
    }
    pixels = sprout(game);
    return false;
}

void writeIcon(const Path& file, const Pixels& pixels) {
    if (fs::exists(file)) return;
    fs::create_directories(file.parent_path());
    auto temp = file;
    temp += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    std::ofstream out(temp,std::ios::binary);
    // A single 32-bit Windows icon with a bottom-up bitmap and 1-bit mask.
    const WORD header[]{0,1,1,0x2020,0,1,32};
    const DWORD entry[]{40+4096+128,22};
    BITMAPINFOHEADER info{sizeof(BITMAPINFOHEADER),32,64,1,32,BI_RGB};
    out.write(reinterpret_cast<const char*>(header), sizeof header);
    out.write(reinterpret_cast<const char*>(entry), sizeof entry);
    out.write(reinterpret_cast<const char*>(&info), sizeof info);
    for (int y=31;y>=0;--y)
        out.write(reinterpret_cast<const char*>(pixels.data()+32*y),128);
    const char mask[128]{};
    out.write(mask,sizeof mask);
    out.close();
    if (!out || (!MoveFileW(temp.c_str(),file.c_str()) && !fs::exists(file)))
        throw std::runtime_error("Cannot save the game icon.");
}
}

void setIcon(SDL_Window* window, const Path& game, const Path& rom) {
    Pixels pixels;
    artwork(game,rom,pixels);
    auto surface = SDL_CreateSurfaceFrom(32,32,SDL_PIXELFORMAT_ARGB8888,pixels.data(),128);
    if (surface) {
        SDL_SetWindowIcon(window, surface);
        SDL_DestroySurface(surface);
    }
}

Path desktop() {
    PWSTR raw = nullptr;
    require(SHGetKnownFolderPath(FOLDERID_Desktop, 0, nullptr, &raw));
    std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> path(raw, CoTaskMemFree);
    return Path(path.get());
}

Path create(const Path& destination, const Path& rom, const Path& game, int profile) {
    if (!fs::is_regular_file(rom)) throw std::runtime_error("ROM moved or unavailable.");
    auto root = fs::u8path(SDL_GetBasePath());
    auto player = root / "ROMGarden.Player.exe";
    Pixels pixels;
    auto icon = game / "game.ico";
    if (artwork(game,rom,pixels))
        icon = game / ("art-" + std::to_string(SDL_crc32(0,pixels.data(),sizeof pixels)) + ".ico");
    auto name = rom.stem().wstring() + L" (Profile " + std::to_wstring(profile) + L").lnk";
    auto path = destination / name;
    if (fs::exists(path)) throw std::runtime_error("Shortcut already exists. No changes made.");
    auto args = L"\"" + fs::absolute(rom).wstring() + L"\" --profile " + std::to_wstring(profile);
    if (args.size() >= 1024 || path.wstring().size() >= MAX_PATH)
        throw std::runtime_error("Path too long for a desktop shortcut.");
    Apartment com;
    if (com.status != RPC_E_CHANGED_MODE) require(com.status);
    writeIcon(icon, pixels);
    ComPtr<IShellLinkW> link;
    require(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link)));
    require(link->SetPath(player.c_str()));
    require(link->SetWorkingDirectory(root.c_str()));
    require(link->SetArguments(args.c_str()));
    require(link->SetIconLocation(icon.c_str(),0));
    ComPtr<IPersistFile> writer;
    require(link.As(&writer));
    GUID id{};
    require(CoCreateGuid(&id));
    wchar_t token[40]{};
    StringFromGUID2(id,token,40);
    auto temp = destination / (std::wstring(token) + L".lnk");
    require(writer->Save(temp.c_str(), TRUE));
    if (!MoveFileW(temp.c_str(),path.c_str())) {
        DeleteFileW(temp.c_str());
        throw std::runtime_error("Cannot create shortcut. Check desktop permissions.");
    }
    // The shell link writer only knows the temporary name. Announce the final one.
    SHChangeNotify(SHCNE_CREATE, SHCNF_PATHW | SHCNF_FLUSHNOWAIT, path.c_str(), nullptr);
    return path;
}
}
