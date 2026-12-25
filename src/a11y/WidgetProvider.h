#pragma once
#include <atomic>
#include <mutex>
#include <string>
#include <uiautomation.h>
#include <windows.h>
#include <wrl.h>

namespace argos
{
inline constexpr UINT invokeWidget = WM_APP + 79;
// UIA clients may outlive the skin. Never call widget code from a COM thread.
class WidgetProvider final
    : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,
                                          IRawElementProviderSimple, IInvokeProvider>
{
    std::mutex guard;
    std::wstring value;

    HWND window{};
    inline static std::atomic<WPARAM> sequence{0};
    const WPARAM generation = ++sequence;
    decltype(&PostMessageW) post;
    std::wstring name;
    bool interactive = false;

  public:
    WidgetProvider(HWND hwnd, const std::wstring &label, bool actionable, decltype(&PostMessageW) send = PostMessageW)
        : window(hwnd), post(send), name(label), interactive(actionable)
    {
    }
    void detach()
    {
        std::lock_guard<std::mutex> lock(guard);
        window = nullptr;
    }
    bool accepts(WPARAM ticket)
    {
        std::lock_guard<std::mutex> lock(guard);
        return window && interactive && generation == ticket;
    }
    HRESULT STDMETHODCALLTYPE Invoke() override
    {
        std::lock_guard<std::mutex> lock(guard);
        if (!window)
            return UIA_E_ELEMENTNOTAVAILABLE;
        if (!interactive)
            return UIA_E_NOTSUPPORTED;
        return post(window, invokeWidget, generation, 0) ? S_OK : E_FAIL;
    }
    void update(std::wstring text)
    {
        std::lock_guard<std::mutex> lock(guard);
        value = std::move(text);
    }
    HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions *out) override
    {
        if (!out)
            return E_POINTER;
        std::lock_guard<std::mutex> lock(guard);
        if (!window)
            return UIA_E_ELEMENTNOTAVAILABLE;
        *out = ProviderOptions_ServerSideProvider;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID id, IUnknown **out) override
    {
        if (!out)
            return E_POINTER;
        *out = nullptr;
        std::lock_guard<std::mutex> lock(guard);
        if (!window)
            return UIA_E_ELEMENTNOTAVAILABLE;
        if (id == UIA_InvokePatternId && interactive)
        {
            *out = static_cast<IInvokeProvider *>(this);
            AddRef();
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(IRawElementProviderSimple **out) override
    {
        if (!out)
            return E_POINTER;
        *out = nullptr;
        std::lock_guard<std::mutex> lock(guard);
        if (!window)
            return UIA_E_ELEMENTNOTAVAILABLE;
        return UiaHostProviderFromHwnd(window, out);
    }
    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID id, VARIANT *out) override
    {
        if (!out)
            return E_POINTER;
        VariantInit(out);
        std::lock_guard<std::mutex> lock(guard);
        if (!window)
            return UIA_E_ELEMENTNOTAVAILABLE;
        if (id == UIA_ControlTypePropertyId)
        {
            out->vt = VT_I4;
            out->lVal = interactive ? UIA_ButtonControlTypeId : UIA_TextControlTypeId;
        }
        else if (id == UIA_NamePropertyId || id == UIA_HelpTextPropertyId || id == UIA_ValueValuePropertyId)
        {
            out->vt = VT_BSTR;
            out->bstrVal = SysAllocString(id == UIA_NamePropertyId ? name.c_str() : value.c_str());
            if (!out->bstrVal)
                return E_OUTOFMEMORY;
        }
        return S_OK;
    }
};
} // namespace argos
