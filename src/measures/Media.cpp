#define _SILENCE_EXPERIMENTAL_COROUTINE_DEPRECATION_WARNINGS
#include <windows.h>
#include <roapi.h>
#include "Desktop.h"
#include <mutex>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Media.Control.h>
namespace argos {
namespace {
using namespace winrt::Windows::Media::Control;
using namespace winrt::Windows::Foundation;
using Manager = GlobalSystemMediaTransportControlsSessionManager;
using Status = GlobalSystemMediaTransportControlsSessionPlaybackStatus;
// Dispatch only to the object retained with the displayed metadata. Even a
// replacement session from the same app must never receive this command.
template<class Start>
bool dispatch(Start start) noexcept {
    try {
        auto request = start();
        request.Completed([](auto const &result, AsyncStatus done) noexcept {
            try {
                if (done == AsyncStatus::Completed)
                    result.GetResults();
            } catch (...) {
                // A player can close after accepting a request.
            }
        });
        return true;
    } catch (...) {
        return false;
    }
}
struct State {
    std::mutex mutex;
    bool pending = false;
    std::optional<Media> cache;
    void finish(std::optional<Media> media = {}) {
        std::lock_guard guard(mutex);
        cache = std::move(media);
        pending = false;
    }
};
// Dynamic activation fails on older systems. Never block the UI apartment on
// RequestAsync or metadata. Callbacks own only the cache, never a skin or HWND.
class Bridge {
    HRESULT initialized = RoInitialize(RO_INIT_SINGLETHREADED);
    std::shared_ptr<State> state = std::make_shared<State>();

  public:
    ~Bridge() {
        if (SUCCEEDED(initialized))
            RoUninitialize();
    }
    std::optional<Media> read() {
        {
            std::lock_guard guard(state->mutex);
            if (state->pending)
                return state->cache;
            state->pending = true;
        }
        try {
            Manager::RequestAsync().Completed([s = state](auto const &op, AsyncStatus status) noexcept {
                try {
                    if (status != AsyncStatus::Completed)
                        return s->finish();
                    auto manager = op.GetResults();
                    auto session = manager ? manager.GetCurrentSession() : nullptr;
                    if (!session)
                        return s->finish();
                    session.TryGetMediaPropertiesAsync().Completed([s, session](
                                                                       auto const &result,
                                                                       AsyncStatus status) noexcept {
                        try {
                            if (status != AsyncStatus::Completed)
                                return s->finish();
                            auto props = result.GetResults();
                            auto timeline = session.GetTimelineProperties();
                            auto playback = session.GetPlaybackInfo();
                            if (!props || !timeline || !playback)
                                return s->finish();
                            auto p = playback.PlaybackStatus();
                            auto sec = [](auto span) {
                                return std::chrono::duration_cast<std::chrono::seconds>(span).count();
                            };
                            std::function<bool(int64_t)> seek;
                            auto controls = playback.Controls();
                            if (controls && controls.IsPlaybackPositionEnabled()) {
                                auto start = timeline.StartTime().count();
                                auto low = (std::max)(start, timeline.MinSeekTime().count());
                                auto high = (std::min)(timeline.EndTime().count(), timeline.MaxSeekTime().count());
                                if (high > low)
                                    seek = [session, start, low, high](int64_t seconds) {
                                        constexpr int64_t ticks = 10000000;
                                        if (seconds < 0 || seconds > INT64_MAX / ticks ||
                                            start > INT64_MAX - seconds * ticks) return false;
                                        auto target = std::clamp(start + seconds * ticks, low, high);
                                        return dispatch([&] { return session.TryChangePlaybackPositionAsync(target); });
                                    };
                            }
                            s->finish(Media{props.Title().c_str(), props.Artist().c_str(),
                                            p == Status::Playing  ? Playback::Playing
                                            : p == Status::Paused ? Playback::Paused
                                                                  : Playback::Stopped,
                                            sec(timeline.Position()) - sec(timeline.StartTime()),
                                            sec(timeline.EndTime()) - sec(timeline.StartTime()),
                                            [session](Transport t) {
                                                return dispatch([&] {
                                                    if (t == Transport::Next) return session.TrySkipNextAsync();
                                                    if (t == Transport::Prev) return session.TrySkipPreviousAsync();
                                                    return session.TryTogglePlayPauseAsync();
                                                });
                                            }, std::move(seek)});
                        } catch (...) {
                            s->finish();
                        }
                    });
                } catch (...) {
                    s->finish();
                }
            });
        } catch (...) {
            state->finish();
        }
        std::lock_guard guard(state->mutex);
        return state->cache;
    }
};
} // namespace
Read<Media> NativeMediaReader() {
    auto bridge = std::make_shared<Bridge>();
    return [bridge] { return bridge->read(); };
}
std::unique_ptr<Measure> NativeMedia() {
    return std::make_unique<MediaMeasure>(NativeMediaReader());
}
} // namespace argos
