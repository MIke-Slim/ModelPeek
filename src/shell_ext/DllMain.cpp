#include <windows.h>
#include <shlwapi.h>
#include <shlobj.h>
#include <vector>
#include <string>
#include <set>
#include "Guids.h"
#include "ClassFactory.h"
#include "ModelPeekThumbnailProvider.h"
#include "ModelPeekPreviewHandler.h"
#include "Logger.h"

HINSTANCE g_hInst = NULL;
long g_serverLocks = 0;

BOOL WINAPI DllMain(HINSTANCE hInstance, DWORD dwReason, LPVOID /*lpReserved*/) {
    if (dwReason == DLL_PROCESS_ATTACH) {
        g_hInst = hInstance;
        DisableThreadLibraryCalls(hInstance);
    }
    return TRUE;
}

STDAPI DllGetClassObject(REFCLSID rclsid, REFIID riid, void **ppv) {
    if (!ppv) return E_POINTER;
    *ppv = nullptr;

    if (IsEqualCLSID(rclsid, CLSID_ModelPeekThumbnailProvider)) {
        LogTrace(L"DllGetClassObject: requested ModelPeekThumbnailProvider");
        ClassFactory<ModelPeekThumbnailProvider> *pFactory = new (std::nothrow) ClassFactory<ModelPeekThumbnailProvider>();
        if (!pFactory) return E_OUTOFMEMORY;
        HRESULT hr = pFactory->QueryInterface(riid, ppv);
        pFactory->Release();
        return hr;
    } else if (IsEqualCLSID(rclsid, CLSID_ModelPeekPreviewHandler)) {
        LogTrace(L"DllGetClassObject: requested ModelPeekPreviewHandler");
        ClassFactory<ModelPeekPreviewHandler> *pFactory = new (std::nothrow) ClassFactory<ModelPeekPreviewHandler>();
        if (!pFactory) return E_OUTOFMEMORY;
        HRESULT hr = pFactory->QueryInterface(riid, ppv);
        pFactory->Release();
        return hr;
    }

    LogTrace(L"DllGetClassObject: unknown CLSID");
    return CLASS_E_CLASSNOTAVAILABLE;
}

STDAPI DllCanUnloadNow() {
    return (g_serverLocks == 0) ? S_OK : S_FALSE;
}

static HRESULT SetRegString(HKEY root, LPCWSTR subKey, LPCWSTR valueName, LPCWSTR value) {
    HKEY hKey;
    LONG res = RegCreateKeyExW(root, subKey, 0, NULL, REG_OPTION_NON_VOLATILE, KEY_WRITE, NULL, &hKey, NULL);
    if (res != ERROR_SUCCESS) return HRESULT_FROM_WIN32(res);
    res = RegSetValueExW(hKey, valueName, 0, REG_SZ, (const BYTE*)value, (DWORD)((wcslen(value) + 1) * sizeof(WCHAR)));
    RegCloseKey(hKey);
    return HRESULT_FROM_WIN32(res);
}

static HRESULT SetRegDword(HKEY root, LPCWSTR subKey, LPCWSTR valueName, DWORD value) {
    HKEY hKey;
    LONG res = RegCreateKeyExW(root, subKey, 0, NULL, REG_OPTION_NON_VOLATILE, KEY_WRITE, NULL, &hKey, NULL);
    if (res != ERROR_SUCCESS) return HRESULT_FROM_WIN32(res);
    res = RegSetValueExW(hKey, valueName, 0, REG_DWORD, (const BYTE*)&value, sizeof(DWORD));
    RegCloseKey(hKey);
    return HRESULT_FROM_WIN32(res);
}

static void DeleteRegTreeIfExists(HKEY root, LPCWSTR subKey) {
    RegDeleteTreeW(root, subKey);
}

static bool ClsidExistsInRegistry(LPCWSTR clsidStr) {
    std::wstring path = std::wstring(L"CLSID\\") + clsidStr;
    HKEY hKey = NULL;
    if (RegOpenKeyExW(HKEY_CLASSES_ROOT, path.c_str(), 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        RegCloseKey(hKey);
        return true;
    }
    return false;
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

static void RestoreOrRemoveShellExIfOurs(HKEY root, const std::wstring& keyPath, LPCWSTR ourClsid, LPCWSTR restoreClsid) {
    HKEY hKey = NULL;
    if (RegOpenKeyExW(root, keyPath.c_str(), 0, KEY_READ | KEY_WRITE, &hKey) == ERROR_SUCCESS) {
        WCHAR val[128] = {0};
        DWORD sz = sizeof(val);
        LONG res = RegQueryValueExW(hKey, NULL, NULL, NULL, (LPBYTE)val, &sz);
        if (res == ERROR_SUCCESS && _wcsicmp(val, ourClsid) == 0) {
            if (root == HKEY_LOCAL_MACHINE && restoreClsid && ClsidExistsInRegistry(restoreClsid)) {
                RegSetValueExW(hKey, NULL, 0, REG_SZ, (const BYTE*)restoreClsid, (DWORD)((wcslen(restoreClsid) + 1) * sizeof(WCHAR)));
                RegCloseKey(hKey);
                return;
            }
            RegCloseKey(hKey);
            RegDeleteTreeW(root, keyPath.c_str());
            return;
        }
        RegCloseKey(hKey);
    }
}

// Supported file extensions (v2.1.3 - 18 formats)
static const LPCWSTR SUPPORTED_EXTS[] = {
    // Standard CAD & Mesh
    L".step", L".stp", L".stl", L".obj", L".fbx", L".glb", L".gltf", L".3mf",
    // Tier 1 (Industrial CAD & Scanning):
    L".iges", L".igs", L".brep", L".brp", L".ply",
    // Tier 2 (Toolpath & CG):
    L".gcode", L".dae", L".3ds",
    // Tier 3 (AutoCAD & Point Clouds):
    L".dxf", L".pcd"
};

// Legacy removed extensions & ProgIDs from older experimental builds
static const LPCWSTR LEGACY_REMOVED_EXTS[] = {
    L".sldprt", L".sldasm", L".ipt", L".iam", L".rvt",
    L".las", L".laz", L".inp", L".vtu", L".vtk"
};

static const LPCWSTR LEGACY_REMOVED_PROGIDS[] = {
    L"SldPart.Document", L"Inventor.PartDocument", L"AutoCADLayerState"
};

static void CleanLegacyRegistrations(HKEY root) {
    static const LPCWSTR THUMB_KEY = L"\\ShellEx\\{e357fccd-a995-4576-b01f-234630154e96}";
    static const LPCWSTR PREV_KEY  = L"\\ShellEx\\{8895b1c6-b41f-4c1c-a562-0d564250836f}";
    static const LPCWSTR SW_THUMB_HANDLER_CLSID = L"{72670837-AA64-4C1D-AB58-A9D9D31A1216}";

    for (LPCWSTR ext : LEGACY_REMOVED_EXTS) {
        std::wstring base = std::wstring(L"Software\\Classes\\") + ext;
        if (_wcsicmp(ext, L".sldprt") == 0) {
            RestoreOrRemoveShellExIfOurs(root, base + THUMB_KEY, CLSID_THUMBNAIL_STRING, SW_THUMB_HANDLER_CLSID);
        } else {
            RemoveShellExIfOurs(root, base + THUMB_KEY, CLSID_THUMBNAIL_STRING);
        }
        RemoveShellExIfOurs(root, base + PREV_KEY,  CLSID_PREVIEW_STRING);
    }
    for (LPCWSTR pid : LEGACY_REMOVED_PROGIDS) {
        std::wstring base = std::wstring(L"Software\\Classes\\") + pid;
        RemoveShellExIfOurs(root, base + THUMB_KEY, CLSID_THUMBNAIL_STRING);
        RemoveShellExIfOurs(root, base + PREV_KEY,  CLSID_PREVIEW_STRING);
    }
}

static std::vector<std::wstring> CollectProgIdsForExt(HKEY root, LPCWSTR ext) {
    std::set<std::wstring> uniquePids;
    auto queryProgId = [&](HKEY hR, const std::wstring& kPath, LPCWSTR vName) {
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

    queryProgId(root, std::wstring(L"Software\\Classes\\") + ext, NULL);
    queryProgId(HKEY_CURRENT_USER, std::wstring(L"Software\\Classes\\") + ext, NULL);
    queryProgId(HKEY_LOCAL_MACHINE, std::wstring(L"Software\\Classes\\") + ext, NULL);
    queryProgId(HKEY_CURRENT_USER, std::wstring(L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\FileExts\\") + ext + L"\\UserChoice", L"ProgId");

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

static HKEY GetRegistryRoot() {
    HKEY testKey = NULL;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"Software\\Classes", 0, KEY_WRITE, &testKey) == ERROR_SUCCESS) {
        RegCloseKey(testKey);
        return HKEY_LOCAL_MACHINE;
    }
    return HKEY_CURRENT_USER;
}

STDAPI DllRegisterServer() {
    WCHAR dllPath[MAX_PATH];
    GetModuleFileNameW(g_hInst, dllPath, MAX_PATH);
    LogTrace(std::wstring(L"DllRegisterServer started for: ") + dllPath);

    HKEY root = GetRegistryRoot();

    // 1. Register Thumbnail Provider CLSID
    std::wstring thumbClsidKey = L"Software\\Classes\\CLSID\\" + std::wstring(CLSID_THUMBNAIL_STRING);
    SetRegString(root, thumbClsidKey.c_str(), NULL, L"ModelPeek Thumbnail Provider");
    SetRegString(root, (thumbClsidKey + L"\\InprocServer32").c_str(), NULL, dllPath);
    SetRegString(root, (thumbClsidKey + L"\\InprocServer32").c_str(), L"ThreadingModel", L"Apartment");
    SetRegDword(root, thumbClsidKey.c_str(), L"DisableProcessIsolation", 1);

    // 2. Register Preview Handler CLSID
    std::wstring prevClsidKey = L"Software\\Classes\\CLSID\\" + std::wstring(CLSID_PREVIEW_STRING);
    SetRegString(root, prevClsidKey.c_str(), NULL, L"ModelPeek Preview Handler");
    SetRegString(root, prevClsidKey.c_str(), L"DisplayName", L"ModelPeek 3D Previewer");
    SetRegString(root, prevClsidKey.c_str(), L"AppID", PREVHOST_APPID_STRING);
    SetRegString(root, (prevClsidKey + L"\\InprocServer32").c_str(), NULL, dllPath);
    SetRegString(root, (prevClsidKey + L"\\InprocServer32").c_str(), L"ThreadingModel", L"Apartment");
    SetRegDword(root, prevClsidKey.c_str(), L"DisableProcessIsolation", 1);

    // 3. Register to Windows PreviewHandlers list
    SetRegString(root,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\PreviewHandlers",
        CLSID_PREVIEW_STRING,
        L"ModelPeek 3D Previewer");

    // 4. Associate extensions and their ProgIDs
    for (LPCWSTR ext : SUPPORTED_EXTS) {
        std::wstring shellExThumb = std::wstring(L"Software\\Classes\\") + ext + L"\\ShellEx\\{e357fccd-a995-4576-b01f-234630154e96}";
        SetRegString(root, shellExThumb.c_str(), NULL, CLSID_THUMBNAIL_STRING);

        std::wstring shellExPrev = std::wstring(L"Software\\Classes\\") + ext + L"\\ShellEx\\{8895b1c6-b41f-4c1c-a562-0d564250836f}";
        SetRegString(root, shellExPrev.c_str(), NULL, CLSID_PREVIEW_STRING);

        // Also query any associated ProgIDs so Explorer uses ModelPeek even with 3rd party associations
        std::vector<std::wstring> progIds = CollectProgIdsForExt(root, ext);

        for (const auto& pid : progIds) {
            if (pid.empty()) continue;
            std::wstring pThumb = std::wstring(L"Software\\Classes\\") + pid + L"\\ShellEx\\{e357fccd-a995-4576-b01f-234630154e96}";
            SetRegString(root, pThumb.c_str(), NULL, CLSID_THUMBNAIL_STRING);
            std::wstring pPrev = std::wstring(L"Software\\Classes\\") + pid + L"\\ShellEx\\{8895b1c6-b41f-4c1c-a562-0d564250836f}";
            SetRegString(root, pPrev.c_str(), NULL, CLSID_PREVIEW_STRING);
        }
    }

    // 5. Remove any stale v2.2.0 experimental registrations (always clean HKCU, and HKLM when admin)
    CleanLegacyRegistrations(HKEY_CURRENT_USER);
    if (root == HKEY_LOCAL_MACHINE) {
        CleanLegacyRegistrations(HKEY_LOCAL_MACHINE);
    }

    // Notify Explorer of shell changes
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);
    LogTrace(L"DllRegisterServer completed successfully.");
    return S_OK;
}

static void UnregisterOwnShellExInRoot(HKEY root) {
    static const LPCWSTR THUMB_KEY = L"\\ShellEx\\{e357fccd-a995-4576-b01f-234630154e96}";
    static const LPCWSTR PREV_KEY  = L"\\ShellEx\\{8895b1c6-b41f-4c1c-a562-0d564250836f}";

    std::wstring thumbClsidKey = L"Software\\Classes\\CLSID\\" + std::wstring(CLSID_THUMBNAIL_STRING);
    DeleteRegTreeIfExists(root, thumbClsidKey.c_str());

    std::wstring prevClsidKey = L"Software\\Classes\\CLSID\\" + std::wstring(CLSID_PREVIEW_STRING);
    DeleteRegTreeIfExists(root, prevClsidKey.c_str());

    HKEY hKey = NULL;
    if (RegOpenKeyExW(root, L"Software\\Microsoft\\Windows\\CurrentVersion\\PreviewHandlers", 0, KEY_WRITE, &hKey) == ERROR_SUCCESS) {
        RegDeleteValueW(hKey, CLSID_PREVIEW_STRING);
        RegCloseKey(hKey);
    }

    for (LPCWSTR ext : SUPPORTED_EXTS) {
        std::wstring extBase = std::wstring(L"Software\\Classes\\") + ext;
        RemoveShellExIfOurs(root, extBase + THUMB_KEY, CLSID_THUMBNAIL_STRING);
        RemoveShellExIfOurs(root, extBase + PREV_KEY,  CLSID_PREVIEW_STRING);

        std::vector<std::wstring> progIds = CollectProgIdsForExt(root, ext);
        for (const auto& pid : progIds) {
            if (pid.empty()) continue;
            std::wstring pBase = std::wstring(L"Software\\Classes\\") + pid;
            RemoveShellExIfOurs(root, pBase + THUMB_KEY, CLSID_THUMBNAIL_STRING);
            RemoveShellExIfOurs(root, pBase + PREV_KEY,  CLSID_PREVIEW_STRING);
        }
    }
}

STDAPI DllUnregisterServer() {
    HKEY root = GetRegistryRoot();

    UnregisterOwnShellExInRoot(HKEY_CURRENT_USER);
    CleanLegacyRegistrations(HKEY_CURRENT_USER);
    if (root == HKEY_LOCAL_MACHINE) {
        UnregisterOwnShellExInRoot(HKEY_LOCAL_MACHINE);
        CleanLegacyRegistrations(HKEY_LOCAL_MACHINE);
    }

    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);
    return S_OK;
}
