#pragma once
#include <mutex>
#include <string>
#include <uiautomation.h>
#include <windows.h>
#include <wrl.h>

namespace argos
{
// Keep only copied text here. Clients can retain the provider past WM_DESTROY.
class WidgetProvider final
    : public Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,
                                          IRawElementProviderSimple>
{
    std::mutex guard;
    std::wstring value;

  public:
    HWND window{};
    std::wstring name;
    bool interactive = false;
    void update(std::wstring text)
    {
        std::lock_guard<std::mutex> lock(guard);
        value = std::move(text);
    }
    HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions *out) override
    {
        *out = ProviderOptions_ServerSideProvider;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID, IUnknown **out) override
    {
        *out = nullptr;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(IRawElementProviderSimple **out) override
    {
        return UiaHostProviderFromHwnd(window, out);
    }
    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID id, VARIANT *out) override
    {
        VariantInit(out);
        if (id == UIA_ControlTypePropertyId)
        {
            out->vt = VT_I4;
            out->lVal = interactive ? UIA_ButtonControlTypeId : UIA_TextControlTypeId;
        }
        else if (id == UIA_NamePropertyId || id == UIA_HelpTextPropertyId || id == UIA_ValueValuePropertyId)
        {
            std::lock_guard<std::mutex> lock(guard);
            out->vt = VT_BSTR;
            out->bstrVal = SysAllocString(id == UIA_NamePropertyId ? name.c_str() : value.c_str());
            if (!out->bstrVal)
                return E_OUTOFMEMORY;
        }
        return S_OK;
    }
};
} // namespace argos
