#pragma once
#include <windows.h>
#include <optional>
#include <array>

namespace argos {
// A native skin can forward a device-wide sample it already collected.
// The bar never requests a probe or treats process VRAM as device usage.
inline UINT statsMessage() {
    static const UINT id = RegisterWindowMessageW(L"Argos.DevicePercent.v1");
    return id;
}
struct PassiveStats {
    struct Entry {
        int percent = -1;
        ULONGLONG at = 0;
    };
    std::array<Entry, 2> entries{};
    void receive(WPARAM index, LPARAM percent, ULONGLONG now) {
        if (index < entries.size() && percent >= -1 && percent <= 100)
            entries[index] = {int(percent), now};
    }
    std::optional<int> read(size_t index, ULONGLONG now) const {
        auto e = entries.at(index);
        if (e.percent < 0 || now - e.at > 5000) return {};
        return e.percent;
    }
};
}
