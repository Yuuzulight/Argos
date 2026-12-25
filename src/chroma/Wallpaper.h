#pragma once
#include "Palette.h"
#include <windows.h>

namespace argos::chroma {
// Call from a COM-initialized thread on startup and after wallpaperChanged.
Palette wallpaper();
inline bool wallpaperChanged(UINT message, WPARAM action) {
    return message == WM_SETTINGCHANGE && action == SPI_SETDESKWALLPAPER;
}
}
