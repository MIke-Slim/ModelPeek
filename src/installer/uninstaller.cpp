#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <shlwapi.h>
#include <shlobj.h>
#include <knownfolders.h>
#include <shellapi.h>
#include <string>
#include <vector>
#include <set>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "uuid.lib")
#pragma comment(lib, "advapi32.lib")

// UI Theme Colors
static const COLORREF CLR_BG         = RGB(248, 250, 252); // #F8FAFC
static const COLORREF CLR_CARD_BG    = RGB(255, 255, 255); // #FFFFFF
static const COLORREF CLR_BORDER     = RGB(226, 232, 240); // #E2E8F0
static const COLORREF CLR_TEXT_DARK  = RGB(15, 23, 42);    // #0F172A
static const COLORREF CLR_TEXT_MUTED = RGB(100, 116, 139); // #64748B
static const COLORREF CLR_DANGER     = RGB(220, 38, 38);   // #DC2626
static const COLORREF CLR_DANGER_PRS = RGB(153, 27, 27);   // #991B1B

static HBRUSH g_hBrushBg = NULL;
static HBRUSH g_hBrushCard = NULL;
static HPEN g_hPenBorder = NULL;

static HFONT g_hFontTitle = NULL;
static HFONT g_hFontBold = NULL;
static HFONT g_hFontNormal = NULL;
static HFONT g_hFontSmall = NULL;

static HWND g_hBtnUninstall = NULL;
static HWND g_hBtnCancel = NULL;
static HWND g_hProgress = NULL;
static HWND g_hStatusLabel = NULL;

static bool g_bSilent = false;

static const wchar_t* G_EXTENSIONS[] = {
    L".step", L".stp", L".iges", L".igs", L".brep", L".brp", L".dxf",
    L".stl", L".obj", L".3mf", L".glb", L".gltf", L".fbx",
    L".ply", L".pcd", L".gcode", L".dae", L".3ds"
};

static const wchar_t* CLSID_THUMB     = L"{B5A5C70A-7023-41E9-8CE9-B943B7B3E31A}";
static const wchar_t* CLSID_PREV      = L"{8888E441-A88B-4B9F-8408-A4BD114B3E01}";
static const wchar_t* SHELLEX_THUMB   = L"\\ShellEx\\{e357fccd-a995-4576-b01f-234630154e96}";
static const wchar_t* SHELLEX_PREV    = L"\\ShellEx\\{8895b1c6-b41f-4c1c-a562-0d564250836f}";

BOOL IsRunAsAdmin() {
    BOOL isAdmin = FALSE;
    PSID adminGroup = NULL;
    SID_IDENTIFIER_AUTHORITY ntAuthority = SECURITY_NT_AUTHORITY;
    if (AllocateAndInitializeSid(&ntAuthority, 2, SECURITY_BUILTIN_DOMAIN_RID, DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0, &adminGroup)) {
        CheckTokenMembership(NULL, adminGroup, &isAdmin);
        FreeSid(adminGroup);
    }
    return isAdmin;
}

static DWORD RunSystemTool(LPCWSTR toolName, const std::wstring& args, DWORD timeoutMs = 15000) {
    WCHAR sysDir[MAX_PATH] = {0};
    UINT n = GetSystemDirectoryW(sysDir, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return 1;

    std::wstring exePath = std::wstring(sysDir) + L"\\" + toolName;
    std::wstring cmdStr = L"\"" + exePath + L"\"";
    if (!args.empty()) {
        cmdStr += L" " + args;
    }
    std::vector<WCHAR> cmdLine(cmdStr.begin(), cmdStr.end());
    cmdLine.push_back(L'\0');

    STARTUPINFOW si = { sizeof(si) };
    PROCESS_INFORMATION pi = { 0 };
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;

    if (!CreateProcessW(exePath.c_str(), cmdLine.data(), NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        return GetLastError();
    }

    DWORD waitRes = WaitForSingleObject(pi.hProcess, timeoutMs);
    DWORD exitCode = 1;
    if (waitRes == WAIT_TIMEOUT) {
        TerminateProcess(pi.hProcess, 1);
    } else {
        GetExitCodeProcess(pi.hProcess, &exitCode);
    }
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return exitCode;
}

static void StopHostProcesses() {
    RunSystemTool(L"taskkill.exe", L"/f /im prevhost.exe", 5000);
    RunSystemTool(L"taskkill.exe", L"/f /im ModelPeekWorker.exe", 5000);
    RunSystemTool(L"taskkill.exe", L"/f /im ModelPeekSettings.exe", 5000);
}

void ElevateNow(LPCWSTR lpParams) {
    WCHAR szPath[MAX_PATH];
    if (GetModuleFileNameW(NULL, szPath, MAX_PATH)) {
        SHELLEXECUTEINFOW sei = { sizeof(sei) };
        sei.lpVerb = L"runas";
        sei.lpFile = szPath;
        sei.lpParameters = (lpParams && lpParams[0] != L'\0') ? lpParams : NULL;
        sei.nShow = g_bSilent ? SW_HIDE : SW_NORMAL;
        if (ShellExecuteExW(&sei)) {
            ExitProcess(0);
        }
    }
}

static std::wstring NormalizeDirPath(const std::wstring& path) {
    WCHAR full[MAX_PATH] = {0};
    DWORD len = GetFullPathNameW(path.c_str(), MAX_PATH, full, NULL);
    std::wstring res = (len > 0 && len < MAX_PATH) ? std::wstring(full) : path;
    while (res.size() > 3 && (res.back() == L'\\' || res.back() == L'/')) {
        res.pop_back();
    }
    return res;
}

static bool IsDriveRootPath(const std::wstring& path) {
    if (path.size() <= 3 && path.size() >= 2 && path[1] == L':') {
        if (path.size() == 2) return true;
        if (path[2] == L'\\' || path[2] == L'/') return true;
    }
    return false;
}

static std::wstring ReadUninstallInstallLocation() {
    HKEY hKey = NULL;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\ModelPeek", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        WCHAR val[MAX_PATH] = {0};
        DWORD sz = sizeof(val);
        LONG res = RegQueryValueExW(hKey, L"InstallLocation", NULL, NULL, (LPBYTE)val, &sz);
        RegCloseKey(hKey);
        if (res == ERROR_SUCCESS && val[0] != L'\0') {
            return NormalizeDirPath(val);
        }
    }
    return L"";
}

static bool IsValidUninstallTargetDir(const std::wstring& rawDir) {
    if (rawDir.empty()) return false;
    std::wstring dir = NormalizeDirPath(rawDir);
    if (dir.empty() || IsDriveRootPath(dir)) return false;

    if (PathFileExistsW((dir + L"\\ModelPeekExtension.dll").c_str()) ||
        PathFileExistsW((dir + L"\\ModelPeekUninstall.exe").c_str())) {
        return true;
    }

    std::wstring regDir = ReadUninstallInstallLocation();
    if (!regDir.empty() && _wcsicmp(dir.c_str(), regDir.c_str()) == 0) {
        return true;
    }
    return false;
}

static bool DeleteDirectoryRecursive(const std::wstring& path) {
    if (path.empty() || !PathFileExistsW(path.c_str())) return true;
    std::wstring search = path + L"\\*.*";
    WIN32_FIND_DATAW fd;
    HANDLE hFind = FindFirstFileW(search.c_str(), &fd);
    if (hFind != INVALID_HANDLE_VALUE) {
        do {
            if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
            std::wstring sub = path + L"\\" + fd.cFileName;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                DeleteDirectoryRecursive(sub);
            } else {
                SetFileAttributesW(sub.c_str(), FILE_ATTRIBUTE_NORMAL);
                DeleteFileW(sub.c_str());
            }
        } while (FindNextFileW(hFind, &fd));
        FindClose(hFind);
    }
    SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL);
    return RemoveDirectoryW(path.c_str()) != 0;
}

static void RemoveShellExIfOurs(HKEY root, const std::wstring& keyPath, LPCWSTR expectedClsid) {
    HKEY hKey = NULL;
    if (RegOpenKeyExW(root, keyPath.c_str(), 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        WCHAR val[128] = {0};
        DWORD sz = sizeof(val);
        LONG res = RegQueryValueExW(hKey, NULL, NULL, NULL, (LPBYTE)val, &sz);
        RegCloseKey(hKey);
        if (res == ERROR_SUCCESS && _wcsicmp(val, expectedClsid) == 0) {
            RegDeleteTreeW(root, keyPath.c_str());
        }
    }
}

static std::vector<std::wstring> CollectProgIdsForExt(LPCWSTR ext) {
    std::set<std::wstring> uniquePids;
    auto queryVal = [&](HKEY hR, const std::wstring& kPath, LPCWSTR vName) {
        HKEY hK = NULL;
        if (RegOpenKeyExW(hR, kPath.c_str(), 0, KEY_READ, &hK) == ERROR_SUCCESS) {
            WCHAR val[256] = {0};
            DWORD sz = sizeof(val);
            if (RegQueryValueExW(hK, vName, NULL, NULL, (LPBYTE)val, &sz) == ERROR_SUCCESS && val[0] != L'\0') {
                uniquePids.insert(val);
            }
            RegCloseKey(hK);
        }
    };

    std::wstring classesExt = std::wstring(L"Software\\Classes\\") + ext;
    queryVal(HKEY_CURRENT_USER, classesExt, NULL);
    queryVal(HKEY_LOCAL_MACHINE, classesExt, NULL);
    queryVal(HKEY_CURRENT_USER, std::wstring(L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\FileExts\\") + ext + L"\\UserChoice", L"ProgId");

    HKEY hOpenWith = NULL;
    std::wstring owPath = std::wstring(L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\FileExts\\") + ext + L"\\OpenWithProgids";
    if (RegOpenKeyExW(HKEY_CURRENT_USER, owPath.c_str(), 0, KEY_READ, &hOpenWith) == ERROR_SUCCESS) {
        DWORD idx = 0;
        WCHAR vName[256] = {0};
        DWORD vLen = 256;
        while (RegEnumValueW(hOpenWith, idx++, vName, &vLen, NULL, NULL, NULL, NULL) == ERROR_SUCCESS) {
            if (vLen > 0) uniquePids.insert(vName);
            vLen = 256;
        }
        RegCloseKey(hOpenWith);
    }

    return std::vector<std::wstring>(uniquePids.begin(), uniquePids.end());
}

static void CleanRegistry() {
    // 1. Delete Uninstall entry
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\ModelPeek");

    // 2. Delete CLSIDs
    std::wstring thumbClsidKey = std::wstring(L"Software\\Classes\\CLSID\\") + CLSID_THUMB;
    std::wstring prevClsidKey  = std::wstring(L"Software\\Classes\\CLSID\\") + CLSID_PREV;
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, thumbClsidKey.c_str());
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, prevClsidKey.c_str());
    RegDeleteTreeW(HKEY_CURRENT_USER, thumbClsidKey.c_str());
    RegDeleteTreeW(HKEY_CURRENT_USER, prevClsidKey.c_str());

    // 3. Remove from PreviewHandlers list (both HKLM and HKCU)
    HKEY hPrevList = NULL;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows\\CurrentVersion\\PreviewHandlers", 0, KEY_SET_VALUE, &hPrevList) == ERROR_SUCCESS) {
        RegDeleteValueW(hPrevList, CLSID_PREV);
        RegCloseKey(hPrevList);
    }
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\PreviewHandlers", 0, KEY_SET_VALUE, &hPrevList) == ERROR_SUCCESS) {
        RegDeleteValueW(hPrevList, CLSID_PREV);
        RegCloseKey(hPrevList);
    }

    // 4. Remove ONLY ModelPeek's own ShellEx bindings for extensions and their ProgIDs
    for (const wchar_t* ext : G_EXTENSIONS) {
        std::wstring extKey = std::wstring(L"Software\\Classes\\") + ext;
        RemoveShellExIfOurs(HKEY_LOCAL_MACHINE, extKey + SHELLEX_THUMB, CLSID_THUMB);
        RemoveShellExIfOurs(HKEY_CURRENT_USER,  extKey + SHELLEX_THUMB, CLSID_THUMB);
        RemoveShellExIfOurs(HKEY_LOCAL_MACHINE, extKey + SHELLEX_PREV,  CLSID_PREV);
        RemoveShellExIfOurs(HKEY_CURRENT_USER,  extKey + SHELLEX_PREV,  CLSID_PREV);

        std::vector<std::wstring> progIds = CollectProgIdsForExt(ext);
        for (const auto& pid : progIds) {
            if (pid.empty()) continue;
            std::wstring pBase = L"Software\\Classes\\" + pid;
            RemoveShellExIfOurs(HKEY_LOCAL_MACHINE, pBase + SHELLEX_THUMB, CLSID_THUMB);
            RemoveShellExIfOurs(HKEY_CURRENT_USER,  pBase + SHELLEX_THUMB, CLSID_THUMB);
            RemoveShellExIfOurs(HKEY_LOCAL_MACHINE, pBase + SHELLEX_PREV,  CLSID_PREV);
            RemoveShellExIfOurs(HKEY_CURRENT_USER,  pBase + SHELLEX_PREV,  CLSID_PREV);
        }
    }
}

static void CleanShortcuts() {
    WCHAR commonPrograms[MAX_PATH] = {0};
    if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_COMMON_PROGRAMS, NULL, 0, commonPrograms))) {
        DeleteDirectoryRecursive(std::wstring(commonPrograms) + L"\\ModelPeek");
    }

    WCHAR userPrograms[MAX_PATH] = {0};
    if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_PROGRAMS, NULL, 0, userPrograms))) {
        DeleteDirectoryRecursive(std::wstring(userPrograms) + L"\\ModelPeek");
    }

    WCHAR commonDesktop[MAX_PATH] = {0};
    if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_COMMON_DESKTOPDIRECTORY, NULL, 0, commonDesktop))) {
        DeleteFileW((std::wstring(commonDesktop) + L"\\ModelPeek 控制中心.lnk").c_str());
    }

    WCHAR userDesktop[MAX_PATH] = {0};
    if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_DESKTOPDIRECTORY, NULL, 0, userDesktop))) {
        DeleteFileW((std::wstring(userDesktop) + L"\\ModelPeek 控制中心.lnk").c_str());
    }
}

static void CleanUserData() {
    WCHAR localAppData[MAX_PATH] = {0};
    if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, localAppData))) {
        DeleteDirectoryRecursive(std::wstring(localAppData) + L"\\ModelPeek");
    }

    PWSTR localLowPath = NULL;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppDataLow, 0, NULL, &localLowPath)) && localLowPath) {
        DeleteDirectoryRecursive(std::wstring(localLowPath) + L"\\ModelPeek");
        CoTaskMemFree(localLowPath);
    } else {
        WCHAR userProfile[MAX_PATH] = {0};
        if (GetEnvironmentVariableW(L"USERPROFILE", userProfile, MAX_PATH)) {
            DeleteDirectoryRecursive(std::wstring(userProfile) + L"\\AppData\\LocalLow\\ModelPeek");
        }
    }
}

static bool LaunchSelfDeletingWorker(const std::wstring& targetDir, bool silent) {
    WCHAR selfExePath[MAX_PATH] = {0};
    if (!GetModuleFileNameW(NULL, selfExePath, MAX_PATH) || selfExePath[0] == L'\0') {
        if (!silent) MessageBoxW(NULL, L"无法获取卸载程序自身路径。", L"卸载失败", MB_OK | MB_ICONERROR);
        return false;
    }

    WCHAR tempPath[MAX_PATH] = {0};
    if (!GetTempPathW(MAX_PATH, tempPath)) {
        if (!silent) MessageBoxW(NULL, L"无法获取系统临时目录。", L"卸载失败", MB_OK | MB_ICONERROR);
        return false;
    }

    WCHAR tempBase[MAX_PATH] = {0};
    if (!GetTempFileNameW(tempPath, L"MPUn", 0, tempBase)) {
        if (!silent) MessageBoxW(NULL, L"无法创建临时卸载工作文件。", L"卸载失败", MB_OK | MB_ICONERROR);
        return false;
    }
    DeleteFileW(tempBase);

    std::wstring tempExe = std::wstring(tempBase) + L".exe";
    if (!CopyFileW(selfExePath, tempExe.c_str(), TRUE)) {
        if (!silent) {
            MessageBoxW(NULL, L"无法复制临时卸载工作进程到 %TEMP% 目录，卸载已中止。", L"卸载失败", MB_OK | MB_ICONERROR);
        }
        return false;
    }

    std::wstring workerCmd = L"\"" + tempExe + L"\" --worker \"" + targetDir + L"\"";
    if (silent) workerCmd += L" --silent";

    std::vector<WCHAR> cmdVec(workerCmd.begin(), workerCmd.end());
    cmdVec.push_back(L'\0');

    STARTUPINFOW si = { sizeof(si) };
    PROCESS_INFORMATION pi = { 0 };
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;

    if (!CreateProcessW(tempExe.c_str(), cmdVec.data(), NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, tempPath, &si, &pi)) {
        DeleteFileW(tempExe.c_str());
        if (!silent) {
            MessageBoxW(NULL, L"无法启动卸载清理进程，请尝试以管理员身份重试。", L"卸载失败", MB_OK | MB_ICONERROR);
        }
        return false;
    }

    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return true;
}

static bool DoCompleteUninstall(const std::wstring& rawTargetDir, bool silent) {
    if (!IsValidUninstallTargetDir(rawTargetDir)) {
        if (!silent) {
            MessageBoxW(NULL, L"目标安装目录校验失败，已拒绝执行递归删除。", L"卸载中止", MB_OK | MB_ICONERROR);
        }
        return false;
    }

    std::wstring targetDir = NormalizeDirPath(rawTargetDir);
    Sleep(500);

    StopHostProcesses();

    std::wstring dllPath = targetDir + L"\\ModelPeekExtension.dll";
    if (PathFileExistsW(dllPath.c_str())) {
        RunSystemTool(L"regsvr32.exe", L"/u /s \"" + dllPath + L"\"", 10000);
    }

    CleanRegistry();
    CleanShortcuts();
    CleanUserData();

    for (int retry = 0; retry < 5; ++retry) {
        if (!PathFileExistsW(targetDir.c_str())) break;
        DeleteDirectoryRecursive(targetDir);
        if (!PathFileExistsW(targetDir.c_str())) break;
        Sleep(400);
    }

    RunSystemTool(L"taskkill.exe", L"/f /im prevhost.exe", 5000);
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);

    if (!silent) {
        MessageBoxW(NULL,
            L"🎉 ModelPeek 已成功从您的计算机彻底卸载！\r\n\r\n"
            L"● 所有程序组件与安装目录已彻底删除\r\n"
            L"● 仅注销 ModelPeek 自有 COM 扩展与关联，保留第三方软件扩展\r\n"
            L"● 开始菜单及桌面快捷方式已清理干净\r\n"
            L"● LocalAppData 与 LocalAppDataLow 用户缓存已清理",
            L"ModelPeek 卸载完成", MB_OK | MB_ICONINFORMATION);
    }
    return true;
}

static void ScheduleSelfDelete() {
    WCHAR selfExe[MAX_PATH] = {0};
    if (!GetModuleFileNameW(NULL, selfExe, MAX_PATH)) return;
    std::wstring args = L"/c ping -n 2 127.0.0.1 >nul & del /f /q \"" + std::wstring(selfExe) + L"\"";
    RunSystemTool(L"cmd.exe", args, 500);
}

LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        g_hProgress = CreateWindowExW(0, PROGRESS_CLASSW, L"",
            WS_CHILD | PBS_SMOOTH, 38, 268, 480, 14, hWnd, NULL, GetModuleHandleW(NULL), NULL);

        g_hStatusLabel = CreateWindowExW(0, L"STATIC", L"准备就绪，点击下方按钮开始卸载",
            WS_CHILD | WS_VISIBLE, 38, 288, 480, 18, hWnd, NULL, GetModuleHandleW(NULL), NULL);
        SendMessageW(g_hStatusLabel, WM_SETFONT, (WPARAM)g_hFontSmall, TRUE);

        g_hBtnUninstall = CreateWindowExW(0, L"BUTTON", L"🗑️ 彻底卸载 ModelPeek",
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 110, 318, 220, 38, hWnd, (HMENU)2001, GetModuleHandleW(NULL), NULL);
        SendMessageW(g_hBtnUninstall, WM_SETFONT, (WPARAM)g_hFontBold, TRUE);

        g_hBtnCancel = CreateWindowExW(0, L"BUTTON", L"取消",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 345, 318, 100, 38, hWnd, (HMENU)2002, GetModuleHandleW(NULL), NULL);
        SendMessageW(g_hBtnCancel, WM_SETFONT, (WPARAM)g_hFontNormal, TRUE);

        return 0;
    }

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);

        RECT rcClient;
        GetClientRect(hWnd, &rcClient);

        RECT rcTop = { 0, 0, rcClient.right, 84 };
        HBRUSH hBrTop = CreateSolidBrush(CLR_CARD_BG);
        FillRect(hdc, &rcTop, hBrTop);
        DeleteObject(hBrTop);

        HPEN hPenDiv = CreatePen(PS_SOLID, 1, CLR_BORDER);
        HPEN hOldPen = (HPEN)SelectObject(hdc, hPenDiv);
        MoveToEx(hdc, 0, 84, NULL);
        LineTo(hdc, rcClient.right, 84);

        SelectObject(hdc, g_hFontTitle);
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, CLR_TEXT_DARK);
        TextOutW(hdc, 30, 16, L"ModelPeek 彻底卸载向导", 14);

        RECT rcBadge = { 310, 18, 385, 38 };
        HBRUSH hBrBadge = CreateSolidBrush(RGB(254, 242, 242));
        HPEN hPenBadge = CreatePen(PS_SOLID, 1, RGB(254, 202, 202));
        SelectObject(hdc, hBrBadge);
        SelectObject(hdc, hPenBadge);
        RoundRect(hdc, rcBadge.left, rcBadge.top, rcBadge.right, rcBadge.bottom, 8, 8);
        DeleteObject(hBrBadge);
        DeleteObject(hPenBadge);

        SelectObject(hdc, g_hFontSmall);
        SetTextColor(hdc, CLR_DANGER);
        DrawTextW(hdc, L"卸载清理", -1, &rcBadge, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        SelectObject(hdc, g_hFontNormal);
        SetTextColor(hdc, CLR_TEXT_MUTED);
        TextOutW(hdc, 30, 48, L"快速安全地移除所有三维预览扩展、系统关联并彻底清理程序文件", 31);

        RECT rcCard = { 24, 98, rcClient.right - 24, 252 };
        HBRUSH hBrCard = CreateSolidBrush(CLR_CARD_BG);
        HPEN hPenCard = CreatePen(PS_SOLID, 1, CLR_BORDER);
        SelectObject(hdc, hBrCard);
        SelectObject(hdc, hPenCard);
        RoundRect(hdc, rcCard.left, rcCard.top, rcCard.right, rcCard.bottom, 10, 10);
        DeleteObject(hBrCard);
        DeleteObject(hPenCard);

        SelectObject(hdc, g_hFontBold);
        SetTextColor(hdc, CLR_TEXT_DARK);
        TextOutW(hdc, 40, 110, L"即将执行的卸载与清理项目：", 13);

        SelectObject(hdc, g_hFontNormal);
        SetTextColor(hdc, CLR_TEXT_MUTED);
        TextOutW(hdc, 40, 136, L"● 移除 ModelPeek 全部 18 种 CAD/3D 格式的缩略图及预览扩展", 35);
        TextOutW(hdc, 40, 160, L"● 仅清理 ModelPeek 自有注册表项与 ProgID，不误伤第三方软件", 36);
        TextOutW(hdc, 40, 184, L"● 彻底清理开始菜单及桌面快捷方式", 18);
        TextOutW(hdc, 40, 208, L"● 物理删除安装目录与 LocalAppData/LocalLow 缓存数据", 33);

        SelectObject(hdc, hOldPen);
        DeleteObject(hPenDiv);
        EndPaint(hWnd, &ps);
        return 0;
    }

    case WM_ERASEBKGND: {
        HDC hdc = (HDC)wParam;
        RECT rc;
        GetClientRect(hWnd, &rc);
        FillRect(hdc, &rc, g_hBrushBg);
        return 1;
    }

    case WM_DRAWITEM: {
        LPDRAWITEMSTRUCT pdis = (LPDRAWITEMSTRUCT)lParam;
        if (pdis->CtlID == 2001) {
            HDC hdc = pdis->hDC;
            RECT rc = pdis->rcItem;

            bool isPressed = (pdis->itemState & ODS_SELECTED);
            COLORREF btnColor = isPressed ? CLR_DANGER_PRS : CLR_DANGER;

            HBRUSH hBrBtn = CreateSolidBrush(btnColor);
            HPEN hPenBtn = CreatePen(PS_SOLID, 1, btnColor);
            HBRUSH hOldBr = (HBRUSH)SelectObject(hdc, hBrBtn);
            HPEN hOldPen = (HPEN)SelectObject(hdc, hPenBtn);

            RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, 8, 8);

            SelectObject(hdc, g_hFontBold);
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, RGB(255, 255, 255));
            DrawTextW(hdc, L"🗑️ 彻底卸载 ModelPeek", -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

            SelectObject(hdc, hOldBr);
            SelectObject(hdc, hOldPen);
            DeleteObject(hBrBtn);
            DeleteObject(hPenBtn);
            return TRUE;
        }
        break;
    }

    case WM_COMMAND: {
        int id = LOWORD(wParam);
        if (id == 2001) {
            if (!IsRunAsAdmin()) {
                ElevateNow(g_bSilent ? L"/S" : L"");
                return 0;
            }

            EnableWindow(g_hBtnUninstall, FALSE);
            EnableWindow(g_hBtnCancel, FALSE);
            ShowWindow(g_hProgress, SW_SHOW);
            SendMessageW(g_hProgress, PBM_SETRANGE, 0, MAKELPARAM(0, 100));
            SendMessageW(g_hProgress, PBM_SETPOS, 20, 0);
            SetWindowTextW(g_hStatusLabel, L"正在移交清理权限并释放文件占用...");

            WCHAR installDirBuf[MAX_PATH] = {0};
            if (!GetModuleFileNameW(NULL, installDirBuf, MAX_PATH)) {
                EnableWindow(g_hBtnUninstall, TRUE);
                EnableWindow(g_hBtnCancel, TRUE);
                MessageBoxW(hWnd, L"无法获取安装目录路径。", L"卸载失败", MB_OK | MB_ICONERROR);
                return 0;
            }
            PathRemoveFileSpecW(installDirBuf);
            std::wstring installDir = installDirBuf;

            SendMessageW(g_hProgress, PBM_SETPOS, 50, 0);
            SetWindowTextW(g_hStatusLabel, L"正在注销 COM 扩展并物理删除程序文件...");

            if (!LaunchSelfDeletingWorker(installDir, false)) {
                EnableWindow(g_hBtnUninstall, TRUE);
                EnableWindow(g_hBtnCancel, TRUE);
                SendMessageW(g_hProgress, PBM_SETPOS, 0, 0);
                SetWindowTextW(g_hStatusLabel, L"卸载启动失败，请重试。");
                return 0;
            }

            PostQuitMessage(0);
            return 0;
        } else if (id == 2002) {
            PostQuitMessage(0);
            return 0;
        }
        return 0;
    }

    case WM_CTLCOLORSTATIC: {
        HDC hdc = (HDC)wParam;
        HWND hCtrl = (HWND)lParam;
        if (hCtrl == g_hStatusLabel) {
            SetTextColor(hdc, CLR_DANGER);
            SetBkColor(hdc, CLR_BG);
            return (INT_PTR)g_hBrushBg;
        }
        SetTextColor(hdc, CLR_TEXT_DARK);
        SetBkColor(hdc, CLR_CARD_BG);
        return (INT_PTR)g_hBrushCard;
    }

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow) {
    CoInitialize(NULL);

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    bool isWorker = false;
    std::wstring targetDir;

    if (argv) {
        for (int i = 1; i < argc; ++i) {
            std::wstring arg = argv[i];
            std::wstring lower = arg;
            for (auto& c : lower) c = towlower(c);
            if (lower == L"/s" || lower == L"-s" || lower == L"/silent" || lower == L"-silent" || lower == L"--silent") {
                g_bSilent = true;
            } else if (lower == L"--worker" && i + 1 < argc) {
                isWorker = true;
                targetDir = argv[++i];
            }
        }
        LocalFree(argv);
    }

    if (isWorker) {
        if (!IsRunAsAdmin()) {
            CoUninitialize();
            return 5;
        }
        bool ok = DoCompleteUninstall(targetDir, g_bSilent);
        ScheduleSelfDelete();
        CoUninitialize();
        return ok ? 0 : 1;
    }

    if (!IsRunAsAdmin()) {
        ElevateNow(g_bSilent ? L"/S" : L"");
        CoUninitialize();
        return 0;
    }

    if (g_bSilent) {
        WCHAR installDirBuf[MAX_PATH] = {0};
        if (GetModuleFileNameW(NULL, installDirBuf, MAX_PATH)) {
            PathRemoveFileSpecW(installDirBuf);
            bool ok = LaunchSelfDeletingWorker(installDirBuf, true);
            CoUninitialize();
            return ok ? 0 : 1;
        }
        CoUninitialize();
        return 1;
    }

    INITCOMMONCONTROLSEX icex = { sizeof(icex), ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icex);

    g_hBrushBg = CreateSolidBrush(CLR_BG);
    g_hBrushCard = CreateSolidBrush(CLR_CARD_BG);
    g_hPenBorder = CreatePen(PS_SOLID, 1, CLR_BORDER);

    g_hFontTitle = CreateFontW(-19, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
    g_hFontBold  = CreateFontW(-13, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
    g_hFontNormal= CreateFontW(-12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
    g_hFontSmall = CreateFontW(-11, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");

    WNDCLASSEXW wc = { sizeof(wc) };
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = L"ModelPeekUninstallerClass";
    wc.hbrBackground = g_hBrushBg;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hIcon = LoadIconW(NULL, IDI_APPLICATION);
    RegisterClassExW(&wc);

    int w = 560;
    int h = 405;
    int x = (GetSystemMetrics(SM_CXSCREEN) - w) / 2;
    int y = (GetSystemMetrics(SM_CYSCREEN) - h) / 2;

    HWND hWnd = CreateWindowExW(0, L"ModelPeekUninstallerClass", L"ModelPeek 彻底卸载向导",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        x, y, w, h,
        NULL, NULL, hInstance, NULL);

    ShowWindow(hWnd, nCmdShow);
    UpdateWindow(hWnd);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (g_hFontTitle) DeleteObject(g_hFontTitle);
    if (g_hFontBold) DeleteObject(g_hFontBold);
    if (g_hFontNormal) DeleteObject(g_hFontNormal);
    if (g_hFontSmall) DeleteObject(g_hFontSmall);
    if (g_hBrushBg) DeleteObject(g_hBrushBg);
    if (g_hBrushCard) DeleteObject(g_hBrushCard);
    if (g_hPenBorder) DeleteObject(g_hPenBorder);

    CoUninitialize();
    return (int)msg.wParam;
}
