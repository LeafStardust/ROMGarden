#pragma once
#include <QCryptographicHash>
#include <QFileInfo>
#include <qt_windows.h>

// Each portable installation owns a separate library within the Windows session.
class LibraryInstance {
    std::wstring marker;
    HANDLE mutex = nullptr;
    bool owned = false;
    HWND window = nullptr;

    static BOOL CALLBACK locate(HWND candidate, LPARAM data) {
        auto& instance = *reinterpret_cast<LibraryInstance*>(data);
        if (!GetPropW(candidate, instance.marker.c_str())) return TRUE;
        instance.window = candidate;
        return FALSE;
    }
public:
    enum Result { Primary, Activated, Failed };

    Result acquire(const QString& directory) {
        auto path = QFileInfo(directory).canonicalFilePath().toCaseFolded().toUtf8();
        auto hash = QCryptographicHash::hash(path, QCryptographicHash::Sha256).toHex();
        marker = L"ROMGarden.Library." + QString::fromLatin1(hash).toStdWString();
        mutex = CreateMutexW(nullptr, FALSE, (L"Local\\" + marker).c_str());
        if (!mutex) return Failed;
        // A second double-click can arrive before the first window is shown.
        for (int i = 0; i < 200; ++i) {
            auto result = WaitForSingleObject(mutex, 50);
            if (result == WAIT_OBJECT_0 || result == WAIT_ABANDONED) {
                owned = true;
                return Primary;
            }
            if (result != WAIT_TIMEOUT) return Failed;
            EnumWindows(locate, reinterpret_cast<LPARAM>(this));
            if (window && IsWindow(window)) {
                if (!IsWindowVisible(window)) {
                    DWORD pid = 0;
                    GetWindowThreadProcessId(window, &pid);
                    AllowSetForegroundWindow(pid);
                    PostMessageW(window, WM_APP + 71, 0, 0);
                    return Activated;
                }
                if (IsIconic(window)) ShowWindow(window, SW_RESTORE);
                SetForegroundWindow(window);
                return Activated;
            }
        }
        return Failed;
    }

    bool publish(HWND handle) {
        return SetPropW(handle, marker.c_str(), reinterpret_cast<HANDLE>(1)) != FALSE;
    }

    ~LibraryInstance() {
        if (mutex) {
            if (owned) ReleaseMutex(mutex);
            CloseHandle(mutex);
        }
    }
};
