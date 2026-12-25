#pragma once
#include <algorithm>
#include <windows.h>

namespace argos
{
struct Preferences
{
    bool reduced, high;
    float scale;
    unsigned hoverDurationMs() const
    {
        return reduced || high ? 0 : 100;
    }
};
struct Provider
{
    virtual ~Provider() = default;
    virtual Preferences read() const = 0;
};
struct WindowsPreferences : Provider
{
    Preferences read() const override
    {
        BOOL animate = TRUE;
        HIGHCONTRASTW hc{sizeof(hc)};
        SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0);
        SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0);
        DWORD scale = 100, bytes = sizeof(scale);
        if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Accessibility", L"TextScaleFactor", RRF_RT_REG_DWORD,
                         nullptr, &scale, &bytes) != ERROR_SUCCESS)
            scale = 100;
        return {!animate, !!(hc.dwFlags & HCF_HIGHCONTRASTON), std::clamp(scale, 100ul, 225ul) / 100.f};
    }
};
} // namespace argos
