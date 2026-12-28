#define NOMINMAX
#ifdef NDEBUG
#error Assertions required
#endif
#include <windows.h>
#include <windowsx.h>
#include "Controls.h"
#include "AppBar.h"
#include "BarSampling.h"
#include <iostream>
#include <stdexcept>
#include <system_error>
using namespace usage;

struct TestFailure : std::runtime_error {
    using std::runtime_error::runtime_error;
};

#define CHECK(expr)                                                                                       \
    do {                                                                                                  \
        if (!(expr))                                                                                      \
            throw TestFailure(std::string(__FILE__) + ":" + std::to_string(__LINE__) + ": " #expr);       \
    } while (false)

struct TempDir {
    fs::path path;
    explicit TempDir(fs::path p) : path(std::move(p)) {
        std::error_code ec;
        CHECK(fs::create_directories(path, ec) && !ec);
    }
    ~TempDir() {
        if (!path.empty()) {
            std::error_code ec;
            fs::remove_all(path, ec);
        }
    }
    TempDir(const TempDir &) = delete;
    TempDir &operator=(const TempDir &) = delete;
};

struct HandleGuard {
    HANDLE handle = INVALID_HANDLE_VALUE;
    explicit HandleGuard(HANDLE h = INVALID_HANDLE_VALUE) : handle(h) {}
    ~HandleGuard() { reset(); }
    void reset() {
        if (handle && handle != INVALID_HANDLE_VALUE) {
            CloseHandle(handle);
            handle = INVALID_HANDLE_VALUE;
        }
    }
    HandleGuard(const HandleGuard &) = delete;
    HandleGuard &operator=(const HandleGuard &) = delete;
};

struct HostWindow {
    HWND hwnd{};
    HostWindow()
        : hwnd(CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 400, 40, nullptr, nullptr, nullptr,
                               nullptr)) {
        CHECK(hwnd != nullptr);
    }
    ~HostWindow() {
        if (hwnd)
            DestroyWindow(hwnd);
    }
    HostWindow(const HostWindow &) = delete;
    HostWindow &operator=(const HostWindow &) = delete;
};

struct ComApartment {
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    ~ComApartment() {
        if (SUCCEEDED(hr))
            CoUninitialize();
    }
};

struct DisconnectSpy {
    inline static DisconnectSpy *active = nullptr;
    controls::Expansion::DisconnectFn previous = controls::Expansion::disconnect;
    std::vector<IRawElementProviderSimple *> disconnected;
    bool allDetachedBeforeDisconnect = true;
    bool allDisconnectsSucceeded = true;
    HRESULT lastDisconnectHr = S_OK;
    HRESULT lastDetachHr = UIA_E_ELEMENTNOTAVAILABLE;

    static HRESULT WINAPI intercept(IRawElementProviderSimple *provider) {
        if (active) {
            active->disconnected.push_back(provider);
            Microsoft::WRL::ComPtr<IExpandCollapseProvider> expand;
            ExpandCollapseState state{};
            HRESULT qiHr = provider ? provider->QueryInterface(__uuidof(IExpandCollapseProvider),
                                                               reinterpret_cast<void **>(expand.GetAddressOf()))
                                    : E_POINTER;
            HRESULT stateHr = (SUCCEEDED(qiHr) && expand) ? expand->get_ExpandCollapseState(&state) : qiHr;
            if (stateHr != UIA_E_ELEMENTNOTAVAILABLE) {
                active->allDetachedBeforeDisconnect = false;
                active->lastDetachHr = stateHr;
            }
        }
        HRESULT hr = UiaDisconnectProvider(provider);
        if (active && FAILED(hr)) {
            active->allDisconnectsSucceeded = false;
            active->lastDisconnectHr = hr;
        }
        return hr;
    }

    DisconnectSpy() {
        active = this;
        controls::Expansion::disconnect = &intercept;
    }
    ~DisconnectSpy() {
        controls::Expansion::disconnect = previous;
        active = nullptr;
    }
    bool saw(IRawElementProviderSimple *provider) const {
        return std::find(disconnected.begin(), disconnected.end(), provider) != disconnected.end();
    }
    DisconnectSpy(const DisconnectSpy &) = delete;
    DisconnectSpy &operator=(const DisconnectSpy &) = delete;
};

const std::string sample = R"({
 "schemaVersion":1,"source":"codex","label":"Codex",
 "updatedAt":"2026-12-27T04:00:00Z","ttlSeconds":900,
 "quotas":[{"id":"daily","label":"Daily","limit":200,"used":70,
 "windowStart":"2026-12-27T00:00:00Z","resetAt":"2026-12-28T00:00:00Z"}],
 "alerts":[{"id":"review-17","agent":"Fixture","state":"needs-you",
 "summary":"Review benchmark results","occurredAt":"2026-12-27T03:58:00Z"}]
})";

std::string replace(std::string a, std::string b, std::string data = sample) {
    auto at = data.find(a);
    CHECK(at != data.npos);
    return data.replace(at, a.size(), b);
}

void statusTests() {
    double t = timestamp(L"2026-12-27T04:00:00Z");
    auto parse = [&](const std::string &v) { return decode(L"codex", v, t); };
    auto reject = [&](const std::string &v) {
        try {
            parse(v);
            CHECK(false);
        } catch (InvalidFeed) {
        }
    };
    auto s = parse(sample);
    auto q = s.quotas.front();
    CHECK(q.percent() == L"65%" && q.pace() == L"Using faster than plan (+18.3 points)");
    CHECK(s.live(t + 899) && !s.live(t + 900) && !s.live(t - 61));
    CHECK(q.countdown(q.reset).find(L"Awaiting refresh") != S::npos);
    CHECK(parse(replace(":70", ":199.5")).quotas.front().percent() == L"<1%");
    CHECK(parse(replace(":70", ":0.25")).quotas.front().percent() == L">99%");
    CHECK(parse(replace(":70", ":201")).quotas.front().percent() == L"0% (over limit)");
    CHECK(parse(replace("\"2026-12-27T00:00:00Z\"", "null")).quotas.front().pace() == L"Pace unavailable");
    reject(replace(":70", ":-1"));
    reject(replace(":70", ":1e400"));
    reject(replace(":200", ":0"));
    reject(replace(":900", ":29"));
    reject(replace(":900", ":30.5"));
    reject(replace("Version\":1", "Version\":2"));
    reject(replace("codex", "claude"));
    reject(replace("Codex", "a\\u0001"));
    reject(replace("Codex", "\xff"));
    reject(replace("Codex", "\\uD800"));
    reject(replace("04:00", "04:02"));
    reject(replace("03:58", "04:01"));
    reject(replace("12-28", "12-26"));
    reject(replace("12-28", "02-30"));
    reject(replace(":70", ":70,\"us\\u0065d\":1"));
    reject(sample + std::string(65537, ' '));
    auto event =
        sample.substr(sample.find("{\"id\":\"review"), sample.rfind(']') - sample.find("{\"id\":\"review"));
    reject(replace(event, event + "," + event));
    auto expired = parse(replace("2026-12-28T00", "2026-12-27T04"));
    Feed f;
    CHECK(f.sorted(t).empty());
    f.sources[L"codex"] = expired;
    CHECK(f.sorted(t).empty());
    for (std::string id : {"codex", "claude", "antigravity", "custom-1"}) {
        S key(id.begin(), id.end());
        f.sources[key] = decode(key, replace("codex", id), t);
    }
    CHECK(f.unread(t, true) == 4 && f.sorted(t).front().source == L"antigravity");
    f.sources[L"codex"] = parse(replace(":70", ":200"));
    CHECK(f.title(t).find(L"Needs you") != S::npos);
    for (auto &[id, source] : f.sources)
        f.seen.insert(source.alerts[0].key);
    CHECK(f.title(t) == L"Limit reached");
    f.sources[L"codex"] = parse(replace("needs-you", "done", replace("review-17", "next")));
    CHECK(f.title(t) == L"\u2713 Done" && f.title(t + 900) == L"AI unavailable");
}

void fileTests() {
    Store store;
    TempDir root(fs::temp_directory_path() / (L"Argos-test-" + std::to_wstring(GetCurrentProcessId()) +
                                              L"-" + std::to_wstring(GetTickCount64())));
    store.folder = root.path / L"status";
    CHECK(fs::create_directory(store.folder));
    auto path = store.folder / L"codex.json";
    auto write = [&](std::string content) {
        std::ofstream(path) << content;
        store.scan();
    };
    store.scan();
    CHECK(store.sources.empty() && !store.error);
    double t = timestamp(L"2026-12-27T04:00:00Z");
    // Move the fixture into the past so the test is independent of the wall clock.
    auto old = sample;
    while (old.find("2026") != old.npos)
        old = replace("2026", "2001", old);
    write(old);
    CHECK(store.sources.at(L"codex").quotas.size() == 1);
    auto date = store.sources.at(L"codex").updated;
    CHECK(date < t);
    // Per-entry error_code isolation: a failing entry query must not abort or flag the scan.
    CHECK(!Store::acceptEntry(path, [](std::error_code &entryEc) {
        entryEc = std::make_error_code(std::errc::permission_denied);
        return false;
    }));
    CHECK(!Store::acceptEntry(path, [](std::error_code &entryEc) {
        entryEc = std::make_error_code(std::errc::no_such_file_or_directory);
        return true;
    }));
    CHECK(Store::acceptEntry(path, [](std::error_code &entryEc) {
        entryEc.clear();
        return true;
    }));
    auto nestedDir = store.folder / L"nested.json";
    CHECK(fs::create_directory(nestedDir));
    auto lockedPath = store.folder / L"locked.json";
    {
        std::ofstream(lockedPath) << replace("codex", "locked", old);
        HandleGuard lock(CreateFileW(lockedPath.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                                     OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
        CHECK(lock.handle != INVALID_HANDLE_VALUE);
        store.scan(2000);
        CHECK(!store.error && store.sources.count(L"codex") && !store.sources.at(L"codex").invalid);
        CHECK(store.sources.count(L"locked") && !store.sources.at(L"locked").invalid);
        CHECK(store.retryDelay(2000) == 250);
        store.scan(2250);
        CHECK(!store.error && !store.sources.at(L"codex").invalid && store.sources.at(L"locked").invalid);
    }
    fs::remove(lockedPath);
    fs::remove(nestedDir);
    store.scan();
    CHECK(!store.error && store.sources.size() == 1 && store.sources.count(L"codex"));

    write(replace("04:00", "03:59", old));
    CHECK(store.sources.at(L"codex").updated == date);
    store.seen.insert(L"codex/review-17");
    store.save();
    std::ofstream(path) << "{";
    store.scan(1000);
    CHECK(store.retryDelay(1000) == 250);
    auto other = store.folder / L"other.json";
    std::ofstream(other) << "{";
    store.scan(1200);
    CHECK(store.retryDelay(1200) == 50);
    store.scan(1250);
    CHECK(store.sources.at(L"codex").invalid && !store.sources.at(L"other").invalid);
    CHECK(store.retryDelay(1250) == 200);
    store.scan(1449);
    CHECK(!store.sources.at(L"other").invalid);
    store.scan(1450);
    CHECK(store.sources.at(L"other").invalid && !store.retryDelay(1450));
    fs::remove(other);
    write(old);
    CHECK(!store.sources.at(L"codex").invalid);
    fs::remove(path);
    store.scan();
    CHECK(store.sources.empty() && store.seen.empty());
    for (int i = 0; i < 33; i++) {
        auto id = "test" + std::to_string(i);
        std::ofstream(store.folder / (id + ".json")) << replace("codex", id, old);
    }
    store.scan();
    CHECK(store.overflow && store.sources.size() == 32);
}

void mixerTests() {
    using namespace mixer;
    Snapshot s;
    s.endpoint = L"speakers";
    s.outputs = {{s.endpoint, L"Device"}, {L"usb", L"Device"}};
    s.channels = {{L"a", L"one", L"Player", .4f, true},
                  {L"b", L"one", L"Player", .8f, false},
                  {L"c", L"two", L"Player", .1f, true}};
    auto g = groups(s);
    CHECK(g.size() == 2 && g[L"one"].mixed && g[L"one"].mixedMute);
    Command cmd{s.endpoint, g[L"one"].ids, 25, false};
    int calls = 0;
    auto mock = [&](const S &id, int value, bool mute) {
        ++calls;
        for (auto &row : s.channels)
            if (row.id == id) {
                if (value < 0)
                    row.mute = mute;
                else
                    row.scalar = value / 100.f;
                return true;
            }
        return false;
    };
    CHECK(!mixer::apply(cmd, L"usb", mock) && !mixer::apply(cmd, L"", mock) && calls == 0);
    CHECK(mixer::apply(cmd, s.endpoint, mock) && calls == 2);
    CHECK(s.channels[0].mute && s.channels[0].scalar == .25f && s.channels[2].scalar == .1f);
    s.channels.erase(s.channels.begin());
    s.channels.push_back({L"d", L"one", L"Player", .6f, false});
    cmd.percent = -1;
    cmd.mute = true;
    CHECK(!mixer::apply(cmd, s.endpoint, mock) && calls == 4);
    CHECK(s.channels[0].mute && !s.channels.back().mute);
    cmd.percent = 101;
    CHECK(!mixer::apply(cmd, s.endpoint, mock) && calls == 4);
}

struct MockBackend {
    std::shared_ptr<mixer::Worker::State> state;
    mixer::Snapshot device;
    HANDLE queried = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    int writes = 0, reads = 0;
    float readback = -1;
    bool blockFirst = false;
    bool sawStopping = false;
    MockBackend(std::shared_ptr<mixer::Worker::State> s, mixer::Snapshot d)
        : state(std::move(s)), device(std::move(d)) {
        CHECK(queried != nullptr);
    }
    ~MockBackend() {
        if (queried)
            CloseHandle(queried);
    }
    void retry() {}
    bool write(const mixer::Command &cmd) {
        return mixer::apply(cmd, device.endpoint, [&](const S &id, int percent, bool) {
            if (id != L"1")
                return false;
            ++writes;
            device.channels.back().scalar = percent / 100.f;
            return true;
        });
    }
    mixer::Snapshot query() {
        ++reads;
        readback = device.channels.back().scalar;
        SetEvent(queried);
        if (blockFirst && reads == 1) {
            auto deadline = GetTickCount64() + 3000;
            while (!state->stopping && GetTickCount64() < deadline)
                Sleep(1);
            sawStopping = state->stopping.load();
        }
        return device;
    }
    void wait() { CHECK(WaitForSingleObject(queried, 3000) == WAIT_OBJECT_0); }
};

struct HungBackend {
    HANDLE entered = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HANDLE release = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HANDLE exited = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HungBackend() { CHECK(entered && release && exited); }
    ~HungBackend() {
        if (entered)
            CloseHandle(entered);
        if (release)
            CloseHandle(release);
        if (exited)
            CloseHandle(exited);
    }
    void retry() {}
    bool write(const mixer::Command &) { return true; }
    mixer::Snapshot query() {
        SetEvent(entered);
        WaitForSingleObject(release, 5000);
        SetEvent(exited);
        return {};
    }
};

void errorTest() {
    mixer::Worker worker;
    auto backend = std::make_shared<MockBackend>(
        worker.state, mixer::Snapshot{L"mock", L"Device", {}, {}, {{L"1", L"app", L"App", .2f, true}}});
    worker.startBackend(nullptr, 1, backend);
    backend->wait();
    worker.send({L"mock", {L"1", L"gone"}, 65, false});
    backend->wait();
    // A clean callback snapshot must not overwrite the failed batch.
    SetEvent(worker.state->wake);
    backend->wait();
    CHECK(worker.stop());
    CHECK(backend->reads == 3 && backend->writes == 1 && backend->readback == .65f);
    CHECK(!worker.read(true, L"mock").partial);
    auto result = worker.read();
    CHECK(result.partial && result.channels.back().mute);
    CHECK(!worker.read().partial);
}

void boundedShutdownTest() {
    CHECK(mixer::Worker::shutdownBudgetMs == 2000);
    auto backend = std::make_shared<HungBackend>();
    std::shared_ptr<mixer::Worker::State> shared;
    {
        mixer::Worker worker;
        worker.stopTimeoutMs = 60;
        shared = worker.state;
        worker.startBackend(nullptr, 1, backend);
        CHECK(WaitForSingleObject(backend->entered, 3000) == WAIT_OBJECT_0);
        auto start = GetTickCount64();
        CHECK(!worker.stop());
        CHECK(GetTickCount64() - start < 1000);
        CHECK(shared->abandoned.load());
    }
    // Worker is now destroyed while the detached worker thread is still blocked.
    SetEvent(backend->release);
    CHECK(WaitForSingleObject(backend->exited, 3000) == WAIT_OBJECT_0);
    {
        std::unique_lock<std::mutex> lock(shared->lock);
        CHECK(shared->finishedCv.wait_for(lock, std::chrono::milliseconds(3000),
                                          [&] { return shared->finished; }));
    }
}

void barVolumeGatingTest() {
    using namespace argos;
    AppBar bar(
        nullptr, [](DWORD, APPBARDATA *) -> UINT_PTR { return 1; },
        [](HWND, Layer, RECT) { return true; });
    CHECK(!bar.fullscreenApp());
    CHECK(bar.setFullscreen(true) && bar.fullscreenApp());
    CHECK(!bar.setFullscreen(true));
    CHECK(bar.setFullscreen(false) && !bar.fullscreenApp());
    CHECK(!bar.setFullscreen(false));
    CHECK(bar.setFullscreen(true) && bar.fullscreenApp());
    bar.explorerRestarted();
    CHECK(!bar.fullscreenApp());
    CHECK(bar.setFullscreen(true) && bar.fullscreenApp());
    bar.remove();
    CHECK(!bar.fullscreenApp());

    int reads = 0;
    std::optional<Volume> device = Volume{42, false};
    AudioVolumeMeasure audio([&] {
        ++reads;
        return device;
    },
                             [](Sound) { return true; });
    auto width = [](const Text &s) { return int(s.size()); };
    auto sample = [&](bool visible, bool gamingPaused, int space = 12) {
        barSampling::VolumeGate gate{visible, gamingPaused, bar.fullscreenApp()};
        return barSampling::volumeLabel(audio, gate, space, width);
    };

    CHECK(sample(true, false) == L"42%" && reads == 1);
    // Gaming pause suppresses 1 Hz polling.
    CHECK(sample(true, true).empty() && reads == 1);
    // ABN_FULLSCREENAPP suppresses 1 Hz polling.
    CHECK(bar.setFullscreen(true));
    CHECK(sample(true, false).empty() && reads == 1);
    CHECK(sample(true, true).empty() && reads == 1);
    // Clearing gaming pause alone keeps polling suppressed until fullscreen ends.
    CHECK(sample(true, false).empty() && reads == 1);
    // Clearing both resumes polling cleanly.
    device = Volume{63, false};
    CHECK(bar.setFullscreen(false));
    CHECK(sample(true, false) == L"63%" && reads == 2);
    // Visibility and compact-pill fit gating remain intact.
    CHECK(sample(false, false).empty() && reads == 2);
    CHECK(sample(true, false, 4).empty() && reads == 2);
    device = Volume{100, true};
    CHECK(sample(true, false, 5) == L"Muted" && reads == 3);
}

void expansionTest(controls::Panel &p, const S &key, DisconnectSpy &spy) {
    auto find = [&]() -> Microsoft::WRL::ComPtr<controls::Expansion> {
        for (auto &row : p.rows)
            if (row.key == key)
                return controls::Expansion::attached(row.handle);
        return {};
    };
    auto provider = find();
    CHECK(provider != nullptr);
    Microsoft::WRL::ComPtr<IUnknown> pattern;
    CHECK(provider->GetPatternProvider(UIA_ExpandCollapsePatternId, &pattern) == S_OK && pattern);
    ExpandCollapseState state{};
    CHECK(provider->get_ExpandCollapseState(&state) == S_OK && state == ExpandCollapseState_Collapsed);
    CHECK(provider->Expand() == S_OK);
    MSG message{};
    while (PeekMessageW(&message, p.window, WM_APP, WM_APP + 400, PM_REMOVE))
        DispatchMessageW(&message);
    CHECK(provider->Expand() == UIA_E_ELEMENTNOTAVAILABLE);
    Microsoft::WRL::ComPtr<IRawElementProviderSimple> host;
    CHECK(provider->get_HostRawElementProvider(&host) == UIA_E_ELEMENTNOTAVAILABLE && !host);
    CHECK(spy.saw(static_cast<IRawElementProviderSimple *>(provider.Get())));
    auto expanded = find();
    CHECK(expanded && expanded->get_ExpandCollapseState(&state) == S_OK &&
          state == ExpandCollapseState_Expanded);
    CHECK(expanded->Collapse() == S_OK);
    while (PeekMessageW(&message, p.window, WM_APP, WM_APP + 400, PM_REMOVE))
        DispatchMessageW(&message);
    CHECK(spy.saw(static_cast<IRawElementProviderSimple *>(expanded.Get())));
    CHECK(find()->get_ExpandCollapseState(&state) == S_OK && state == ExpandCollapseState_Collapsed);
    if (!spy.allDetachedBeforeDisconnect || !spy.allDisconnectsSucceeded) {
        std::cerr << "DisconnectSpy failure: detached=" << spy.allDetachedBeforeDisconnect
                  << " detachHr=0x" << std::hex << unsigned(spy.lastDetachHr)
                  << " succeeded=" << spy.allDisconnectsSucceeded
                  << " disconnectHr=0x" << unsigned(spy.lastDisconnectHr) << std::dec << "\n";
    }
    CHECK(spy.allDetachedBeforeDisconnect);
    CHECK(spy.allDisconnectsSucceeded);
}

static HWND visibleButton;
static BOOL WINAPI mockVisible(HWND h) { return visibleButton == h; }

// Exercise the transient native controls without showing a window, registering
// an appbar, initializing an audio endpoint or touching the user's status store.
void hiddenTest() {
    HostWindow host;
    DisconnectSpy spy;
    controls::Panel p;
    p.init(host.hwnd, {});
    for (auto h : {p.ai, p.speaker, HWND{}}) {
        visibleButton = h;
        CHECK(p.visibleTrigger(true, mockVisible) == h && p.visibleTrigger(false, mockVisible) == h);
    }
    struct GestureRecorder {
        std::vector<argos::Sound> calls;
        void control(argos::Sound action) { calls.push_back(action); }
    } recorder;
    for (int delta : {120, -120, 0})
        controls::volumeGesture(delta, recorder);
    CHECK((recorder.calls ==
           std::vector<argos::Sound>{argos::Sound::Up, argos::Sound::Down, argos::Sound::ToggleMute}));
    p.prepare(false);
    expansionTest(p, L"done", spy);
    Microsoft::WRL::ComPtr<controls::Expansion> finalDone;
    for (auto &row : p.rows)
        if (row.key == L"done")
            finalDone = controls::Expansion::attached(row.handle);
    CHECK(finalDone != nullptr);
    CHECK(p.window && !IsWindowVisible(p.window) && !p.rows.empty());
    auto original = p.window;
    auto child = p.rows.back().handle;
    auto gen = p.generation;
    p.close();
    p.close();
    CHECK(spy.saw(static_cast<IRawElementProviderSimple *>(finalDone.Get())));
    if (!spy.allDetachedBeforeDisconnect || !spy.allDisconnectsSucceeded) {
        std::cerr << "DisconnectSpy failure: detached=" << spy.allDetachedBeforeDisconnect
                  << " detachHr=0x" << std::hex << unsigned(spy.lastDetachHr)
                  << " succeeded=" << spy.allDisconnectsSucceeded
                  << " disconnectHr=0x" << unsigned(spy.lastDisconnectHr) << std::dec << "\n";
    }
    CHECK(spy.allDetachedBeforeDisconnect);
    CHECK(spy.allDisconnectsSucceeded);
    CHECK(!IsWindow(original) && !IsWindow(child) && !p.font && !p.surface && p.rows.empty());
    p.prepare(true);
    CHECK(p.window && !p.worker && gen != p.generation);
    p.sound.endpoint = L"mock";
    p.sound.name = L"Test speakers";
    p.sound.channels = {{L"", L"", L"Master", .5f, true}, {L"1", L"app", L"App", .2f, false}};
    p.rebuild();
    auto slider = p.rows.back().handle;
    CHECK(SendMessageW(slider, TBM_GETPOS, 0, 0) == 20);
    CHECK(SendMessageW(slider, TBM_GETPAGESIZE, 0, 0) == 10);
    SendMessageW(p.window, controls::render, gen, 0);
    CHECK(IsWindow(slider) && !IsWindowVisible(p.window));
    // An unstarted worker is an isolated command mailbox.
    p.worker = std::make_unique<mixer::Worker>();
    SendMessageW(slider, TBM_SETPOS, TRUE, 31);
    SendMessageW(p.body, WM_HSCROLL, TB_THUMBTRACK, LPARAM(slider));
    SendMessageW(slider, TBM_SETPOS, TRUE, 55);
    SendMessageW(p.body, WM_HSCROLL, TB_ENDTRACK, LPARAM(slider));
    CHECK(p.worker->state->requests.size() == 1 && p.worker->state->requests.front().percent == 55);
    CHECK(p.worker->state->requests.front().members == std::vector<S>{L"1"});
    p.worker->state->latest.endpoint = L"replacement";
    p.worker->state->latest.error = L"No active apps";
    p.worker->state->partialFailure = true;
    p.receive();
    CHECK(p.sound.endpoint == L"replacement" && p.worker->state->requests.size() == 1);
    p.worker->state->latest.error.clear();
    p.receive();
    CHECK(p.sound.partial);
    auto retry = std::find_if(p.rows.begin(), p.rows.end(), [](auto &r) { return r.key == L"retry"; });
    CHECK(retry != p.rows.end());
    retry->click();
    CHECK(!p.sound.partial);
    p.close();
    CHECK(!IsWindow(slider) && !p.worker);
    for (int scenario : {0, 1, 2}) {
        p.prepare(true);
        p.sound.endpoint = L"mock";
        p.sound.channels = {{L"", L"", L"Master", .5f, true}, {L"1", L"app", L"App", .2f, true}};
        p.rebuild();
        auto track = p.rows.back().handle;
        p.worker = std::make_unique<mixer::Worker>();
        auto backend = std::make_shared<MockBackend>(p.worker->state, p.sound);
        backend->blockFirst = true;
        p.worker->startBackend(nullptr, 1, backend);
        backend->wait();
        SendMessageW(track, TBM_SETPOS, TRUE, 31);
        SendMessageW(p.body, WM_HSCROLL, TB_THUMBTRACK, LPARAM(track));
        SendMessageW(track, TBM_SETPOS, TRUE, 73);
        if (scenario == 2) {
            p.adjust(track, TB_THUMBTRACK, p.lastWrite + 1);
            CHECK(p.throttled.percent == 73);
        } else
            SendMessageW(p.body, WM_HSCROLL, TB_ENDTRACK, LPARAM(track));
        if (scenario == 0) {
            MSG key{track, WM_KEYDOWN, VK_ESCAPE};
            CHECK(p.key(key));
        } else
            p.close();
        CHECK(!p.worker && backend->sawStopping && backend->writes == 1 && backend->reads == 2);
        CHECK(backend->readback == .73f && backend->device.channels.back().mute);
    }
    // Panel::close must stay bounded and destroy its UI cleanly even if the mixer worker hangs.
    {
        p.prepare(true);
        auto hungWindow = p.window;
        p.worker = std::make_unique<mixer::Worker>();
        p.worker->stopTimeoutMs = 60;
        auto hungState = p.worker->state;
        auto hung = std::make_shared<HungBackend>();
        p.worker->startBackend(p.window, p.generation, hung);
        CHECK(WaitForSingleObject(hung->entered, 3000) == WAIT_OBJECT_0);
        auto start = GetTickCount64();
        p.close();
        CHECK(GetTickCount64() - start < 1000);
        CHECK(!p.worker && !IsWindow(hungWindow) && hungState->abandoned.load());
        SetEvent(hung->release);
        CHECK(WaitForSingleObject(hung->exited, 3000) == WAIT_OBJECT_0);
        std::unique_lock<std::mutex> lock(hungState->lock);
        CHECK(hungState->finishedCv.wait_for(lock, std::chrono::milliseconds(3000),
                                             [&] { return hungState->finished; }));
    }
    p.prepare(true);
    p.sound.endpoint = L"mock";
    p.sound.channels = {{L"1", L"app", L"App", .5f, true}, {L"2", L"app", L"App", .2f, false}};
    p.rebuild();
    expansionTest(p, L"app/expand", spy);
    Microsoft::WRL::ComPtr<controls::Expansion> finalExpand;
    for (auto &row : p.rows)
        if (row.key == L"app/expand")
            finalExpand = controls::Expansion::attached(row.handle);
    CHECK(finalExpand != nullptr);
    p.close();
    CHECK(spy.saw(static_cast<IRawElementProviderSimple *>(finalExpand.Get())));
    if (!spy.allDetachedBeforeDisconnect || !spy.allDisconnectsSucceeded) {
        std::cerr << "DisconnectSpy failure: detached=" << spy.allDetachedBeforeDisconnect
                  << " detachHr=0x" << std::hex << unsigned(spy.lastDetachHr)
                  << " succeeded=" << spy.allDisconnectsSucceeded
                  << " disconnectHr=0x" << unsigned(spy.lastDisconnectHr) << std::dec << "\n";
    }
    CHECK(spy.allDetachedBeforeDisconnect);
    CHECK(spy.allDisconnectsSucceeded);
}

int main() {
    ComApartment com;
    try {
        statusTests();
        fileTests();
        mixerTests();
        errorTest();
        boundedShutdownTest();
        barVolumeGatingTest();
        hiddenTest();
    } catch (const std::exception &e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
