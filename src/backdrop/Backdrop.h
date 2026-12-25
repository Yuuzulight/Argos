#pragma once
#include <windows.h>
#include <dwmapi.h>
#include <d2d1.h>
#include <cmath>
namespace argos {
// Encode the linear RGB tint for the BGRA8 surface. Alpha is linear coverage.
// DWM owns the final blend with its private backdrop.
inline D2D1_COLOR_F Tint(float alpha) {
    auto encode = [](float c) {
        return c <= .0031308f ? 12.92f * c : 1.055f * std::pow(c, 1.f / 2.4f) - .055f;
    };
    return D2D1::ColorF(encode(.009f), encode(.014f), encode(.026f), alpha);
}
enum class Material : int { None = 1, Mica = 2, Acrylic = 3 };
struct Finish {
    Material material;
    float alpha;
    bool contrast;
};
template <class Apply> Finish SelectFinish(Material requested, bool contrast, Apply apply) {
    if (!contrast && requested != Material::None && apply(requested))
        return {requested, .97f, false};
    apply(Material::None);
    return {Material::None, 1.f, contrast};
}
inline Finish Backdrop(HWND hwnd, Material requested) {
    HIGHCONTRASTW hc{sizeof(hc)};
    bool contrast = !SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0) ||
                    (hc.dwFlags & HCF_HIGHCONTRASTON);
    return SelectFinish(requested, contrast, [hwnd](Material m) {
        MARGINS margins{m == Material::None ? 0 : -1};
        HRESULT frame = DwmExtendFrameIntoClientArea(hwnd, &margins);
        return SUCCEEDED(DwmSetWindowAttribute(hwnd, DWMWA_SYSTEMBACKDROP_TYPE, &m, sizeof(m))) &&
               SUCCEEDED(frame);
    });
}
} // namespace argos
