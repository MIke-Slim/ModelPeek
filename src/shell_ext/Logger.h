#pragma once
#include <windows.h>
#include <string>
#include <shlobj.h>
#include <knownfolders.h>
#include <cstdio>

inline std::wstring GetLocalLowDir() {
    static const std::wstring s_dir = []() -> std::wstring {
        PWSTR path = NULL;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppDataLow, 0, NULL, &path)) && path) {
            std::wstring dir = std::wstring(path) + L"\\ModelPeek";
            CoTaskMemFree(path);
            CreateDirectoryW(dir.c_str(), NULL);
            return dir;
        }
        WCHAR userProfile[MAX_PATH] = {0};
        if (GetEnvironmentVariableW(L"USERPROFILE", userProfile, MAX_PATH)) {
            std::wstring dir = std::wstring(userProfile) + L"\\AppData\\LocalLow\\ModelPeek";
            CreateDirectoryW(dir.c_str(), NULL);
            return dir;
        }
        return L"";
    }();
    return s_dir;
}

inline bool IsDebugLoggingEnabled() {
    static const bool s_enabled = []() -> bool {
        WCHAR envBuf[16] = {0};
        DWORD n = GetEnvironmentVariableW(L"MODELPEEK_DEBUG", envBuf, 16);
        if (n > 0 && envBuf[0] == L'1') {
            return true;
        }

        std::wstring dir = GetLocalLowDir();
        if (!dir.empty()) {
            std::wstring flagFile = dir + L"\\debug.flag";
            DWORD attr = GetFileAttributesW(flagFile.c_str());
            if (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY)) {
                return true;
            }
        }
        return false;
    }();
    return s_enabled;
}

inline void LogTrace(const std::wstring& msg) {
    if (!IsDebugLoggingEnabled()) return;

    std::wstring dir = GetLocalLowDir();
    if (dir.empty()) return;

    std::wstring logFile = dir + L"\\modelpeek_shell.log";
    const wchar_t* mode = L"a+,ccs=UTF-8";
    WIN32_FILE_ATTRIBUTE_DATA fad = {0};
    if (GetFileAttributesExW(logFile.c_str(), GetFileExInfoStandard, &fad)) {
        unsigned __int64 sz = ((unsigned __int64)fad.nFileSizeHigh << 32) | fad.nFileSizeLow;
        if (sz > 2ULL * 1024ULL * 1024ULL) {
            mode = L"w,ccs=UTF-8";
        }
    }

    FILE* f = _wfopen(logFile.c_str(), mode);
    if (f) {
        SYSTEMTIME st;
        GetLocalTime(&st);
        fwprintf(f, L"[%02d:%02d:%02d.%03d] [PID %lu] %ls\n",
                 st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
                 GetCurrentProcessId(), msg.c_str());
        fclose(f);
    }
}
