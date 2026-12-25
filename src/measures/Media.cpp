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
                            s->finish(Media{props.Title().c_str(), props.Artist().c_str(),
                                            p == Status::Playing  ? Playback::Playing
                                            : p == Status::Paused ? Playback::Paused
                                                                  : Playback::Stopped,
                                            sec(timeline.Position()) - sec(timeline.StartTime()),
                                            sec(timeline.EndTime()) - sec(timeline.StartTime())});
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
    // Success means dispatch accepted. The next snapshot reflects actual playback.
    bool send(Transport action) {
        {
            std::lock_guard guard(state->mutex);
            if (!state->cache)
                return false;
        }
        try {
            Manager::RequestAsync().Completed([action](auto const &op, AsyncStatus status) noexcept {
                try {
                    if (status != AsyncStatus::Completed)
                        return;
                    auto manager = op.GetResults();
                    auto session = manager ? manager.GetCurrentSession() : nullptr;
                    if (!session)
                        return;
                    auto request = action == Transport::Next   ? session.TrySkipNextAsync()
                                   : action == Transport::Prev ? session.TrySkipPreviousAsync()
                                                               : session.TryTogglePlayPauseAsync();
                    request.Completed([](auto const &result, AsyncStatus done) noexcept {
                        try {
                            if (done == AsyncStatus::Completed)
                                result.GetResults();
                        } catch (...) {
                        }
                    });
                } catch (...) {
                }
            });
            return true;
        } catch (...) {
            return false;
        }
    }
};
} // namespace
std::unique_ptr<Measure> NativeMedia() {
    auto bridge = std::make_shared<Bridge>();
    return std::make_unique<MediaMeasure>([bridge] { return bridge->read(); },
                                          [bridge](Transport t) { return bridge->send(t); });
}
} // namespace argos
