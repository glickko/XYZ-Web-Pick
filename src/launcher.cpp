#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <string>

#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "shell32.lib")

static constexpr const wchar_t* kPipeName = L"\\\\.\\pipe\\XYZ_WebPick_IPC_v1";

static std::string wideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int needed = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string out(needed, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), needed, nullptr, nullptr);
    return out;
}

static bool sendToWarmDaemon(const std::string& payload) {
    for (int attempt = 0; attempt < 3; ++attempt) {
        HANDLE hPipe = CreateFileW(
            kPipeName,
            GENERIC_WRITE,
            0,
            nullptr,
            OPEN_EXISTING,
            0,
            nullptr
        );
        if (hPipe != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            BOOL ok = WriteFile(hPipe, payload.data(), static_cast<DWORD>(payload.size()), &written, nullptr);
            CloseHandle(hPipe);
            return ok != FALSE;
        }
        DWORD err = GetLastError();
        if (err == ERROR_PIPE_BUSY) {
            WaitNamedPipeW(kPipeName, 180);
            continue;
        }
        return false; // No warm daemon running yet
    }
    return false;
}

static bool equalsIgnoreCase(const wchar_t* a, const wchar_t* b) {
    return lstrcmpiW(a, b) == 0;
}

int APIENTRY WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);

    bool isTrayOnly = false;
    bool isClip = false;
    bool isManage = false;
    bool isExit = false;
    std::wstring targetUrl;

    if (argv && argc > 1) {
        for (int i = 1; i < argc; ++i) {
            const wchar_t* arg = argv[i];
            if (equalsIgnoreCase(arg, L"--tray") || equalsIgnoreCase(arg, L"-tray")) {
                isTrayOnly = true;
            } else if (equalsIgnoreCase(arg, L"--clip") || equalsIgnoreCase(arg, L"-c") || equalsIgnoreCase(arg, L"--clipboard")) {
                isClip = true;
            } else if (equalsIgnoreCase(arg, L"--manage") || equalsIgnoreCase(arg, L"-m") || equalsIgnoreCase(arg, L"--settings")) {
                isManage = true;
            } else if (equalsIgnoreCase(arg, L"--exit") || equalsIgnoreCase(arg, L"--quit")) {
                isExit = true;
            } else if (targetUrl.empty() && arg[0] != L'-') {
                targetUrl = arg;
            } else if (targetUrl.empty()) {
                targetUrl = arg;
            }
        }
    }
    if (argv) LocalFree(argv);

    // Fast path (<1ms): push directly to already-warm Qt6 daemon via Named Pipe
    std::string ipcMsg;
    if (isExit) {
        ipcMsg = "EXIT:";
    } else if (!targetUrl.empty()) {
        ipcMsg = "URL:" + wideToUtf8(targetUrl);
    } else if (isClip) {
        ipcMsg = "CLIP:";
    } else if (isManage) {
        ipcMsg = "MANAGE:";
    } else if (isTrayOnly) {
        ipcMsg = "PING:";
    } else {
        ipcMsg = "OPEN:";
    }

    if (sendToWarmDaemon(ipcMsg)) {
        return 0;
    }

    if (isExit) {
        return 0; // Nothing running to exit
    }

    // Cold path: launch _internal\XYZ-Web-Pick-Core.exe with _internal prepended to PATH
    WCHAR exePath[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    PathRemoveFileSpecW(exePath);

    WCHAR internalDir[MAX_PATH] = {};
    lstrcpyW(internalDir, exePath);
    lstrcatW(internalDir, L"\\_internal");

    WCHAR corePath[MAX_PATH] = {};
    lstrcpyW(corePath, internalDir);
    lstrcatW(corePath, L"\\XYZ-Web-Pick-Core.exe");

    DWORD pathLen = GetEnvironmentVariableW(L"PATH", nullptr, 0);
    std::wstring currentPath(pathLen > 0 ? pathLen : 1, L'\0');
    if (pathLen > 0) {
        GetEnvironmentVariableW(L"PATH", currentPath.data(), pathLen);
        while (!currentPath.empty() && currentPath.back() == L'\0') currentPath.pop_back();
    }
    std::wstring newPath = std::wstring(internalDir) + L";" + currentPath;
    SetEnvironmentVariableW(L"PATH", newPath.c_str());

    // Build forwarded command line cleanly
    std::wstring forwardCmd = L"\"" + std::wstring(corePath) + L"\"";
    if (isTrayOnly) {
        forwardCmd += L" --tray";
    } else if (isClip) {
        forwardCmd += L" --clip";
    } else if (isManage) {
        forwardCmd += L" --manage";
    } else if (!targetUrl.empty()) {
        forwardCmd += L" \"" + targetUrl + L"\"";
    }

    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};

    std::wstring mutableCmd = forwardCmd;
    if (CreateProcessW(
            corePath,
            mutableCmd.data(),
            nullptr,
            nullptr,
            FALSE,
            CREATE_NO_WINDOW,
            nullptr,
            internalDir,
            &si,
            &pi)) {
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    }

    return 0;
}
