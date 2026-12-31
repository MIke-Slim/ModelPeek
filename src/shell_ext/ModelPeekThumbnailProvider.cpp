#include "ModelPeekThumbnailProvider.h"
#include "Guids.h"
#include "Logger.h"
#include <shlwapi.h>
#include <shlobj.h>
#include <sstream>
#include <iomanip>
#include <vector>
#include <cwctype>

extern HINSTANCE g_hInst;
extern long g_serverLocks;

static const uint64_t MIN_VALID_BMP_BYTES = 54ULL;

static std::wstring ExtractLowerExt(const std::wstring& pathOrName) {
    size_t dot = pathOrName.find_last_of(L'.');
    if (dot == std::wstring::npos) return L"";
    std::wstring ext = pathOrName.substr(dot);
    for (auto& c : ext) c = (WCHAR)towlower(c);
    return ext;
}

static bool IsValidBmpCacheFile(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA fad = {0};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad)) {
        return false;
    }
    if (fad.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
        return false;
    }
    uint64_t sz = ((uint64_t)fad.nFileSizeHigh << 32) | fad.nFileSizeLow;
    return sz >= MIN_VALID_BMP_BYTES;
}

static std::wstring DumpStreamToTemp(IStream* pStream, const std::wstring& ext) {
    std::wstring safeExt = ext.empty() ? L".stl" : ext;
    WCHAR tempPath[MAX_PATH];
    if (!GetTempPathW(MAX_PATH, tempPath)) return L"";
    WCHAR tempFile[MAX_PATH];
    if (!GetTempFileNameW(tempPath, L"mpk", 0, tempFile)) return L"";
    std::wstring finalTemp = std::wstring(tempFile) + safeExt;
    MoveFileW(tempFile, finalTemp.c_str());

    FILE* f = _wfopen(finalTemp.c_str(), L"wb");
    if (!f) {
        DeleteFileW(finalTemp.c_str());
        return L"";
    }

    LARGE_INTEGER liZero = {0};
    pStream->Seek(liZero, STREAM_SEEK_SET, NULL);

    char buf[32768];
    ULONG bytesRead = 0;
    while (SUCCEEDED(pStream->Read(buf, sizeof(buf), &bytesRead)) && bytesRead > 0) {
        fwrite(buf, 1, bytesRead, f);
    }
    fflush(f);
    fclose(f);
    return finalTemp;
}

bool ModelPeekThumbnailProvider::IsSupportedThumbExt(const std::wstring& pathOrName) {
    std::wstring ext = ExtractLowerExt(pathOrName);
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

ModelPeekThumbnailProvider::ModelPeekThumbnailProvider()
    : m_refCount(1),
      m_pStream(nullptr),
      m_streamHash(0),
      m_hasStreamHash(false),
      m_isTempFile(false) {
    LogTrace(L"ModelPeekThumbnailProvider created");
    InterlockedIncrement(&g_serverLocks);
}

ModelPeekThumbnailProvider::~ModelPeekThumbnailProvider() {
    if (m_pStream) {
        m_pStream->Release();
        m_pStream = nullptr;
    }
    if (m_isTempFile && !m_filePath.empty()) {
        DeleteFileW(m_filePath.c_str());
    }
    LogTrace(L"ModelPeekThumbnailProvider destroyed");
    InterlockedDecrement(&g_serverLocks);
}

STDMETHODIMP ModelPeekThumbnailProvider::QueryInterface(REFIID riid, void **ppv) {
    if (!ppv) return E_POINTER;
    if (riid == IID_IUnknown || riid == __uuidof(IThumbnailProvider)) {
        *ppv = static_cast<IThumbnailProvider*>(this);
    } else if (riid == __uuidof(IInitializeWithFile)) {
        *ppv = static_cast<IInitializeWithFile*>(this);
    } else if (riid == __uuidof(IInitializeWithItem)) {
        *ppv = static_cast<IInitializeWithItem*>(this);
    } else if (riid == __uuidof(IInitializeWithStream)) {
        *ppv = static_cast<IInitializeWithStream*>(this);
    } else {
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    AddRef();
    return S_OK;
}

STDMETHODIMP_(ULONG) ModelPeekThumbnailProvider::AddRef() {
    return InterlockedIncrement(&m_refCount);
}

STDMETHODIMP_(ULONG) ModelPeekThumbnailProvider::Release() {
    ULONG count = InterlockedDecrement(&m_refCount);
    if (count == 0) delete this;
    return count;
}

STDMETHODIMP ModelPeekThumbnailProvider::Initialize(LPCWSTR pszFilePath, DWORD /*grfMode*/) {
    LogTrace(std::wstring(L"ThumbnailProvider::Initialize(File): ") + (pszFilePath ? pszFilePath : L"null"));
    if (!pszFilePath || !IsSupportedThumbExt(pszFilePath)) return E_FAIL;
    m_filePath = pszFilePath;
    m_isTempFile = false;
    m_hasStreamHash = false;
    return S_OK;
}

STDMETHODIMP ModelPeekThumbnailProvider::Initialize(IShellItem *psi, DWORD /*grfMode*/) {
    LogTrace(L"ThumbnailProvider::Initialize(IShellItem*)");
    if (!psi) return E_INVALIDARG;
    LPWSTR pszPath = nullptr;
    HRESULT hr = psi->GetDisplayName(SIGDN_FILESYSPATH, &pszPath);
    if (SUCCEEDED(hr) && pszPath) {
        std::wstring path = pszPath;
        CoTaskMemFree(pszPath);
        if (!IsSupportedThumbExt(path)) return E_FAIL;
        m_filePath = std::move(path);
        m_isTempFile = false;
        m_hasStreamHash = false;
        LogTrace(std::wstring(L"ThumbnailProvider::Initialize(IShellItem) resolved path: ") + m_filePath);
        return S_OK;
    }
    return FAILED(hr) ? hr : E_FAIL;
}

STDMETHODIMP ModelPeekThumbnailProvider::Initialize(IStream *pStream, DWORD /*grfMode*/) {
    LogTrace(L"ThumbnailProvider::Initialize(IStream*)");
    if (!pStream) return E_INVALIDARG;

    if (m_pStream) {
        m_pStream->Release();
        m_pStream = nullptr;
    }
    if (m_isTempFile && !m_filePath.empty()) {
        DeleteFileW(m_filePath.c_str());
    }
    m_filePath.clear();
    m_isTempFile = false;
    m_hasStreamHash = false;
    m_streamExt.clear();

    STATSTG stat = {0};
    if (FAILED(pStream->Stat(&stat, STATFLAG_DEFAULT)) || !stat.pwcsName) {
        if (stat.pwcsName) CoTaskMemFree(stat.pwcsName);
        return E_FAIL;
    }

    std::wstring name = stat.pwcsName;
    CoTaskMemFree(stat.pwcsName);

    // Immediately reject unsupported extensions without reading a single byte
    if (!IsSupportedThumbExt(name)) {
        return E_FAIL;
    }

    if (PathFileExistsW(name.c_str())) {
        m_filePath = std::move(name);
        return S_OK;
    }

    // Compute deterministic cache hash from metadata + first 16 KB (do NOT dump to temp yet!)
    uint64_t hash = 14695981039346656037ULL;
    for (WCHAR c : name) {
        hash ^= (uint64_t)(towlower(c));
        hash *= 1099511628211ULL;
    }
    uint64_t sizeVal = (uint64_t)stat.cbSize.QuadPart;
    uint64_t mtimeVal = ((uint64_t)stat.mtime.dwHighDateTime << 32) | stat.mtime.dwLowDateTime;
    hash ^= sizeVal;   hash *= 1099511628211ULL;
    hash ^= mtimeVal;  hash *= 1099511628211ULL;

    LARGE_INTEGER liZero = {0};
    pStream->Seek(liZero, STREAM_SEEK_SET, NULL);
    unsigned char prefix[16384];
    ULONG bytesRead = 0;
    if (SUCCEEDED(pStream->Read(prefix, sizeof(prefix), &bytesRead)) && bytesRead > 0) {
        for (ULONG i = 0; i < bytesRead; ++i) {
            hash ^= (uint64_t)prefix[i];
            hash *= 1099511628211ULL;
        }
    }
    pStream->Seek(liZero, STREAM_SEEK_SET, NULL);

    m_streamHash = hash;
    m_hasStreamHash = true;
    m_streamExt = ExtractLowerExt(name);
    m_pStream = pStream;
    m_pStream->AddRef();
    return S_OK;
}

std::wstring ModelPeekThumbnailProvider::GetCacheDirectory() {
    static const std::wstring s_cacheDir = []() -> std::wstring {
        WCHAR appData[MAX_PATH] = {0};
        if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, appData))) {
            std::wstring base = std::wstring(appData) + L"\\ModelPeek";
            std::wstring cache = base + L"\\cache";
            std::wstring thumbs = cache + L"\\thumbnails";
            CreateDirectoryW(base.c_str(), NULL);
            CreateDirectoryW(cache.c_str(), NULL);
            CreateDirectoryW(thumbs.c_str(), NULL);
            return thumbs;
        }
        return L"";
    }();
    return s_cacheDir;
}

std::wstring ModelPeekThumbnailProvider::GetThumbnailCachePath(const std::wstring& filePath, UINT cx) {
    std::wstring dir = GetCacheDirectory();
    if (dir.empty()) return L"";

    uint64_t hash = 0;
    if (m_hasStreamHash) {
        hash = m_streamHash;
    } else {
        WIN32_FILE_ATTRIBUTE_DATA attr = {0};
        uint64_t lastWrite = 0;
        uint64_t fileSize = 0;
        if (GetFileAttributesExW(filePath.c_str(), GetFileExInfoStandard, &attr)) {
            lastWrite = ((uint64_t)attr.ftLastWriteTime.dwHighDateTime << 32) | attr.ftLastWriteTime.dwLowDateTime;
            fileSize = ((uint64_t)attr.nFileSizeHigh << 32) | attr.nFileSizeLow;
        }

        hash = 14695981039346656037ULL;
        for (WCHAR c : filePath) {
            hash ^= (uint64_t)(towlower(c));
            hash *= 1099511628211ULL;
        }
        hash ^= lastWrite;
        hash *= 1099511628211ULL;
        hash ^= fileSize;
        hash *= 1099511628211ULL;
    }

    std::wstringstream ss;
    ss << dir << L"\\" << std::hex << hash << L"_" << std::dec << cx << L".bmp";
    return ss.str();
}

bool ModelPeekThumbnailProvider::GenerateThumbnail(const std::wstring& filePath, const std::wstring& outBmpPath, UINT cx) {
    // 1. Try Named Pipe IPC if daemon worker is running (fast path, <1ms)
    LPCWSTR pipeName = L"\\\\.\\pipe\\ModelPeekWorkerPipe";
    if (WaitNamedPipeW(pipeName, 20)) {
        HANDLE hPipe = CreateFileW(pipeName, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
        if (hPipe != INVALID_HANDLE_VALUE) {
            std::wstringstream req;
            req << L"thumbnail\t" << filePath << L"\t" << outBmpPath << L"\t" << cx;
            std::wstring reqStr = req.str();
            DWORD written = 0;
            if (WriteFile(hPipe, reqStr.c_str(), (DWORD)(reqStr.length() * sizeof(WCHAR)), &written, NULL)) {
                WCHAR resp[128] = {0};
                DWORD read = 0;
                ReadFile(hPipe, resp, sizeof(resp) - sizeof(WCHAR), &read, NULL);
            }
            CloseHandle(hPipe);
            if (IsValidBmpCacheFile(outBmpPath)) {
                LogTrace(L"ThumbnailProvider: Generated via Daemon Named Pipe IPC successfully!");
                return true;
            }
            DeleteFileW(outBmpPath.c_str());
        }
    }

    // 2. Direct Process spawn inside a Job Object so Python child tree is killed on timeout
    WCHAR modulePath[MAX_PATH];
    GetModuleFileNameW(g_hInst, modulePath, MAX_PATH);
    PathRemoveFileSpecW(modulePath);

    std::wstring workerExe = std::wstring(modulePath) + L"\\ModelPeekWorker.exe";

    std::wstringstream cmd;
    cmd << L"\"" << workerExe << L"\" thumbnail \"" << filePath << L"\" \"" << outBmpPath << L"\" " << cx;

    STARTUPINFOW si = { sizeof(si) };
    PROCESS_INFORMATION pi = {0};
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;

    std::wstring cmdStr = cmd.str();
    LogTrace(std::wstring(L"ThumbnailProvider executing worker: ") + cmdStr);
    std::vector<WCHAR> cmdLine(cmdStr.begin(), cmdStr.end());
    cmdLine.push_back(L'\0');

    HANDLE hJob = CreateJobObjectW(NULL, NULL);
    if (hJob) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION jeli = {};
        jeli.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(hJob, JobObjectExtendedLimitInformation, &jeli, sizeof(jeli));
    }

    if (CreateProcessW(NULL, cmdLine.data(), NULL, NULL, FALSE, CREATE_NO_WINDOW | CREATE_SUSPENDED, NULL, NULL, &si, &pi)) {
        if (hJob) {
            AssignProcessToJobObject(hJob, pi.hProcess);
        }
        ResumeThread(pi.hThread);
        CloseHandle(pi.hThread);

        DWORD waitRes = WaitForSingleObject(pi.hProcess, 12000);
        if (waitRes == WAIT_TIMEOUT) {
            TerminateProcess(pi.hProcess, 1);
            if (hJob) TerminateJobObject(hJob, 1);
            DeleteFileW(outBmpPath.c_str());
            DeleteFileW((outBmpPath + L".tmp").c_str());
            DeleteFileW((outBmpPath + L".tmp.stl").c_str());
            DeleteFileW((outBmpPath + L".tmp.stl.part").c_str());
        }
        CloseHandle(pi.hProcess);
    }
    if (hJob) {
        CloseHandle(hJob);
    }

    bool valid = IsValidBmpCacheFile(outBmpPath);
    if (!valid) {
        DeleteFileW(outBmpPath.c_str());
        DeleteFileW((outBmpPath + L".tmp.stl").c_str());
        DeleteFileW((outBmpPath + L".tmp.stl.part").c_str());
    }
    LogTrace(std::wstring(L"Thumbnail generated result: ") + (valid ? L"SUCCESS" : L"FAILED"));
    return valid;
}

STDMETHODIMP ModelPeekThumbnailProvider::GetThumbnail(UINT cx, HBITMAP *phbmp, WTS_ALPHATYPE *pdwAlpha) {
    if (!phbmp || !pdwAlpha) return E_POINTER;
    if (m_filePath.empty() && !m_pStream) {
        return E_UNEXPECTED;
    }

    // Cap thumbnail rasterization to 256x256 (avoids 26 MB HiDPI BMP bloat and 40x CPU cost)
    UINT renderCx = (cx > 256) ? 256 : (cx < 64 ? 64 : cx);

    std::wstring cachePath = GetThumbnailCachePath(m_filePath, renderCx);
    if (cachePath.empty()) return E_FAIL;

    if (PathFileExistsW(cachePath.c_str()) && !IsValidBmpCacheFile(cachePath)) {
        DeleteFileW(cachePath.c_str());
    }

    if (!PathFileExistsW(cachePath.c_str())) {
        // Lazily dump stream ONLY on cache miss
        if (m_filePath.empty() && m_pStream) {
            m_filePath = DumpStreamToTemp(m_pStream, m_streamExt);
            m_isTempFile = !m_filePath.empty();
            m_pStream->Release();
            m_pStream = nullptr;
            if (m_filePath.empty()) return E_FAIL;
        }

        bool ok = GenerateThumbnail(m_filePath, cachePath, renderCx);

        // Immediately delete temporary stream file after generation
        if (m_isTempFile && !m_filePath.empty()) {
            DeleteFileW(m_filePath.c_str());
            m_filePath.clear();
            m_isTempFile = false;
        }

        if (!ok) {
            return E_FAIL;
        }
    }

    HBITMAP hBmp = (HBITMAP)LoadImageW(NULL, cachePath.c_str(), IMAGE_BITMAP, 0, 0, LR_LOADFROMFILE | LR_CREATEDIBSECTION);
    if (!hBmp) {
        DeleteFileW(cachePath.c_str());
        return E_FAIL;
    }

    *phbmp = hBmp;
    *pdwAlpha = WTSAT_RGB;
    return S_OK;
}
