#pragma once
#include <cstring>
#include <string_view>

namespace argos {

inline bool RequestHardware(std::wstring_view value, bool remote) {
    return !remote && value == L"gpu";
}

// Staging textures can have padding after every scanline. The 32bpp
// top-down DIB is tightly packed and uses the same premultiplied BGRA.
inline bool CopyRows(void* dib, const void* data, size_t pitch, size_t rowBytes, size_t rows) {
    if (!dib || !data || pitch < rowBytes) return false;
    for (size_t y = 0; y < rows; ++y)
        std::memcpy(static_cast<char*>(dib) + y * rowBytes,
                    static_cast<const char*>(data) + y * pitch, rowBytes);
    return true;
}

template<class Paint, class Disable>
bool PresentWidget(bool hardware, Paint paint, Disable disable) {
    if (paint()) return true;
    if (!hardware) return false;
    disable();
    return paint(); // Replay once, including static widgets without a timer.
}

}
