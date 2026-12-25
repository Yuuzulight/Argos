#pragma once
#include <windows.h>
#include <optional>
#include <array>

namespace argos {
// A native skin can forward a device-wide sample it already collected.
// The bar never requests a probe or treats process VRAM as device usage.
inline UINT statsMessage() {
    static const UINT id = RegisterWindowMessageW(L"Argos.DevicePercent.v2");
    return id;
}
// Two 32-bit words also work between 32- and 64-bit processes.
// Low byte encodes metric and percent + 1. Remaining 56 bits are uptime in ms.
struct StatsMessage {
    WPARAM header;
    LPARAM low;
    static StatsMessage pack(bool memory, int percent, ULONGLONG sampled) {
        return {WPARAM(((sampled >> 32) << 8) | (memory ? 128 : 0) | (percent + 1)),
                LPARAM(DWORD(sampled))};
    }
};
struct PassiveStats {
    struct Entry {
        int percent = -1;
        ULONGLONG at = 0;
    };
    std::array<Entry, 2> entries{};
    void deliver(WPARAM header, LPARAM low, ULONGLONG now) {
        ULONGLONG sampled = (ULONGLONG(DWORD(header) >> 8) << 32) | DWORD(low);
        auto index = (header >> 7) & 1;
        if (sampled > now || now - sampled > 5000 || sampled < entries[index].at) return;
        receive(index, int(header & 127) - 1, sampled);
    }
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
