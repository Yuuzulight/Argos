#include "Desktop.h"
#include <algorithm>
#include <iomanip>
#include <sstream>
namespace argos {
constexpr auto missing = L"Unavailable";
Text WorkspaceMeasure::ValueText() const {
    if (!value || value->active >= value->ids.size())
        return missing;
    Text out;
    for (size_t i = 0; i < value->ids.size(); ++i) {
        if (i)
            out += L" ";
        auto n = value->named ? value->ids[i] : std::to_wstring(i + 1);
        out += i == value->active ? L"[" + n + L"]" : n;
    }
    return out;
}
Text WorkspaceLabel(const Workspace &desktop, Text label, float measured, float available) {
    if (measured <= 360 && measured <= available)
        return label;
    if (desktop.active >= desktop.ids.size())
        return missing;
    auto active = desktop.named ? desktop.ids[desktop.active] : std::to_wstring(desktop.active + 1);
    return L"[" + active + L"]";
}
Text Ellipsize(Text text, const std::function<float(const Text &)> &width) {
    if (width(text) <= 360)
        return text;
    size_t lo = 0, hi = text.size();
    while (lo < hi) {
        auto mid = (lo + hi + 1) / 2;
        if (width(text.substr(0, mid) + L"\u2026") <= 360)
            lo = mid;
        else
            hi = mid - 1;
    }
    if (lo && text[lo - 1] >= 0xd800 && text[lo - 1] <= 0xdbff)
        --lo;
    return width(L"\u2026") <= 360 ? text.substr(0, lo) + L"\u2026" : Text{};
}
Text ActiveWindowMeasure::ValueText() const {
    if (!value)
        return missing;
    if (value->title.empty())
        return value->app.empty() ? missing : value->app;
    return value->app.empty() ? value->title : value->app + L" - " + value->title;
}
static Text stamp(int64_t seconds) {
    seconds = std::max<int64_t>(0, seconds);
    return std::to_wstring(seconds / 60) + L":" + (seconds % 60 < 10 ? L"0" : L"") +
           std::to_wstring(seconds % 60);
}
Text MediaMeasure::ValueText() const {
    if (!value)
        return missing;
    auto &m = *value;
    Text state = m.state == Playback::Playing  ? L"Playing"
                 : m.state == Playback::Paused ? L"Paused"
                                               : L"Stopped";
    return state + L" " + (m.artist.empty() ? L"" : m.artist + L" - ") + m.track + L" " +
           stamp(m.elapsed) + L"/" + stamp(m.duration);
}
double MediaMeasure::ValueFraction() const {
    return value && value->duration > 0 ? std::clamp(double(value->elapsed) / value->duration, 0., 1.)
                                        : 0;
}
double AudioVolumeMeasure::ValueFraction() const {
    return value ? std::clamp(value->percent, 0, 100) / 100. : 0;
}
Text AudioVolumeMeasure::ValueText() const {
    return value
               ? std::to_wstring(std::clamp(value->percent, 0, 100)) + (value->muted ? L"% muted" : L"%")
               : missing;
}
double BatteryMeasure::ValueFraction() const {
    return value && value->percent >= 0 && value->percent <= 100 ? value->percent / 100. : 0;
}
Text BatteryMeasure::ValueText() const {
    if (!value || value->percent < 0 || value->percent > 100)
        return missing;
    return std::to_wstring(value->percent) + L"%" + (value->charging ? L" charging" : L"") +
           (!value->ac   ? L""
            : *value->ac ? L" AC"
                         : L" battery");
}
static uint64_t delta(uint64_t a, uint64_t b) {
    // GetIfTable2 uses 64-bit octets. Only accept rollover near the boundary.
    constexpr uint64_t edge = 1ULL << 40;
    return b >= a || (a > UINT64_MAX - edge && b < edge) ? b - a : 0;
}
void NetworkMeasure::Update() {
    auto old = std::move(value);
    Source::Update();
    rx = tx = 0;
    if (!old || !value || value->ms <= old->ms)
        return;
    double factor = 1000. / (value->ms - old->ms);
    for (auto &[id, c] : value->links) {
        auto it = old->links.find(id);
        if (it == old->links.end())
            continue;
        rx += delta(it->second.rx, c.rx) * factor;
        tx += delta(it->second.tx, c.tx) * factor;
    }
}
static Text rate(double bytes) {
    std::wostringstream s;
    if (bytes < 1024)
        s << std::fixed << std::setprecision(0) << bytes << L" B/s";
    else if (bytes < 1048576)
        s << std::fixed << std::setprecision(1) << bytes / 1024 << L" KiB/s";
    else
        s << std::fixed << std::setprecision(1) << bytes / 1048576 << L" MiB/s";
    return s.str();
}
Text NetworkMeasure::ValueText() const {
    return value && !value->links.empty() ? L"Rx " + rate(rx) + L" Tx " + rate(tx) : missing;
}
} // namespace argos
