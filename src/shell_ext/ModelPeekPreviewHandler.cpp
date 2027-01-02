#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include "ModelPeekPreviewHandler.h"
#include "Guids.h"
#include "WebView2Callbacks.h"
#include "Logger.h"
#include <shlwapi.h>
#include <shlobj.h>
#include <sstream>
#include <iomanip>
#include <vector>
#include <cstdint>
#include <cwctype>

extern HINSTANCE g_hInst;
extern long g_serverLocks;

static const WCHAR* PREVIEW_WND_CLASS = L"ModelPeekPreviewHostClass";
static const UINT_PTR TIMER_ENABLE_INPUT = 1001;
static const UINT WM_APP_MODEL_READY = WM_APP + 101;
static const uint64_t MIN_VALID_STL_BYTES = 84ULL;
static const uint64_t MAX_VALID_STL_BYTES = 250ULL * 1024ULL * 1024ULL;

// Process-wide warm WebView2 environment to eliminate cold startup latency
static ICoreWebView2Environment* s_sharedEnv = nullptr;

static bool IsValidStlCacheFile(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA fad = {0};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad)) {
        return false;
    }
    if (fad.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
        return false;
    }
    uint64_t sz = ((uint64_t)fad.nFileSizeHigh << 32) | fad.nFileSizeLow;
    return sz >= MIN_VALID_STL_BYTES && sz <= MAX_VALID_STL_BYTES;
}

static std::wstring GetViewerPrefsPath() {
    std::wstring lowDir = GetLocalLowDir();
    if (lowDir.empty()) return L"";
    return lowDir + L"\\viewer_prefs.ini";
}

static bool IsValidViewerTheme(const std::wstring& theme) {
    return theme == L"theme-dark" || theme == L"theme-blueprint" ||
           theme == L"theme-studio" || theme == L"theme-grid";
}

static bool IsValidViewerLang(const std::wstring& lang) {
    return lang == L"zh" || lang == L"en";
}

static std::wstring GetDefaultSystemLang() {
    return (PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_CHINESE) ? L"zh" : L"en";
}

static void LoadViewerPrefs(std::wstring& outTheme, std::wstring& outLang) {
    outTheme = L"theme-dark";
    outLang = GetDefaultSystemLang();

    std::wstring path = GetViewerPrefsPath();
    if (path.empty()) return;

    HANDLE hFile = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) return;

    char buf[512] = {0};
    DWORD read = 0;
    BOOL ok = ReadFile(hFile, buf, sizeof(buf) - 1, &read, NULL);
    CloseHandle(hFile);
    if (!ok || read == 0) return;

    std::string content(buf, read);
    size_t start = 0;
    while (start < content.size()) {
        size_t end = content.find('\n', start);
        std::string line = (end == std::string::npos) ? content.substr(start) : content.substr(start, end - start);
        if (!line.empty() && line.back() == '\r') line.pop_back();

        size_t eq = line.find('=');
        if (eq != std::string::npos) {
            std::string k = line.substr(0, eq);
            std::string v = line.substr(eq + 1);
            std::wstring wv(v.begin(), v.end());
            if (k == "theme" && IsValidViewerTheme(wv)) {
                outTheme = wv;
            } else if (k == "lang" && IsValidViewerLang(wv)) {
                outLang = wv;
            }
        }
        if (end == std::string::npos) break;
        start = end + 1;
    }
}

static void SaveViewerPrefs(const std::wstring& theme, const std::wstring& lang) {
    if (!IsValidViewerTheme(theme) || !IsValidViewerLang(lang)) return;
    std::wstring path = GetViewerPrefsPath();
    if (path.empty()) return;

    std::string data = "theme=" + std::string(theme.begin(), theme.end()) +
                       "\nlang=" + std::string(lang.begin(), lang.end()) + "\n";

    HANDLE hFile = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) return;

    DWORD written = 0;
    WriteFile(hFile, data.data(), (DWORD)data.size(), &written, NULL);
    FlushFileBuffers(hFile);
    CloseHandle(hFile);
}

static std::wstring GetLowerExt(const std::wstring& filePath) {
    size_t dot = filePath.find_last_of(L'.');
    if (dot == std::wstring::npos) return L"";
    std::wstring ext = filePath.substr(dot);
    for (auto& c : ext) c = (WCHAR)towlower(c);
    return ext;
}

struct ConversionTask {
    ModelPeekPreviewHandler* self;
    uint64_t reqId;
    std::wstring srcPath;
    std::wstring cachePath;
    std::wstring displayName;
    HWND hwndNotify;
};

bool ModelPeekPreviewHandler::IsSupportedPreviewExt(const std::wstring& filePath) {
    std::wstring ext = GetLowerExt(filePath);
    static const LPCWSTR SUPPORTED[] = {
        L".step", L".stp", L".stl", L".obj", L".fbx", L".glb", L".gltf", L".3mf",
        L".iges", L".igs", L".brep", L".brp", L".ply",
        L".gcode", L".dae", L".3ds", L".dxf", L".pcd"
    };
    for (LPCWSTR s : SUPPORTED) {
        if (ext == s) return true;
    }
    return false;
}

std::wstring ModelPeekPreviewHandler::GetFileNamePart(const std::wstring& filePath) {
    size_t pos = filePath.find_last_of(L"\\/");
    return (pos == std::wstring::npos) ? filePath : filePath.substr(pos + 1);
}

std::wstring ModelPeekPreviewHandler::UrlEncodePath(const std::wstring& input, bool normalizeSlashes) {
    if (input.empty()) return L"";
    int utf8Len = WideCharToMultiByte(CP_UTF8, 0, input.c_str(), (int)input.size(), NULL, 0, NULL, NULL);
    if (utf8Len <= 0) return L"";
    std::string utf8(utf8Len, '\0');
    WideCharToMultiByte(CP_UTF8, 0, input.c_str(), (int)input.size(), &utf8[0], utf8Len, NULL, NULL);

    static const WCHAR hexDigits[] = L"0123456789ABCDEF";
    std::wstring out;
    out.reserve(utf8.size() * 2);
    for (unsigned char b : utf8) {
        if (normalizeSlashes && b == '\\') {
            out.push_back(L'/');
        } else if ((b >= 'A' && b <= 'Z') || (b >= 'a' && b <= 'z') || (b >= '0' && b <= '9') ||
                   b == '-' || b == '_' || b == '.' || b == '~' || (normalizeSlashes && b == '/')) {
            out.push_back((WCHAR)b);
        } else {
            out.push_back(L'%');
            out.push_back(hexDigits[(b >> 4) & 0xF]);
            out.push_back(hexDigits[b & 0xF]);
        }
    }
    return out;
}

std::wstring ModelPeekPreviewHandler::JsonEscapeString(const std::wstring& input) {
    std::wstring out;
    out.reserve(input.size() + 16);
    for (WCHAR c : input) {
        switch (c) {
            case L'\\': out += L"\\\\"; break;
            case L'"':  out += L"\\\""; break;
            case L'\b': out += L"\\b";  break;
            case L'\f': out += L"\\f";  break;
            case L'\n': out += L"\\n";  break;
            case L'\r': out += L"\\r";  break;
            case L'\t': out += L"\\t";  break;
            default:
                if (c < 0x20) {
                    WCHAR buf[8];
                    swprintf(buf, 8, L"\\u%04x", (unsigned int)c);
                    out += buf;
                } else {
                    out += c;
                }
                break;
        }
    }
    return out;
}

ModelPeekPreviewHandler::ModelPeekPreviewHandler()
    : m_refCount(1),
      m_hwndParent(NULL),
      m_hwndPreview(NULL),
      m_punkSite(nullptr),
      m_pFrame(nullptr),
      m_controller(nullptr),
      m_webview(nullptr),
      m_previewRequestId(0),
      m_isUnloaded(false),
      m_isInitializingWebView(false),
      m_navCompleted(false),
      m_pendingModelReqId(0),
      m_hActiveWorkerJob(NULL),
      m_hActiveWorkerProc(NULL) {
    ZeroMemory(&m_rcParent, sizeof(m_rcParent));
    ZeroMemory(&m_navCompletedToken, sizeof(m_navCompletedToken));
    ZeroMemory(&m_accelKeyToken, sizeof(m_accelKeyToken));
    ZeroMemory(&m_moveFocusToken, sizeof(m_moveFocusToken));
    ZeroMemory(&m_webMessageToken, sizeof(m_webMessageToken));
    InitializeCriticalSection(&m_cs);
    LogTrace(L"ModelPeekPreviewHandler created");
    InterlockedIncrement(&g_serverLocks);
}

ModelPeekPreviewHandler::~ModelPeekPreviewHandler() {
    LogTrace(L"ModelPeekPreviewHandler destroyed");
    Unload();
    if (m_pFrame) {
        m_pFrame->Release();
        m_pFrame = nullptr;
    }
    if (m_punkSite) {
        m_punkSite->Release();
        m_punkSite = nullptr;
    }
    DeleteCriticalSection(&m_cs);
    InterlockedDecrement(&g_serverLocks);
}

STDMETHODIMP ModelPeekPreviewHandler::QueryInterface(REFIID riid, void **ppv) {
    if (!ppv) return E_POINTER;
    if (riid == IID_IUnknown || riid == __uuidof(IPreviewHandler)) {
        *ppv = static_cast<IPreviewHandler*>(this);
    } else if (riid == __uuidof(IInitializeWithItem)) {
        *ppv = static_cast<IInitializeWithItem*>(this);
    } else if (riid == __uuidof(IInitializeWithFile)) {
        *ppv = static_cast<IInitializeWithFile*>(this);
    } else if (riid == __uuidof(IObjectWithSite)) {
        *ppv = static_cast<IObjectWithSite*>(this);
    } else if (riid == __uuidof(IOleWindow)) {
        *ppv = static_cast<IOleWindow*>(this);
    } else if (riid == __uuidof(IPreviewHandlerVisuals)) {
        *ppv = static_cast<IPreviewHandlerVisuals*>(this);
    } else {
        // Explicitly do NOT expose IInitializeWithStream so Explorer supplies the real file path
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    AddRef();
    return S_OK;
}

STDMETHODIMP_(ULONG) ModelPeekPreviewHandler::AddRef() {
    return InterlockedIncrement(&m_refCount);
}

STDMETHODIMP_(ULONG) ModelPeekPreviewHandler::Release() {
    ULONG count = InterlockedDecrement(&m_refCount);
    if (count == 0) delete this;
    return count;
}

STDMETHODIMP ModelPeekPreviewHandler::Initialize(LPCWSTR pszFilePath, DWORD /*grfMode*/) {
    LogTrace(std::wstring(L"PreviewHandler::Initialize(File): ") + (pszFilePath ? pszFilePath : L"null"));
    if (!pszFilePath || !IsSupportedPreviewExt(pszFilePath)) {
        m_filePath.clear();
        return E_FAIL;
    }
    m_filePath = pszFilePath;
    return S_OK;
}

STDMETHODIMP ModelPeekPreviewHandler::Initialize(IShellItem *psi, DWORD /*grfMode*/) {
    LogTrace(L"PreviewHandler::Initialize(IShellItem*)");
    if (!psi) return E_INVALIDARG;
    LPWSTR pszPath = nullptr;
    HRESULT hr = psi->GetDisplayName(SIGDN_FILESYSPATH, &pszPath);
    if (SUCCEEDED(hr) && pszPath) {
        std::wstring path = pszPath;
        CoTaskMemFree(pszPath);
        if (!IsSupportedPreviewExt(path)) {
            m_filePath.clear();
            return E_FAIL;
        }
        m_filePath = std::move(path);
        LogTrace(std::wstring(L"PreviewHandler::Initialize(IShellItem) got path: ") + m_filePath);
        return S_OK;
    }
    return FAILED(hr) ? hr : E_FAIL;
}

STDMETHODIMP ModelPeekPreviewHandler::SetSite(IUnknown *pUnkSite) {
    LogTrace(L"PreviewHandler::SetSite called");
    if (m_pFrame) {
        m_pFrame->Release();
        m_pFrame = nullptr;
    }
    if (m_punkSite) {
        m_punkSite->Release();
        m_punkSite = nullptr;
    }
    m_punkSite = pUnkSite;
    if (m_punkSite) {
        m_punkSite->AddRef();
        m_punkSite->QueryInterface(IID_IPreviewHandlerFrame, (void**)&m_pFrame);
    }
    return S_OK;
}

STDMETHODIMP ModelPeekPreviewHandler::GetSite(REFIID riid, void **ppvSite) {
    if (!ppvSite) return E_POINTER;
    *ppvSite = nullptr;
    if (!m_punkSite) return E_FAIL;
    return m_punkSite->QueryInterface(riid, ppvSite);
}

static HWND FindActivePreviewHost(HWND hTop) {
    struct SearchContext {
        HWND hHost;
    } ctx = { NULL };

    EnumChildWindows(hTop, [](HWND hChild, LPARAM lp) -> BOOL {
        WCHAR cls[128] = { 0 };
        GetClassNameW(hChild, cls, 128);
        if (wcscmp(cls, L"Shell Preview Extension Host") == 0 && IsWindowVisible(hChild)) {
            RECT rc;
            GetWindowRect(hChild, &rc);
            int w = rc.right - rc.left;
            int h = rc.bottom - rc.top;
            if (w > 50 && h > 50) {
                SearchContext* pCtx = reinterpret_cast<SearchContext*>(lp);
                pCtx->hHost = hChild;
                return FALSE;
            }
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&ctx));

    return ctx.hHost;
}

HWND ModelPeekPreviewHandler::ResolveValidParent(HWND candidateHwnd, IUnknown* pSite, RECT* outRc) {
    if (candidateHwnd && IsWindow(candidateHwnd)) {
        if (outRc && (outRc->right - outRc->left <= 0 || outRc->bottom - outRc->top <= 0)) {
            GetClientRect(candidateHwnd, outRc);
        }
        return candidateHwnd;
    }

    LogTrace(L"ResolveValidParent: Candidate HWND is invalid (" + std::to_wstring((UINT_PTR)candidateHwnd) + L"). Attempting recovery...");

    // 1. Try querying site for IOleWindow
    if (pSite) {
        IOleWindow* pOleWnd = nullptr;
        if (SUCCEEDED(pSite->QueryInterface(IID_IOleWindow, (void**)&pOleWnd)) && pOleWnd) {
            HWND hSite = NULL;
            if (SUCCEEDED(pOleWnd->GetWindow(&hSite)) && IsWindow(hSite)) {
                pOleWnd->Release();
                if (outRc && (outRc->right - outRc->left <= 0 || outRc->bottom - outRc->top <= 0)) {
                    GetClientRect(hSite, outRc);
                }
                return hSite;
            }
            pOleWnd->Release();
        }
    }

    // 2. Search foreground window if it is an Explorer window
    HWND hForeground = GetForegroundWindow();
    if (hForeground) {
        HWND hHost = FindActivePreviewHost(hForeground);
        if (hHost && IsWindow(hHost)) {
            if (outRc) GetClientRect(hHost, outRc);
            return hHost;
        }
    }

    // 3. Search all top-level CabinetWClass windows
    HWND hFound = NULL;
    EnumWindows([](HWND hTop, LPARAM lp) -> BOOL {
        WCHAR cls[128] = { 0 };
        GetClassNameW(hTop, cls, 128);
        if (wcscmp(cls, L"CabinetWClass") == 0 && IsWindowVisible(hTop)) {
            HWND hHost = FindActivePreviewHost(hTop);
            if (hHost && IsWindow(hHost)) {
                *reinterpret_cast<HWND*>(lp) = hHost;
                return FALSE;
            }
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&hFound));

    if (hFound && IsWindow(hFound)) {
        if (outRc) GetClientRect(hFound, outRc);
        return hFound;
    }

    return candidateHwnd;
}

STDMETHODIMP ModelPeekPreviewHandler::SetWindow(HWND hwnd, const RECT *prc) {
    if (!prc) return E_INVALIDARG;
    m_rcParent = *prc;
    m_hwndParent = ResolveValidParent(hwnd, m_punkSite, &m_rcParent);
    if (m_hwndPreview) {
        if (m_hwndParent && IsWindow(m_hwndParent)) {
            SetParent(m_hwndPreview, m_hwndParent);
        }
        SetRect(&m_rcParent);
    }
    return S_OK;
}

STDMETHODIMP ModelPeekPreviewHandler::SetRect(const RECT *prc) {
    if (!prc) return E_INVALIDARG;
    m_rcParent = *prc;
    int w = m_rcParent.right - m_rcParent.left;
    int h = m_rcParent.bottom - m_rcParent.top;
    if (w <= 0 && m_hwndParent && IsWindow(m_hwndParent)) {
        RECT clRc = {0};
        GetClientRect(m_hwndParent, &clRc);
        w = clRc.right - clRc.left;
        h = clRc.bottom - clRc.top;
    }
    if (w <= 0) w = 300;
    if (h <= 0) h = 300;

    if (m_hwndPreview) {
        SetWindowPos(m_hwndPreview, NULL, 0, 0, w, h, SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
    if (m_controller) {
        RECT bounds = { 0, 0, w, h };
        m_controller->put_Bounds(bounds);
    }
    return S_OK;
}

LRESULT CALLBACK ModelPeekPreviewHandler::WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_SIZE: {
            ModelPeekPreviewHandler* pThis = (ModelPeekPreviewHandler*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
            if (pThis && pThis->m_controller) {
                RECT rc;
                GetClientRect(hwnd, &rc);
                if (rc.right > 0 && rc.bottom > 0) {
                    pThis->m_controller->put_Bounds(rc);
                }
            }
            return 0;
        }
        case WM_TIMER: {
            if (wParam == TIMER_ENABLE_INPUT) {
                KillTimer(hwnd, TIMER_ENABLE_INPUT);
                // Re-enable input without activating or stealing focus from Explorer
                EnableWindow(hwnd, TRUE);
                return 0;
            }
            break;
        }
        case WM_APP_MODEL_READY: {
            ModelPeekPreviewHandler* pThis = (ModelPeekPreviewHandler*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
            if (pThis) {
                std::wstring path;
                std::wstring displayName;
                uint64_t reqId = 0;
                EnterCriticalSection(&pThis->m_cs);
                path = pThis->m_pendingModelPath;
                displayName = pThis->m_pendingDisplayName;
                reqId = pThis->m_pendingModelReqId;
                LeaveCriticalSection(&pThis->m_cs);

                if (!pThis->m_isUnloaded && reqId == pThis->m_previewRequestId && pThis->m_webview) {
                    if (pThis->m_navCompleted) {
                        pThis->DeliverModelToViewer(path, displayName);
                    }
                    // Otherwise NavigationCompleted handler will pick up pending model
                }
            }
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
    }
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

bool ModelPeekPreviewHandler::CreateChildWindow() {
    if (!m_hwndParent || !IsWindow(m_hwndParent)) {
        m_hwndParent = ResolveValidParent(m_hwndParent, m_punkSite, &m_rcParent);
    }
    if (!m_hwndParent || !IsWindow(m_hwndParent)) {
        LogTrace(L"CreateChildWindow: m_hwndParent is invalid");
        return false;
    }

    WNDCLASSEXW wc = { sizeof(wc) };
    wc.cbSize = sizeof(WNDCLASSEXW);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = g_hInst;
    wc.lpszClassName = PREVIEW_WND_CLASS;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClassExW(&wc);

    int w = m_rcParent.right - m_rcParent.left;
    int h = m_rcParent.bottom - m_rcParent.top;
    if (w <= 0 || h <= 0) {
        RECT clRc = {0};
        GetClientRect(m_hwndParent, &clRc);
        w = clRc.right - clRc.left;
        h = clRc.bottom - clRc.top;
    }
    if (w <= 0) w = 300;
    if (h <= 0) h = 300;

    // Start WS_DISABLED so Windows kernel blocks Chromium's unsolicited SetFocus during init/first navigation
    m_hwndPreview = CreateWindowExW(
        0, PREVIEW_WND_CLASS, L"ModelPeekPreview",
        WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | WS_DISABLED,
        0, 0, w, h,
        m_hwndParent, NULL, g_hInst, NULL
    );

    if (m_hwndPreview) {
        SetWindowLongPtrW(m_hwndPreview, GWLP_USERDATA, (LONG_PTR)this);
        return true;
    }
    LogTrace(L"CreateChildWindow CreateWindowExW FAILED err=" + std::to_wstring(GetLastError()));
    return false;
}

std::wstring ModelPeekPreviewHandler::GetViewerHtmlPath() {
    WCHAR modulePath[MAX_PATH];
    GetModuleFileNameW(g_hInst, modulePath, MAX_PATH);
    PathRemoveFileSpecW(modulePath);

    std::wstring viewerPath = std::wstring(modulePath) + L"\\viewer\\index.html";
    if (!PathFileExistsW(viewerPath.c_str())) {
        viewerPath = std::wstring(modulePath) + L"\\..\\src\\viewer\\index.html";
    }
    return viewerPath;
}

std::wstring ModelPeekPreviewHandler::GetPreviewCacheDir() {
    std::wstring lowDir = GetLocalLowDir();
    if (lowDir.empty()) return L"";
    std::wstring cacheDir = lowDir + L"\\cache\\preview_mesh";
    CreateDirectoryW((lowDir + L"\\cache").c_str(), NULL);
    CreateDirectoryW(cacheDir.c_str(), NULL);
    return cacheDir;
}

bool ModelPeekPreviewHandler::MapFolderToVirtualHost(LPCWSTR hostName, const std::wstring& folderPath) {
    if (!m_webview || !hostName || folderPath.empty()) return false;
    ICoreWebView2_3* wv3 = nullptr;
    HRESULT hr = m_webview->QueryInterface(IID_ICoreWebView2_3, (void**)&wv3);
    if (FAILED(hr) || !wv3) {
        LogTrace(L"QueryInterface(IID_ICoreWebView2_3) FAILED hr=" + std::to_wstring(hr));
        return false;
    }
    hr = wv3->SetVirtualHostNameToFolderMapping(
        hostName,
        folderPath.c_str(),
        COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_ALLOW
    );
    wv3->Release();
    if (FAILED(hr)) {
        LogTrace(std::wstring(L"SetVirtualHostNameToFolderMapping FAILED host=") + hostName + L" hr=" + std::to_wstring(hr));
        return false;
    }
    return true;
}

std::wstring ModelPeekPreviewHandler::MapFileToVirtualUrl(const std::wstring& filePath) {
    if (filePath.empty()) return L"";
    size_t pos = filePath.find_last_of(L"\\/");
    if (pos == std::wstring::npos) return L"";

    std::wstring dirPath = filePath.substr(0, pos);
    if (dirPath.size() == 2 && dirPath[1] == L':') {
        dirPath.push_back(L'\\');
    }
    std::wstring fileName = filePath.substr(pos + 1);

    std::wstring cacheDir = GetPreviewCacheDir();
    auto stripSlash = [](std::wstring p) {
        while (p.size() > 3 && (p.back() == L'\\' || p.back() == L'/')) p.pop_back();
        return p;
    };

    std::wstring hostName = L"model.modelpeek.local";
    if (!cacheDir.empty() && _wcsicmp(stripSlash(dirPath).c_str(), stripSlash(cacheDir).c_str()) == 0) {
        hostName = L"cache.modelpeek.local";
        MapFolderToVirtualHost(hostName.c_str(), cacheDir);
    } else {
        if (!MapFolderToVirtualHost(hostName.c_str(), dirPath)) {
            return L"";
        }
    }

    return L"https://" + hostName + L"/" + UrlEncodePath(fileName, false);
}

std::wstring ModelPeekPreviewHandler::GetPreviewCachePath(const std::wstring& filePath, bool& outNeedsConversion) {
    std::wstring ext = GetLowerExt(filePath);
    bool isCadBrep = (ext == L".step" || ext == L".stp" || ext == L".iges" || ext == L".igs" || ext == L".brep" || ext == L".brp");
    if (!isCadBrep) {
        outNeedsConversion = false;
        return filePath;
    }

    std::wstring cacheDir = GetPreviewCacheDir();
    if (cacheDir.empty()) {
        outNeedsConversion = false;
        return filePath;
    }

    WIN32_FILE_ATTRIBUTE_DATA fad = {0};
    uint64_t lastWrite = 0;
    uint64_t fileSize = 0;
    if (GetFileAttributesExW(filePath.c_str(), GetFileExInfoStandard, &fad)) {
        lastWrite = ((uint64_t)fad.ftLastWriteTime.dwHighDateTime << 32) | fad.ftLastWriteTime.dwLowDateTime;
        fileSize = ((uint64_t)fad.nFileSizeHigh << 32) | fad.nFileSizeLow;
    }

    uint64_t hash = 14695981039346656037ULL;
    for (WCHAR c : filePath) {
        hash ^= (uint64_t)(towlower(c));
        hash *= 1099511628211ULL;
    }
    hash ^= lastWrite;
    hash *= 1099511628211ULL;
    hash ^= fileSize;
    hash *= 1099511628211ULL;

    std::wstringstream ss;
    ss << cacheDir << L"\\" << std::hex << hash << L".stl";
    std::wstring cachedStl = ss.str();

    if (PathFileExistsW(cachedStl.c_str())) {
        if (IsValidStlCacheFile(cachedStl)) {
            outNeedsConversion = false;
            return cachedStl;
        }
        DeleteFileW(cachedStl.c_str());
    }

    outNeedsConversion = true;
    return cachedStl;
}

void ModelPeekPreviewHandler::CancelActiveWorker() {
    HANDLE hJob = NULL;
    HANDLE hProc = NULL;
    EnterCriticalSection(&m_cs);
    hJob = m_hActiveWorkerJob;
    m_hActiveWorkerJob = NULL;
    hProc = m_hActiveWorkerProc;
    m_hActiveWorkerProc = NULL;
    LeaveCriticalSection(&m_cs);

    if (hProc) {
        TerminateProcess(hProc, 1);
        CloseHandle(hProc);
    }
    if (hJob) {
        TerminateJobObject(hJob, 1);
        CloseHandle(hJob);
    }
}

DWORD WINAPI ModelPeekPreviewHandler::ConversionThreadProc(LPVOID lpParam) {
    ConversionTask* task = reinterpret_cast<ConversionTask*>(lpParam);
    ModelPeekPreviewHandler* self = task->self;

    bool converted = false;

    // 1. Try Named Pipe daemon IPC if available
    LPCWSTR pipeName = L"\\\\.\\pipe\\ModelPeekWorkerPipe";
    if (WaitNamedPipeW(pipeName, 20)) {
        HANDLE hPipe = CreateFileW(pipeName, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
        if (hPipe != INVALID_HANDLE_VALUE) {
            std::wstringstream req;
            req << L"convert\t" << task->srcPath << L"\t" << task->cachePath;
            std::wstring reqStr = req.str();
            DWORD written = 0;
            if (WriteFile(hPipe, reqStr.c_str(), (DWORD)(reqStr.length() * sizeof(WCHAR)), &written, NULL)) {
                WCHAR resp[128] = {0};
                DWORD read = 0;
                ReadFile(hPipe, resp, sizeof(resp) - sizeof(WCHAR), &read, NULL);
            }
            CloseHandle(hPipe);
            if (IsValidStlCacheFile(task->cachePath)) {
                converted = true;
            } else {
                DeleteFileW(task->cachePath.c_str());
            }
        }
    }

    // 2. Spawn ModelPeekWorker.exe inside a Job Object (kills python child tree on cancel/timeout)
    if (!converted && !self->m_isUnloaded && task->reqId == self->m_previewRequestId) {
        WCHAR modulePath[MAX_PATH];
        GetModuleFileNameW(g_hInst, modulePath, MAX_PATH);
        PathRemoveFileSpecW(modulePath);
        std::wstring workerExe = std::wstring(modulePath) + L"\\ModelPeekWorker.exe";

        std::wstringstream cmd;
        cmd << L"\"" << workerExe << L"\" convert \"" << task->srcPath << L"\" \"" << task->cachePath << L"\"";
        std::wstring cmdStr = cmd.str();
        std::vector<WCHAR> cmdLine(cmdStr.begin(), cmdStr.end());
        cmdLine.push_back(L'\0');

        HANDLE hJob = CreateJobObjectW(NULL, NULL);
        if (hJob) {
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION jeli = {};
            jeli.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
            SetInformationJobObject(hJob, JobObjectExtendedLimitInformation, &jeli, sizeof(jeli));
        }

        STARTUPINFOW si = { sizeof(si) };
        PROCESS_INFORMATION pi = {0};
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;

        if (CreateProcessW(NULL, cmdLine.data(), NULL, NULL, FALSE, CREATE_NO_WINDOW | CREATE_SUSPENDED, NULL, NULL, &si, &pi)) {
            if (hJob) {
                AssignProcessToJobObject(hJob, pi.hProcess);
            }

            EnterCriticalSection(&self->m_cs);
            bool stillCurrent = (!self->m_isUnloaded && task->reqId == self->m_previewRequestId);
            if (stillCurrent) {
                if (hJob) self->m_hActiveWorkerJob = hJob;
                HANDLE hDupProc = NULL;
                DuplicateHandle(GetCurrentProcess(), pi.hProcess, GetCurrentProcess(), &hDupProc, 0, FALSE, DUPLICATE_SAME_ACCESS);
                self->m_hActiveWorkerProc = hDupProc;
            }
            LeaveCriticalSection(&self->m_cs);

            if (!stillCurrent) {
                TerminateProcess(pi.hProcess, 1);
                CloseHandle(pi.hProcess);
                CloseHandle(pi.hThread);
                if (hJob) CloseHandle(hJob);
            } else {
                ResumeThread(pi.hThread);
                CloseHandle(pi.hThread);

                DWORD waitRes = WaitForSingleObject(pi.hProcess, 15000);
                if (waitRes == WAIT_TIMEOUT) {
                    TerminateProcess(pi.hProcess, 1);
                    if (hJob) TerminateJobObject(hJob, 1);
                }
                CloseHandle(pi.hProcess);

                EnterCriticalSection(&self->m_cs);
                if (self->m_hActiveWorkerProc) {
                    CloseHandle(self->m_hActiveWorkerProc);
                    self->m_hActiveWorkerProc = NULL;
                }
                if (self->m_hActiveWorkerJob == hJob) {
                    self->m_hActiveWorkerJob = NULL;
                }
                LeaveCriticalSection(&self->m_cs);

                if (hJob) CloseHandle(hJob);
            }
        } else if (hJob) {
            CloseHandle(hJob);
        }

        if (IsValidStlCacheFile(task->cachePath)) {
            converted = true;
        } else {
            DeleteFileW(task->cachePath.c_str());
            DeleteFileW((task->cachePath + L".tmp").c_str());
            DeleteFileW((task->cachePath + L".part").c_str());
        }
    }

    if (!self->m_isUnloaded && task->reqId == self->m_previewRequestId && task->hwndNotify && IsWindow(task->hwndNotify)) {
        EnterCriticalSection(&self->m_cs);
        if (!self->m_isUnloaded && task->reqId == self->m_previewRequestId) {
            self->m_pendingModelPath = converted ? task->cachePath : L"";
            self->m_pendingDisplayName = task->displayName;
            self->m_pendingModelReqId = task->reqId;
        }
        LeaveCriticalSection(&self->m_cs);
        PostMessageW(task->hwndNotify, WM_APP_MODEL_READY, 0, 0);
    }

    self->Release();
    delete task;
    return 0;
}

void ModelPeekPreviewHandler::NavigateToViewer(const std::wstring& modelPath, const std::wstring& displayName, bool loadingOnly) {
    if (!m_webview) return;

    std::wstring viewerHtml = GetViewerHtmlPath();
    size_t sep = viewerHtml.find_last_of(L"\\/");
    if (sep != std::wstring::npos) {
        MapFolderToVirtualHost(L"viewer.modelpeek.local", viewerHtml.substr(0, sep));
    }

    std::wstring prefTheme, prefLang;
    LoadViewerPrefs(prefTheme, prefLang);

    std::wstringstream url;
    url << L"https://viewer.modelpeek.local/index.html";
    if (loadingOnly) {
        url << L"?loading=1&name=" << UrlEncodePath(displayName, false)
            << L"&theme=" << UrlEncodePath(prefTheme, false)
            << L"&lang=" << UrlEncodePath(prefLang, false);
    } else {
        std::wstring virtualModelUrl = MapFileToVirtualUrl(modelPath);
        if (virtualModelUrl.empty()) {
            url << L"?loading=0&name=" << UrlEncodePath(displayName, false)
                << L"&theme=" << UrlEncodePath(prefTheme, false)
                << L"&lang=" << UrlEncodePath(prefLang, false);
        } else {
            url << L"?file=" << UrlEncodePath(virtualModelUrl, false)
                << L"&name=" << UrlEncodePath(displayName, false)
                << L"&theme=" << UrlEncodePath(prefTheme, false)
                << L"&lang=" << UrlEncodePath(prefLang, false);
        }
    }

    m_navCompleted = false;
    LogTrace(L"Navigating to URL: " + url.str());
    m_webview->Navigate(url.str().c_str());
}

void ModelPeekPreviewHandler::DeliverModelToViewer(const std::wstring& modelPath, const std::wstring& displayName) {
    if (!m_webview) return;

    std::wstring virtualModelUrl = modelPath.empty() ? L"" : MapFileToVirtualUrl(modelPath);

    std::wstringstream json;
    if (virtualModelUrl.empty()) {
        json << L"{\"action\":\"error\",\"name\":\"" << JsonEscapeString(displayName) << L"\"}";
    } else {
        json << L"{\"action\":\"load\",\"path\":\"" << JsonEscapeString(virtualModelUrl)
             << L"\",\"name\":\"" << JsonEscapeString(displayName) << L"\"}";
    }
    m_webview->PostWebMessageAsString(json.str().c_str());
}

void ModelPeekPreviewHandler::StartPreviewLoad(uint64_t reqId, const std::wstring& filePath) {
    std::wstring displayName = GetFileNamePart(filePath);
    bool needsConversion = false;
    std::wstring targetPath = GetPreviewCachePath(filePath, needsConversion);

    EnterCriticalSection(&m_cs);
    m_pendingModelPath.clear();
    m_pendingDisplayName.clear();
    m_pendingModelReqId = 0;
    LeaveCriticalSection(&m_cs);

    if (!needsConversion) {
        NavigateToViewer(targetPath, displayName, false);
        return;
    }

    // Show immediate loading UI without blocking Explorer's STA thread
    NavigateToViewer(L"", displayName, true);

    ConversionTask* task = new ConversionTask();
    this->AddRef();
    task->self = this;
    task->reqId = reqId;
    task->srcPath = filePath;
    task->cachePath = targetPath;
    task->displayName = displayName;
    task->hwndNotify = m_hwndPreview;

    HANDLE hThread = CreateThread(NULL, 0, ConversionThreadProc, task, 0, NULL);
    if (hThread) {
        CloseHandle(hThread);
    } else {
        this->Release();
        delete task;
        DeliverModelToViewer(L"", displayName);
    }
}

void ModelPeekPreviewHandler::RemoveWebViewEventHandlers() {
    if (m_webview && m_navCompletedToken.value != 0) {
        m_webview->remove_NavigationCompleted(m_navCompletedToken);
        ZeroMemory(&m_navCompletedToken, sizeof(m_navCompletedToken));
    }
    if (m_webview && m_webMessageToken.value != 0) {
        m_webview->remove_WebMessageReceived(m_webMessageToken);
        ZeroMemory(&m_webMessageToken, sizeof(m_webMessageToken));
    }
    if (m_controller && m_accelKeyToken.value != 0) {
        m_controller->remove_AcceleratorKeyPressed(m_accelKeyToken);
        ZeroMemory(&m_accelKeyToken, sizeof(m_accelKeyToken));
    }
    if (m_controller && m_moveFocusToken.value != 0) {
        m_controller->remove_MoveFocusRequested(m_moveFocusToken);
        ZeroMemory(&m_moveFocusToken, sizeof(m_moveFocusToken));
    }
}

bool ModelPeekPreviewHandler::InitWebView2() {
    LogTrace(L"PreviewHandler::InitWebView2 starting...");
    std::wstring lowDir = GetLocalLowDir();
    std::wstring userDataFolder = lowDir + L"\\webview_data";
    CreateDirectoryW(userDataFolder.c_str(), NULL);

    SetEnvironmentVariableW(L"WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS",
        L"--disable-features=msSmartScreenProtection,msEdgePasswordManager,msDownloadsHub,CalculateNativeWinOcclusion,OptimizationHints "
        L"--disable-background-networking "
        L"--disable-component-update "
        L"--disable-sync "
        L"--disable-breakpad "
        L"--disable-gpu-watchdog "
        L"--disable-hang-monitor "
        L"--no-first-run "
        L"--enable-webgl "
        L"--ignore-gpu-blocklist");

    uint64_t reqId = m_previewRequestId;
    this->AddRef();

    auto startControllerCreation = [this, reqId](ICoreWebView2Environment* env) -> HRESULT {
        this->AddRef();
        auto onControllerCreated = [this, reqId](HRESULT res, ICoreWebView2Controller* controller) -> HRESULT {
            m_isInitializingWebView = false;
            if (FAILED(res) || !controller) {
                LogTrace(L"onControllerCreated FAILED res=" + std::to_wstring(res));
                this->Release();
                return res;
            }

            if (m_isUnloaded || reqId != m_previewRequestId || !m_hwndPreview || !IsWindow(m_hwndPreview)) {
                controller->Close();
                this->Release();
                return S_OK;
            }

            m_controller = controller;
            m_controller->AddRef();
            m_controller->get_CoreWebView2(&m_webview);

            if (m_webview) {
                std::wstring viewerHtml = GetViewerHtmlPath();
                size_t sep = viewerHtml.find_last_of(L"\\/");
                if (sep != std::wstring::npos) {
                    MapFolderToVirtualHost(L"viewer.modelpeek.local", viewerHtml.substr(0, sep));
                }
                std::wstring cacheDir = GetPreviewCacheDir();
                if (!cacheDir.empty()) {
                    MapFolderToVirtualHost(L"cache.modelpeek.local", cacheDir);
                }
            }

            RECT clientRc = {0};
            GetClientRect(m_hwndPreview, &clientRc);
            if (clientRc.right <= 0 || clientRc.bottom <= 0) {
                clientRc.right = m_rcParent.right - m_rcParent.left;
                clientRc.bottom = m_rcParent.bottom - m_rcParent.top;
            }
            if (clientRc.right <= 0) clientRc.right = 300;
            if (clientRc.bottom <= 0) clientRc.bottom = 300;
            m_controller->put_Bounds(clientRc);
            m_controller->put_IsVisible(TRUE);

            ICoreWebView2Controller2* ctrl2 = nullptr;
            if (SUCCEEDED(m_controller->QueryInterface(IID_ICoreWebView2Controller2, (void**)&ctrl2)) && ctrl2) {
                COREWEBVIEW2_COLOR darkBg = { 255, 30, 34, 43 };
                ctrl2->put_DefaultBackgroundColor(darkBg);
                ctrl2->Release();
            }

            ICoreWebView2Settings* settings = nullptr;
            if (m_webview && SUCCEEDED(m_webview->get_Settings(&settings)) && settings) {
                settings->put_IsStatusBarEnabled(FALSE);
                settings->put_AreDefaultContextMenusEnabled(FALSE);
                settings->put_AreDevToolsEnabled(FALSE);
                settings->Release();
            }

            // Fallback timer to unlock input if NavigationCompleted is delayed
            SetTimer(m_hwndPreview, TIMER_ENABLE_INPUT, 1500, NULL);

            if (m_webview) {
                auto onNavCompleted = [this](ICoreWebView2* /*sender*/, ICoreWebView2NavigationCompletedEventArgs* /*args*/) -> HRESULT {
                    if (m_isUnloaded || !m_hwndPreview || !IsWindow(m_hwndPreview)) return S_OK;
                    m_navCompleted = true;
                    // Short delay lets WebView2 settle before allowing mouse interaction without grabbing Explorer focus
                    SetTimer(m_hwndPreview, TIMER_ENABLE_INPUT, 180, NULL);

                    std::wstring pendingPath;
                    std::wstring pendingName;
                    uint64_t pendingReq = 0;
                    EnterCriticalSection(&m_cs);
                    pendingPath = m_pendingModelPath;
                    pendingName = m_pendingDisplayName;
                    pendingReq = m_pendingModelReqId;
                    LeaveCriticalSection(&m_cs);

                    if (pendingReq == m_previewRequestId && pendingReq != 0) {
                        DeliverModelToViewer(pendingPath, pendingName);
                    }
                    return S_OK;
                };
                auto* navHandler = MakeNavigationCompletedHandler(onNavCompleted);
                m_webview->add_NavigationCompleted(navHandler, &m_navCompletedToken);
                navHandler->Release();

                auto onWebMessage = [](ICoreWebView2* /*sender*/, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
                    if (!args) return S_OK;
                    LPWSTR rawMsg = nullptr;
                    if (SUCCEEDED(args->TryGetWebMessageAsString(&rawMsg)) && rawMsg) {
                        std::wstring msg(rawMsg);
                        CoTaskMemFree(rawMsg);
                        if (msg.rfind(L"prefs:", 0) == 0) {
                            std::wstring rest = msg.substr(6);
                            size_t sepPos = rest.find(L':');
                            if (sepPos != std::wstring::npos) {
                                std::wstring theme = rest.substr(0, sepPos);
                                std::wstring lang = rest.substr(sepPos + 1);
                                SaveViewerPrefs(theme, lang);
                            }
                        }
                    }
                    return S_OK;
                };
                auto* msgHandler = MakeWebMessageReceivedHandler(onWebMessage);
                m_webview->add_WebMessageReceived(msgHandler, &m_webMessageToken);
                msgHandler->Release();
            }

            // Forward Explorer-level accelerator keys when preview pane does have focus
            auto onAccelKey = [this](ICoreWebView2Controller* /*sender*/, ICoreWebView2AcceleratorKeyPressedEventArgs* args) -> HRESULT {
                if (!args || !m_pFrame) return S_OK;
                COREWEBVIEW2_KEY_EVENT_KIND kind = COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN;
                if (FAILED(args->get_KeyEventKind(&kind))) return S_OK;
                if (kind != COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN && kind != COREWEBVIEW2_KEY_EVENT_KIND_SYSTEM_KEY_DOWN) {
                    return S_OK;
                }
                UINT vk = 0;
                if (FAILED(args->get_VirtualKey(&vk))) return S_OK;
                bool altDown = (GetKeyState(VK_MENU) & 0x8000) != 0;
                if (vk == VK_TAB || vk == VK_F6 || vk == VK_ESCAPE || vk == VK_F5 || (altDown && vk == 'P')) {
                    INT lParam = 0;
                    args->get_KeyEventLParam(&lParam);
                    MSG msg = {};
                    msg.hwnd = m_hwndPreview;
                    msg.message = (kind == COREWEBVIEW2_KEY_EVENT_KIND_SYSTEM_KEY_DOWN) ? WM_SYSKEYDOWN : WM_KEYDOWN;
                    msg.wParam = vk;
                    msg.lParam = (LPARAM)lParam;
                    if (m_pFrame->TranslateAccelerator(&msg) == S_OK) {
                        args->put_Handled(TRUE);
                    }
                }
                return S_OK;
            };
            auto* accelHandler = MakeAcceleratorKeyPressedHandler(onAccelKey);
            m_controller->add_AcceleratorKeyPressed(accelHandler, &m_accelKeyToken);
            accelHandler->Release();

            // Handle Tab / Shift+Tab focus traversal back to Explorer
            auto onMoveFocus = [this](ICoreWebView2Controller* /*sender*/, ICoreWebView2MoveFocusRequestedEventArgs* args) -> HRESULT {
                if (!args || !m_pFrame) return S_OK;
                COREWEBVIEW2_MOVE_FOCUS_REASON reason = COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC;
                if (SUCCEEDED(args->get_Reason(&reason)) &&
                    (reason == COREWEBVIEW2_MOVE_FOCUS_REASON_NEXT || reason == COREWEBVIEW2_MOVE_FOCUS_REASON_PREVIOUS)) {
                    MSG msg = {};
                    msg.hwnd = m_hwndPreview;
                    msg.message = WM_KEYDOWN;
                    msg.wParam = VK_TAB;
                    m_pFrame->TranslateAccelerator(&msg);
                    args->put_Handled(TRUE);
                }
                return S_OK;
            };
            auto* moveFocusHandler = MakeMoveFocusRequestedHandler(onMoveFocus);
            m_controller->add_MoveFocusRequested(moveFocusHandler, &m_moveFocusToken);
            moveFocusHandler->Release();

            StartPreviewLoad(reqId, m_filePath);
            this->Release();
            return S_OK;
        };

        auto* ctrlHandler = MakeControllerHandler(onControllerCreated);
        HRESULT hrCtrl = env->CreateCoreWebView2Controller(m_hwndPreview, ctrlHandler);
        ctrlHandler->Release();
        if (FAILED(hrCtrl)) {
            m_isInitializingWebView = false;
            this->Release();
        }
        return hrCtrl;
    };

    // Fast path: reuse warm process-wide WebView2 environment
    if (s_sharedEnv) {
        HRESULT hrWarm = startControllerCreation(s_sharedEnv);
        if (SUCCEEDED(hrWarm)) {
            this->Release();
            return true;
        }
        s_sharedEnv->Release();
        s_sharedEnv = nullptr;
    }

    auto onEnvCreated = [this, reqId, startControllerCreation](HRESULT result, ICoreWebView2Environment* env) -> HRESULT {
        if (FAILED(result) || !env) {
            m_isInitializingWebView = false;
            LogTrace(L"onEnvCreated FAILED hr=" + std::to_wstring(result));
            this->Release();
            return result;
        }

        if (!s_sharedEnv) {
            s_sharedEnv = env;
            s_sharedEnv->AddRef();
        }

        if (m_isUnloaded || reqId != m_previewRequestId || !m_hwndPreview || !IsWindow(m_hwndPreview)) {
            m_isInitializingWebView = false;
            this->Release();
            return S_OK;
        }

        HRESULT hrCtrl = startControllerCreation(env);
        this->Release();
        return hrCtrl;
    };

    auto* envHandler = MakeEnvHandler(onEnvCreated);
    HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(
        nullptr, userDataFolder.c_str(), nullptr,
        envHandler
    );
    envHandler->Release();
    if (FAILED(hr)) {
        m_isInitializingWebView = false;
        this->Release();
        return false;
    }
    return true;
}

STDMETHODIMP ModelPeekPreviewHandler::DoPreview() {
    LogTrace(L"PreviewHandler::DoPreview called. m_filePath=" + m_filePath);
    if (m_filePath.empty() || !IsSupportedPreviewExt(m_filePath)) {
        return E_FAIL;
    }

    if (!m_hwndParent || !IsWindow(m_hwndParent)) {
        m_hwndParent = ResolveValidParent(m_hwndParent, m_punkSite, &m_rcParent);
    }
    if (!m_hwndParent || !IsWindow(m_hwndParent)) {
        return E_UNEXPECTED;
    }

    if (!m_hwndPreview) {
        if (!CreateChildWindow()) {
            return E_FAIL;
        }
    }

    m_isUnloaded = false;
    uint64_t reqId = ++m_previewRequestId;
    CancelActiveWorker();

    if (m_webview) {
        // Shield Explorer focus briefly across navigation
        EnableWindow(m_hwndPreview, FALSE);
        SetTimer(m_hwndPreview, TIMER_ENABLE_INPUT, 1500, NULL);
        StartPreviewLoad(reqId, m_filePath);
        return S_OK;
    }

    if (!m_isInitializingWebView) {
        m_isInitializingWebView = true;
        if (!InitWebView2()) {
            m_isInitializingWebView = false;
            return E_FAIL;
        }
    }
    return S_OK;
}

STDMETHODIMP ModelPeekPreviewHandler::Unload() {
    LogTrace(L"PreviewHandler::Unload called");
    ++m_previewRequestId;
    m_isUnloaded = true;
    m_isInitializingWebView = false;
    m_navCompleted = false;

    CancelActiveWorker();

    EnterCriticalSection(&m_cs);
    m_pendingModelPath.clear();
    m_pendingDisplayName.clear();
    m_pendingModelReqId = 0;
    LeaveCriticalSection(&m_cs);

    RemoveWebViewEventHandlers();

    if (m_controller) {
        m_controller->Close();
        m_controller->Release();
        m_controller = nullptr;
    }
    if (m_webview) {
        m_webview->Release();
        m_webview = nullptr;
    }

    if (m_hwndPreview) {
        KillTimer(m_hwndPreview, TIMER_ENABLE_INPUT);
        DestroyWindow(m_hwndPreview);
        m_hwndPreview = NULL;
    }
    m_hwndParent = NULL;
    ZeroMemory(&m_rcParent, sizeof(m_rcParent));
    return S_OK;
}

STDMETHODIMP ModelPeekPreviewHandler::SetFocus() {
    if (m_hwndPreview && IsWindow(m_hwndPreview)) {
        KillTimer(m_hwndPreview, TIMER_ENABLE_INPUT);
        EnableWindow(m_hwndPreview, TRUE);
    }
    if (m_controller) {
        m_controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
    } else if (m_hwndPreview) {
        ::SetFocus(m_hwndPreview);
    }
    return S_OK;
}

STDMETHODIMP ModelPeekPreviewHandler::QueryFocus(HWND *phwnd) {
    if (!phwnd) return E_POINTER;
    *phwnd = ::GetFocus();
    return S_OK;
}

STDMETHODIMP ModelPeekPreviewHandler::TranslateAccelerator(MSG *pmsg) {
    if (!pmsg) return E_POINTER;
    if (m_pFrame) {
        return m_pFrame->TranslateAccelerator(pmsg);
    }
    return S_FALSE;
}

STDMETHODIMP ModelPeekPreviewHandler::GetWindow(HWND *phwnd) {
    if (!phwnd) return E_POINTER;
    *phwnd = m_hwndPreview;
    return S_OK;
}

STDMETHODIMP ModelPeekPreviewHandler::ContextSensitiveHelp(BOOL /*fEnterMode*/) {
    return E_NOTIMPL;
}

STDMETHODIMP ModelPeekPreviewHandler::SetBackgroundColor(COLORREF /*color*/) {
    return S_OK;
}

STDMETHODIMP ModelPeekPreviewHandler::SetFont(const LOGFONTW* /*plf*/) {
    return S_OK;
}

STDMETHODIMP ModelPeekPreviewHandler::SetTextColor(COLORREF /*color*/) {
    return S_OK;
}
