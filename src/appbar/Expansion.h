#pragma once
#include <windows.h>
#include <commctrl.h>
#include <uiautomation.h>
#include <wrl.h>
#include <atomic>

namespace controls {
// Each button is replaced on rebuild. A provider held by an accessibility
// client must never dispatch a stale action to a reused HWND.
class Expansion final
    : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,
                                          IRawElementProviderSimple, IExpandCollapseProvider,
                                          IInvokeProvider> {
    static constexpr UINT action = WM_APP + 356;
    inline static std::atomic<WPARAM> serial{};
    const WPARAM ticket = ++serial;
    std::atomic<HWND> window;
    std::atomic<bool> detached{false};
    const bool open;
    HRESULT request(bool desired) {
        auto h = window.load();
        if (detached.load() || !h)
            return UIA_E_ELEMENTNOTAVAILABLE;
        if (desired == open)
            return S_OK;
        return PostMessageW(h, action, ticket, 0) ? S_OK : E_FAIL;
    }
    static LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR data) {
        auto self = reinterpret_cast<Expansion *>(data);
        if (msg == WM_GETOBJECT && LONG(l) == UiaRootObjectId)
            return UiaReturnRawElementProvider(h, w, l, self);
        if (msg == action) {
            if (w == self->ticket)
                SendMessageW(h, BM_CLICK, 0, 0);
            return 0;
        }
        if (msg == WM_NCDESTROY) {
            RemoveWindowSubclass(h, proc, id);
            self->detached = true;
            if (auto fn = disconnect)
                fn(static_cast<IRawElementProviderSimple *>(self));
            self->window = nullptr;
            self->Release();
        }
        return DefSubclassProc(h, msg, w, l);
    }

  public:
    using DisconnectFn = HRESULT(WINAPI *)(IRawElementProviderSimple *);
    inline static DisconnectFn disconnect = &UiaDisconnectProvider;
    Expansion(HWND h, bool state) : window(h), open(state) {}
    static void attach(HWND h, bool state) {
        auto provider = Microsoft::WRL::Make<Expansion>(h, state);
        if (provider && SetWindowSubclass(h, proc, 1, DWORD_PTR(provider.Get())))
            provider.Detach();
    }
    static Expansion *attached(HWND h) {
        DWORD_PTR data{};
        return GetWindowSubclass(h, proc, 1, &data) ? reinterpret_cast<Expansion *>(data) : nullptr;
    }
    HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions *out) override {
        if (!out)
            return E_POINTER;
        *out = ProviderOptions_ServerSideProvider;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(IRawElementProviderSimple **out) override {
        auto h = window.load();
        if (!out)
            return E_POINTER;
        *out = nullptr;
        return h ? UiaHostProviderFromHwnd(h, out) : UIA_E_ELEMENTNOTAVAILABLE;
    }
    HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID id, IUnknown **out) override {
        if (!out)
            return E_POINTER;
        *out = nullptr;
        if (detached.load() || !window)
            return UIA_E_ELEMENTNOTAVAILABLE;
        if (id == UIA_ExpandCollapsePatternId)
            *out = static_cast<IExpandCollapseProvider *>(this);
        if (id == UIA_InvokePatternId)
            *out = static_cast<IInvokeProvider *>(this);
        if (*out)
            (*out)->AddRef();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID id, VARIANT *out) override {
        if (!out)
            return E_POINTER;
        VariantInit(out);
        if (detached.load() || !window)
            return UIA_E_ELEMENTNOTAVAILABLE;
        if (id == UIA_ControlTypePropertyId || id == UIA_ExpandCollapseExpandCollapseStatePropertyId) {
            out->vt = VT_I4;
            out->lVal = id == UIA_ControlTypePropertyId
                            ? UIA_ButtonControlTypeId
                            : (open ? ExpandCollapseState_Expanded : ExpandCollapseState_Collapsed);
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Invoke() override { return request(!open); }
    HRESULT STDMETHODCALLTYPE Expand() override { return request(true); }
    HRESULT STDMETHODCALLTYPE Collapse() override { return request(false); }
    HRESULT STDMETHODCALLTYPE get_ExpandCollapseState(ExpandCollapseState *out) override {
        if (!out)
            return E_POINTER;
        if (detached.load() || !window)
            return UIA_E_ELEMENTNOTAVAILABLE;
        *out = open ? ExpandCollapseState_Expanded : ExpandCollapseState_Collapsed;
        return S_OK;
    }
};
} // namespace controls
