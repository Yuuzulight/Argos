#pragma once
#include "measures/Desktop.h"
#include <algorithm>

namespace argos::barSampling {
inline constexpr int volumeSlot = 3;

struct VolumeGate {
    bool visible = false;
    bool gamingPaused = false;
    bool fullscreenApp = false;
    constexpr bool allow() const { return visible && !gamingPaused && !fullscreenApp; }
};

template <class Sources> void updateOthers(Sources &sources) {
    for (size_t i = 0; i < sources.size(); ++i)
        if (i != volumeSlot && sources[i])
            sources[i]->Update();
}

// Decide admission from this layout, never the last paint or cached sample.
// A compact fallback guarantees that a changed mute state cannot make the
// pill disappear after the endpoint has already been read.
template <class Width>
Text volumeLabel(AudioVolumeMeasure &audio, VolumeGate gate, int available, Width width) {
    if (!gate.allow() || available < (std::max)({width(L"100%"), width(L"Muted"), width(L"N/A")}))
        return {};
    audio.Update();
    if (!audio.sample())
        return L"N/A";
    auto label = audio.ValueText();
    if (width(label) <= available)
        return label;
    return audio.sample()->muted ? L"Muted" : L"N/A";
}

template <class Width>
Text volumeLabel(AudioVolumeMeasure &audio, bool visible, int available, Width width) {
    return volumeLabel(audio, VolumeGate{visible, false, false}, available, width);
}
} // namespace argos::barSampling
