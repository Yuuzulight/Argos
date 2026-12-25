#pragma once
#include "Theme.h"
#include "manager/ManagerV2Model.h"
#include "chroma/Wallpaper.h"
#include <functional>
#include <cstdio>

namespace argos {
inline bool windowsContrast() {
    HIGHCONTRASTW hc{sizeof(hc)};
    return !SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0) ||
           (hc.dwFlags & HCF_HIGHCONTRASTON);
}
struct LiveTheme {
    std::function<chroma::Palette()> provider = chroma::wallpaper;
    std::optional<chroma::Palette> cache;
    void notify(UINT message, WPARAM action) {
        if (chroma::wallpaperChanged(message, action)) cache.reset();
    }
    Tokens tokens(int id, bool high) {
        if (high) id = 3;
        constexpr const char *names[] = {"Argos Indigo", "Catppuccin Mocha", "Tokyo Night", "High Contrast"};
        Tokens result = themes.at(names[id == 4 ? 0 : id]);
        result["accent_soft"] = result["accent"];
        if (id == 4) {
            if (!cache) cache = provider();
            auto hex = [](chroma::RGBA c) {
                char buf[9];
                sprintf_s(buf, "%02X%02X%02X%02X", c.a, c.r, c.g, c.b);
                return std::string(buf);
            };
            auto &p = *cache;
            result["bg"] = hex(p.bg);
            result["surface"] = hex(p.surface);
            result["border"] = hex(p.border);
            result["text"] = hex(p.text);
            result["muted"] = hex(p.muted);
            result["accent"] = hex(p.accent);
            result["accent_soft"] = hex(p.accent_soft);
        }
        return result;
    }
    Theme preview(int id, bool high) {
        auto colors = tokens(id, high);
        auto rgb = [&](auto key) { return std::stoul(colors.at(key), nullptr, 16) & 0xffffffu; };
        return {managerThemes[high ? 3 : id].name, rgb("bg"), rgb("text"), rgb("accent")};
    }
};
inline LiveTheme liveTheme;
}
