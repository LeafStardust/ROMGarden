#define NOMINMAX
#include <windows.h>
#include <shlobj.h>
#include <wrl/client.h>
#include <filesystem>
#include <stdexcept>

namespace fs = std::filesystem;

void verifyLink(const fs::path& link, const fs::path& rom, const fs::path& icon, const fs::path& player, int profile) {
    struct Com {
        HRESULT hr = CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
        ~Com() { if (SUCCEEDED(hr)) CoUninitialize(); }
    } com;
    Microsoft::WRL::ComPtr<IShellLinkW> shell;
    Microsoft::WRL::ComPtr<IPersistFile> file;
    wchar_t target[1024]{}, args[1024]{}, iconPath[1024]{};
    int index = -1;
    if (FAILED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&shell))) ||
        FAILED(shell.As(&file)) || FAILED(file->Load(link.c_str(), STGM_READ)) ||
        FAILED(shell->GetPath(target,1024,nullptr,SLGP_RAWPATH)) ||
        FAILED(shell->GetArguments(args,1024)) || FAILED(shell->GetIconLocation(iconPath,1024,&index)) ||
        !fs::equivalent(target,player) || !fs::equivalent(iconPath,icon) || index != 0 ||
        std::wstring(args) != L"\"" + rom.wstring() + L"\" --profile " + std::to_wstring(profile))
        throw std::runtime_error("Unexpected shortcut target, icon or launch arguments");
    auto handle = LoadImageW(nullptr,icon.c_str(),IMAGE_ICON,32,32,LR_LOADFROMFILE);
    if (!handle) throw std::runtime_error("Windows could not read generated icon");
    DestroyIcon(static_cast<HICON>(handle));
}
