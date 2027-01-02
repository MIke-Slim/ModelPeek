#pragma once
#include <windows.h>
#include <unknwn.h>
#include "webview2/WebView2.h"

template <typename F>
class CoreWebView2EnvironmentCompletedHandler : public ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler {
    F m_func;
    long m_ref;
public:
    CoreWebView2EnvironmentCompletedHandler(F f) : m_func(f), m_ref(1) {}
    virtual ~CoreWebView2EnvironmentCompletedHandler() = default;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == IID_IUnknown || riid == IID_ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler) {
            *ppv = this;
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&m_ref); }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG c = InterlockedDecrement(&m_ref);
        if (c == 0) delete this;
        return c;
    }
    HRESULT STDMETHODCALLTYPE Invoke(HRESULT res, ICoreWebView2Environment* env) override {
        return m_func(res, env);
    }
};

template <typename F>
class CoreWebView2ControllerCompletedHandler : public ICoreWebView2CreateCoreWebView2ControllerCompletedHandler {
    F m_func;
    long m_ref;
public:
    CoreWebView2ControllerCompletedHandler(F f) : m_func(f), m_ref(1) {}
    virtual ~CoreWebView2ControllerCompletedHandler() = default;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == IID_IUnknown || riid == IID_ICoreWebView2CreateCoreWebView2ControllerCompletedHandler) {
            *ppv = this;
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&m_ref); }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG c = InterlockedDecrement(&m_ref);
        if (c == 0) delete this;
        return c;
    }
    HRESULT STDMETHODCALLTYPE Invoke(HRESULT res, ICoreWebView2Controller* controller) override {
        return m_func(res, controller);
    }
};

template <typename F>
class CoreWebView2NavigationCompletedHandler : public ICoreWebView2NavigationCompletedEventHandler {
    F m_func;
    long m_ref;
public:
    CoreWebView2NavigationCompletedHandler(F f) : m_func(f), m_ref(1) {}
    virtual ~CoreWebView2NavigationCompletedHandler() = default;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == IID_IUnknown || riid == IID_ICoreWebView2NavigationCompletedEventHandler) {
            *ppv = this;
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&m_ref); }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG c = InterlockedDecrement(&m_ref);
        if (c == 0) delete this;
        return c;
    }
    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2* sender, ICoreWebView2NavigationCompletedEventArgs* args) override {
        return m_func(sender, args);
    }
};

template <typename F>
class CoreWebView2AcceleratorKeyPressedHandler : public ICoreWebView2AcceleratorKeyPressedEventHandler {
    F m_func;
    long m_ref;
public:
    CoreWebView2AcceleratorKeyPressedHandler(F f) : m_func(f), m_ref(1) {}
    virtual ~CoreWebView2AcceleratorKeyPressedHandler() = default;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == IID_IUnknown || riid == IID_ICoreWebView2AcceleratorKeyPressedEventHandler) {
            *ppv = this;
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&m_ref); }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG c = InterlockedDecrement(&m_ref);
        if (c == 0) delete this;
        return c;
    }
    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2Controller* sender, ICoreWebView2AcceleratorKeyPressedEventArgs* args) override {
        return m_func(sender, args);
    }
};

template <typename F>
class CoreWebView2MoveFocusRequestedHandler : public ICoreWebView2MoveFocusRequestedEventHandler {
    F m_func;
    long m_ref;
public:
    CoreWebView2MoveFocusRequestedHandler(F f) : m_func(f), m_ref(1) {}
    virtual ~CoreWebView2MoveFocusRequestedHandler() = default;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == IID_IUnknown || riid == IID_ICoreWebView2MoveFocusRequestedEventHandler) {
            *ppv = this;
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&m_ref); }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG c = InterlockedDecrement(&m_ref);
        if (c == 0) delete this;
        return c;
    }
    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2Controller* sender, ICoreWebView2MoveFocusRequestedEventArgs* args) override {
        return m_func(sender, args);
    }
};

template <typename F>
CoreWebView2EnvironmentCompletedHandler<F>* MakeEnvHandler(F f) {
    return new CoreWebView2EnvironmentCompletedHandler<F>(f);
}

template <typename F>
CoreWebView2ControllerCompletedHandler<F>* MakeControllerHandler(F f) {
    return new CoreWebView2ControllerCompletedHandler<F>(f);
}

template <typename F>
CoreWebView2NavigationCompletedHandler<F>* MakeNavigationCompletedHandler(F f) {
    return new CoreWebView2NavigationCompletedHandler<F>(f);
}

template <typename F>
CoreWebView2AcceleratorKeyPressedHandler<F>* MakeAcceleratorKeyPressedHandler(F f) {
    return new CoreWebView2AcceleratorKeyPressedHandler<F>(f);
}

template <typename F>
class CoreWebView2WebMessageReceivedHandler : public ICoreWebView2WebMessageReceivedEventHandler {
    F m_func;
    long m_ref;
public:
    CoreWebView2WebMessageReceivedHandler(F f) : m_func(f), m_ref(1) {}
    virtual ~CoreWebView2WebMessageReceivedHandler() = default;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == IID_IUnknown || riid == IID_ICoreWebView2WebMessageReceivedEventHandler) {
            *ppv = this;
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&m_ref); }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG c = InterlockedDecrement(&m_ref);
        if (c == 0) delete this;
        return c;
    }
    HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2* sender, ICoreWebView2WebMessageReceivedEventArgs* args) override {
        return m_func(sender, args);
    }
};

template <typename F>
CoreWebView2MoveFocusRequestedHandler<F>* MakeMoveFocusRequestedHandler(F f) {
    return new CoreWebView2MoveFocusRequestedHandler<F>(f);
}

template <typename F>
CoreWebView2WebMessageReceivedHandler<F>* MakeWebMessageReceivedHandler(F f) {
    return new CoreWebView2WebMessageReceivedHandler<F>(f);
}
