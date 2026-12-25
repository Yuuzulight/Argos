#ifdef NDEBUG
#error Assertions required
#endif
#include "Wallpaper.h"
#include <cassert>
#include <cmath>
#include <cstring>
#include <chrono>
#include <cstdio>

using namespace argos::chroma;
double lum(RGBA c) {
    auto channel = [](double x) {
        x /= 255;
        return x <= .04045 ? x/12.92 : pow((x+.055)/1.055,2.4);
    };
    return .2126*channel(c.r)+.7152*channel(c.g)+.0722*channel(c.b);
}

int main() {
    assert(wallpaperChanged(WM_SETTINGCHANGE, SPI_SETDESKWALLPAPER));
    assert(!wallpaperChanged(WM_SETTINGCHANGE, SPI_GETDESKWALLPAPER));
    assert(!wallpaperChanged(WM_PAINT, SPI_SETDESKWALLPAPER));
    RGBA pixels[4096];
    const RGBA themes[] = {
        {255,175,204}, {27,12,60}, {80,194,94}, // Sakura, Shibuya, Meadow
        {255,255,255}, {0,0,0}, {0,255,0}
    };
    for (auto theme : themes) {
        for (auto& p : pixels) p = theme;
        auto solid = extract(pixels,4096);
        auto fallback = extract(nullptr,0,theme);
        assert(!memcmp(&solid,&fallback,sizeof solid));
        for (int i = 0; i < 1024; ++i) pixels[i] = themes[i%3];
        auto a = extract(pixels,4096);
        assert(!memcmp(&solid,&a,sizeof a));
        assert(a.surface.a == 199 && a.borderPixels == 1);
        assert(a.bg.r == int(248+.14*(theme.r-248)));
        for (int back = 0; back <= 255; ++back) {
            auto blend = [back](int x) { return BYTE((199*x+56*back)/255); };
            auto s = a.surface;
            double l = lum({blend(s.r),blend(s.g),blend(s.b)});
            assert((l+.05)/(lum(a.text)+.05) >= 4.5);
            assert((l+.05)/(lum(a.muted)+.05) >= 4.5);
            assert((l+.05)/(lum(a.accent)+.05) >= 3);
        }
    }
    for (int i = 0; i < 4096; ++i) pixels[i] = {BYTE(i),BYTE(i/16),BYTE(i*73)};
    auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < 100; ++i) assert(extract(pixels,4096).surface.a == 199);
    printf("Mean extraction %.3f ms\n",
        std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()/100);
}
