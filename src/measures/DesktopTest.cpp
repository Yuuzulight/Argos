#include "Desktop.h"
#include "appbar/BarSampling.h"
#include <array>
#include "FocusHooks.h"
#include <cassert>
#ifdef NDEBUG
#error Assertions required
#endif
using namespace argos;
static void testHooks() {
    for (DWORD failure : {DWORD(EVENT_SYSTEM_FOREGROUND), DWORD(EVENT_OBJECT_NAMECHANGE), DWORD(0)}) {
        std::vector<DWORD> installed, removed;
        auto install = [&](DWORD type) -> HWINEVENTHOOK {
            installed.push_back(type);
            return type == failure ? nullptr : reinterpret_cast<HWINEVENTHOOK>(UINT_PTR(type));
        };
        auto release = [&](HWINEVENTHOOK hook) {
            removed.push_back(DWORD(reinterpret_cast<UINT_PTR>(hook)));
        };
        {
            FocusHooks hooks(install, release);
            assert(bool(hooks) == (failure == 0));
            assert(installed.front() == EVENT_SYSTEM_FOREGROUND);
            if (failure == EVENT_SYSTEM_FOREGROUND) {
                assert(installed.size() == 1 && removed.empty());
            } else {
                assert(installed.size() == 2 && installed.back() == EVENT_OBJECT_NAMECHANGE);
                if (failure)
                    assert(removed == std::vector<DWORD>{EVENT_SYSTEM_FOREGROUND});
                else
                    assert(removed.empty());
            }
        }
        if (!failure)
            assert(removed == std::vector<DWORD>({EVENT_OBJECT_NAMECHANGE, EVENT_SYSTEM_FOREGROUND}));
        else
            assert(removed.size() == (failure == EVENT_SYSTEM_FOREGROUND ? 0 : 1));
    }
}
static void testBarVolumeVisibility() {
    int reads = 0, otherReads = 0;
    std::optional<Volume> device = Volume{42, false};
    std::vector<Sound> actions;
    AudioVolumeMeasure audio([&] { ++reads; return device; }, [&](Sound action) {
        actions.push_back(action);
        return true;
    });
    BatteryMeasure battery([&] { ++otherReads; return std::optional<Battery>{{75, false, true}}; });
    std::array<Measure *, 5> sources{nullptr, nullptr, nullptr, &audio, &battery};
    auto tick = [&](int space, bool shown = true) {
        barSampling::updateOthers(sources);
        return barSampling::volumeLabel(audio, shown, space, [](const Text &s) { return int(s.size()); });
    };
    assert(tick(4).empty() && reads == 0);
    for (int i = 0; i < 10; ++i)
        assert(tick(4).empty());
    assert(reads == 0 && otherReads == 11);
    assert(tick(12) == L"42%" && reads == 1);
    device = Volume{100, true};
    assert(tick(5) == L"Muted" && reads == 2);
    for (int i = 0; i < 10; ++i)
        assert(tick(4).empty());
    assert(tick(12, false).empty() && reads == 2 && otherReads == 24);
    device = Volume{17, false};
    assert(tick(12) == L"17%" && reads == 3);
    assert(tick(0).empty() && reads == 3 && otherReads == 26);
    assert(audio.control(Sound::Up) && audio.control(Sound::Down) && audio.control(Sound::ToggleMute));
    assert((actions == std::vector<Sound>{Sound::Up, Sound::Down, Sound::ToggleMute}));
    device.reset();
    assert(tick(5) == L"N/A" && reads == 4);
    device = Volume{44, false};
    assert(tick(5) == L"44%" && reads == 5);
}
int main() {
    testBarVolumeVisibility();
    testHooks();
    bool offline = true;
    WorkspaceMeasure w([&]() -> std::optional<Workspace> {
        if (offline)
            return {};
        return Workspace{{L"a", L"b", L"c"}, 1};
    });
    ActiveWindowMeasure f([&]() -> std::optional<Focus> {
        if (offline)
            return {};
        return Focus{L"Notes", L"Editor"};
    });
    std::vector<Transport> commands;
    Media m{L"Track", L"Artist", Playback::Playing, 65, 130, [&](Transport t) {
                commands.push_back(t);
                return true;
            }};
    MediaMeasure media([&]() -> std::optional<Media> {
        if (offline)
            return {};
        return m;
    });
    Volume v{42, false};
    AudioVolumeMeasure audio(
        [&]() -> std::optional<Volume> {
            if (offline)
                return {};
            return v;
        },
        [&](Sound s) {
            if (offline)
                return false;
            if (s == Sound::ToggleMute)
                v.muted = !v.muted;
            else
                v.percent += s == Sound::Up ? 1 : -1;
            return true;
        });
    Battery b{75, true, true};
    BatteryMeasure battery([&]() -> std::optional<Battery> {
        if (offline)
            return {};
        return b;
    });
    Snapshot data{1000, {{1, {10, 20}}, {2, {UINT64_MAX - 3, 800}}}};
    NetworkMeasure net([&]() -> std::optional<Snapshot> {
        if (offline)
            return {};
        return data;
    });
    Measure *sources[] = {&w, &f, &media, &audio, &battery, &net};
    auto unavailable = [&] {
        for (auto s : sources) {
            s->Update();
            assert(s->ValueText() == L"Unavailable" && s->ValueFraction() == 0);
        }
        assert(!audio.control(Sound::Up) && !media.control(Transport::Next));
    };
    unavailable();
    offline = false;
    for (auto s : sources)
        s->Update();
    assert(w.ValueText() == L"1 [2] 3" && w.sample()->active == 1);
    assert(f.ValueText() == L"Editor - Notes");
    auto width = [](const Text &t) { return float(t.size() * 10); };
    assert(Ellipsize(Text(36, L'x'), width) == Text(36, L'x'));
    assert(Ellipsize(Text(50, L'x'), width) == Text(35, L'x') + L"\u2026");
    assert(Ellipsize(Text(34, L'x') + L"\U0001f600xx", width) == Text(34, L'x') + L"\u2026");
    assert(media.ValueText() == L"Playing Artist - Track 1:05/2:10" && media.ValueFraction() == .5);
    for (auto t : {Transport::Next, Transport::Prev, Transport::PlayPause})
        assert(media.control(t) && commands.back() == t);
    assert(commands.size() == 3);
    // B replaces A in the backend, with identical metadata. A is still painted.
    auto painted = media.binding();
    int bCalls = 0;
    m.send = [&](Transport) {
        ++bCalls;
        return true;
    };
    assert(media.control(Transport::Next));
    assert(commands.size() == 4 && bCalls == 0);
    media.Update(); // B sampled, paint still pending
    for (auto t : {Transport::Next, Transport::Prev, Transport::PlayPause})
        assert(painted(t) && commands.back() == t);
    assert(commands.size() == 7 && bCalls == 0);
    assert(media.control(Transport::PlayPause) && bCalls == 1);
    m.state = Playback::Paused;
    m.duration = 0;
    media.Update();
    assert(media.ValueText().find(L"Paused") == 0 && media.ValueFraction() == 0);
    assert(audio.ValueText() == L"42%" && audio.ValueFraction() == .42);
    assert(audio.control(Sound::Up) && v.percent == 43);
    assert(audio.control(Sound::Down) && audio.control(Sound::ToggleMute));
    audio.Update();
    assert(audio.ValueText() == L"42% muted");
    assert(battery.ValueText() == L"75% charging AC" && battery.ValueFraction() == .75);
    b = {99, false, false};
    battery.Update();
    assert(battery.ValueText() == L"99% battery");
    b.percent = 255;
    battery.Update();
    assert(battery.ValueText() == L"Unavailable");
    assert(net.rx == 0 && net.tx == 0);
    data = {1500, {{1, {518, 524308}}, {2, {0, 0}}, {3, {10000000, 10000000}}}};
    net.Update();
    assert(net.rx == 1024 && net.tx == 1048576);
    assert(net.ValueText() == L"Rx 1.0 KiB/s Tx 1.0 MiB/s");
    data = {2500, {{1, {1, 2}}}};
    net.Update();
    assert(net.rx == 0 && net.tx == 0);
    data.links[1] = {10, 20};
    net.Update();
    assert(net.rx == 0 && net.tx == 0);
    data.ms += 2000;
    data.links[1] = {30, 60};
    net.Update();
    assert(net.ValueText() == L"Rx 10 B/s Tx 20 B/s");
    offline = true;
    unavailable();
    offline = false;
    net.Update();
    assert(net.rx == 0 && net.tx == 0);
}
