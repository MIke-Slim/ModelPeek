#pragma once
#include <windows.h>
#include <shobjidl.h>
#include <ocidl.h>
#include <string>
#include <cstdint>
#include <atomic>
#include "webview2/WebView2.h"

class ModelPeekPreviewHandler : public IPreviewHandler,
                                public IInitializeWithFile,
                                public IInitializeWithItem,
                                public IObjectWithSite,
                                public IOleWindow,
                                public IPreviewHandlerVisuals {
public:
    ModelPeekPreviewHandler();
    virtual ~ModelPeekPreviewHandler();

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void **ppv) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;

    // IInitializeWithFile
    STDMETHODIMP Initialize(LPCWSTR pszFilePath, DWORD grfMode) override;

    // IInitializeWithItem
    STDMETHODIMP Initialize(IShellItem *psi, DWORD grfMode) override;

    // IObjectWithSite
    STDMETHODIMP SetSite(IUnknown *pUnkSite) override;
    STDMETHODIMP GetSite(REFIID riid, void **ppvSite) override;

    // IPreviewHandler
    STDMETHODIMP SetWindow(HWND hwnd, const RECT *prc) override;
    STDMETHODIMP SetRect(const RECT *prc) override;
    STDMETHODIMP DoPreview() override;
    STDMETHODIMP Unload() override;
    STDMETHODIMP SetFocus() override;
    STDMETHODIMP QueryFocus(HWND *phwnd) override;
    STDMETHODIMP TranslateAccelerator(MSG *pmsg) override;

    // IOleWindow
    STDMETHODIMP GetWindow(HWND *phwnd) override;
    STDMETHODIMP ContextSensitiveHelp(BOOL fEnterMode) override;

    // IPreviewHandlerVisuals
    STDMETHODIMP SetBackgroundColor(COLORREF color) override;
    STDMETHODIMP SetFont(const LOGFONTW *plf) override;
    STDMETHODIMP SetTextColor(COLORREF color) override;

private:
    long m_refCount;
    std::wstring m_filePath;
    HWND m_hwndParent;
    RECT m_rcParent;
    HWND m_hwndPreview;
    IUnknown* m_punkSite;
    IPreviewHandlerFrame* m_pFrame;

    ICoreWebView2Controller* m_controller;
    ICoreWebView2* m_webview;
    std::atomic<uint64_t> m_previewRequestId;
    std::atomic<bool> m_isUnloaded;
    bool m_isInitializingWebView;
    bool m_navCompleted;
    EventRegistrationToken m_navCompletedToken;
    EventRegistrationToken m_accelKeyToken;
    EventRegistrationToken m_moveFocusToken;
    EventRegistrationToken m_webMessageToken;

    CRITICAL_SECTION m_cs;
    std::wstring m_pendingModelPath;
    std::wstring m_pendingDisplayName;
    uint64_t m_pendingModelReqId;
    HANDLE m_hActiveWorkerJob;
    HANDLE m_hActiveWorkerProc;

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    static DWORD WINAPI ConversionThreadProc(LPVOID lpParam);
    static bool IsSupportedPreviewExt(const std::wstring& filePath);
    static std::wstring GetFileNamePart(const std::wstring& filePath);
    static std::wstring UrlEncodePath(const std::wstring& input, bool normalizeSlashes);
    static std::wstring JsonEscapeString(const std::wstring& input);

    bool CreateChildWindow();
    bool InitWebView2();
    bool MapFolderToVirtualHost(LPCWSTR hostName, const std::wstring& folderPath);
    std::wstring MapFileToVirtualUrl(const std::wstring& filePath);
    std::wstring GetViewerHtmlPath();
    std::wstring GetPreviewCacheDir();
    std::wstring GetPreviewCachePath(const std::wstring& filePath, bool& outNeedsConversion);
    void StartPreviewLoad(uint64_t reqId, const std::wstring& filePath);
    void NavigateToViewer(const std::wstring& modelPath, const std::wstring& displayName, bool loadingOnly);
    void DeliverModelToViewer(const std::wstring& modelPath, const std::wstring& displayName);
    void CancelActiveWorker();
    void RemoveWebViewEventHandlers();
    HWND ResolveValidParent(HWND candidateHwnd, IUnknown* pSite, RECT* outRc);
};
