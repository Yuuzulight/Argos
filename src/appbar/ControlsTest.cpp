#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include "Controls.h"
#include <cassert>
using namespace usage;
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
    assert(at != data.npos);
    return data.replace(at, a.size(), b);
}
void statusTests() {
    double t = timestamp(L"2026-12-27T04:00:00Z");
    auto parse = [&](const std::string &v) { return decode(L"codex", v, t); };
    auto reject = [&](const std::string &v) {
        try {
            parse(v);
            assert(false);
        } catch (InvalidFeed) {
        }
    };
    auto s = parse(sample);
    auto q = s.quotas.front();
    assert(q.percent() == L"65%" && q.pace() == L"Using faster than plan (+18.3 points)");
    assert(s.live(t + 899) && !s.live(t + 900) && !s.live(t - 61));
    assert(q.countdown(q.reset).find(L"Awaiting refresh") != S::npos);
    assert(parse(replace(":70", ":199.5")).quotas.front().percent() == L"<1%");
    assert(parse(replace(":70", ":0.25")).quotas.front().percent() == L">99%");
    assert(parse(replace(":70", ":201")).quotas.front().percent() == L"0% (over limit)");
    assert(parse(replace("\"2026-12-27T00:00:00Z\"", "null")).quotas.front().pace() == L"Pace unavailable");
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
    assert(f.sorted(t).empty());
    f.sources[L"codex"] = expired;
    assert(f.sorted(t).empty());
    for (std::string id : {"codex", "claude", "antigravity", "custom-1"}) {
        S key(id.begin(), id.end());
        f.sources[key] = decode(key, replace("codex", id), t);
    }
    assert(f.unread(t, true) == 4 && f.sorted(t).front().source == L"antigravity");
    f.sources[L"codex"] = parse(replace(":70", ":200"));
    assert(f.title(t).find(L"Needs you") != S::npos);
    for (auto &[id, source] : f.sources)
        f.seen.insert(source.alerts[0].key);
    assert(f.title(t) == L"Limit reached");
    f.sources[L"codex"] = parse(replace("needs-you", "done", replace("review-17", "next")));
    assert(f.title(t) == L"✓ Done" && f.title(t + 900) == L"AI unavailable");
}
void fileTests() {
    Store store;
    auto root = fs::temp_directory_path() / (L"Argos-test-" + std::to_wstring(GetCurrentProcessId()) + L"-" +
                                             std::to_wstring(GetTickCount64()));
    assert(fs::create_directory(root));
    store.folder = root / L"status";
    assert(fs::create_directory(store.folder));
    auto path = store.folder / L"codex.json";
    auto write = [&](std::string content) {
        std::ofstream(path) << content;
        store.scan();
    };
    store.scan();
    assert(store.sources.empty() && !store.error);
    double t = timestamp(L"2026-12-27T04:00:00Z");
    // Move the fixture into the past so the test is independent of the wall clock.
    auto old = sample;
    while (old.find("2026") != old.npos)
        old = replace("2026", "2001", old);
    write(old);
    assert(store.sources.at(L"codex").quotas.size() == 1);
    auto date = store.sources.at(L"codex").updated;
    assert(date < t);
    write(replace("04:00", "03:59", old));
    assert(store.sources.at(L"codex").updated == date);
    store.seen.insert(L"codex/review-17");
    store.save();
    std::ofstream(path) << "{";
    store.scan(1000);
    assert(store.retryDelay(1000) == 250);
    auto other = store.folder / L"other.json";
    std::ofstream(other) << "{";
    store.scan(1200);
    assert(store.retryDelay(1200) == 50);
    store.scan(1250);
    assert(store.sources.at(L"codex").invalid && !store.sources.at(L"other").invalid);
    assert(store.retryDelay(1250) == 200);
    store.scan(1449);
    assert(!store.sources.at(L"other").invalid);
    store.scan(1450);
    assert(store.sources.at(L"other").invalid && !store.retryDelay(1450));
    fs::remove(other);
    write(old);
    assert(!store.sources.at(L"codex").invalid);
    fs::remove(path);
    store.scan();
    assert(store.sources.empty() && store.seen.empty());
    for (int i = 0; i < 33; i++) {
        auto id = "test" + std::to_string(i);
        std::ofstream(store.folder / (id + ".json")) << replace("codex", id, old);
    }
    store.scan();
    assert(store.overflow && store.sources.size() == 32);
    fs::remove_all(root);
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
    assert(g.size() == 2 && g[L"one"].mixed && g[L"one"].mixedMute);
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
    assert(!mixer::apply(cmd, L"usb", mock) && !mixer::apply(cmd, L"", mock) && calls == 0);
    assert(mixer::apply(cmd, s.endpoint, mock) && calls == 2);
    assert(s.channels[0].mute && s.channels[0].scalar == .25f && s.channels[2].scalar == .1f);
    s.channels.erase(s.channels.begin());
    s.channels.push_back({L"d", L"one", L"Player", .6f, false});
    cmd.percent = -1;
    cmd.mute = true;
    assert(!mixer::apply(cmd, s.endpoint, mock) && calls == 4);
    assert(s.channels[0].mute && !s.channels.back().mute);
    cmd.percent = 101;
    assert(!mixer::apply(cmd, s.endpoint, mock) && calls == 4);
}
struct MockBackend {
    mixer::Worker &worker;
    mixer::Snapshot device;
    HANDLE queried = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    int writes = 0, reads = 0;
    float readback = -1;
    bool blockFirst = false;
    ~MockBackend() { CloseHandle(queried); }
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
            while (!worker.stopping && GetTickCount64() < deadline)
                Sleep(1);
            assert(worker.stopping);
        }
        return device;
    }
    void start() {
        worker.thread = std::thread([this] { worker.run(nullptr, 1, *this, nullptr); });
        wait();
    }
    void wait() { assert(WaitForSingleObject(queried, 3000) == WAIT_OBJECT_0); }
};
void errorTest() {
    mixer::Worker worker;
    MockBackend backend{worker, {L"mock", L"Device", {}, {}, {{L"1", L"app", L"App", .2f, true}}}};
    backend.start();
    worker.send({L"mock", {L"1", L"gone"}, 65, false});
    backend.wait();
    // A clean callback snapshot must not overwrite the failed batch.
    SetEvent(worker.wake);
    backend.wait();
    worker.stop();
    assert(backend.reads == 3 && backend.writes == 1 && backend.readback == .65f);
    assert(!worker.read(true, L"mock").partial);
    auto result = worker.read();
    assert(result.partial && result.channels.back().mute);
    assert(!worker.read().partial);
}
void expansionTest(controls::Panel &p, const S &key) {
    auto find = [&]() -> Microsoft::WRL::ComPtr<controls::Expansion> {
        for (auto &row : p.rows)
            if (row.key == key)
                return controls::Expansion::attached(row.handle);
        return {};
    };
    auto provider = find();
    assert(provider);
    Microsoft::WRL::ComPtr<IUnknown> pattern;
    assert(provider->GetPatternProvider(UIA_ExpandCollapsePatternId, &pattern) == S_OK && pattern);
    ExpandCollapseState state{};
    assert(provider->get_ExpandCollapseState(&state) == S_OK && state == ExpandCollapseState_Collapsed);
    assert(provider->Expand() == S_OK);
    MSG message{};
    while (PeekMessageW(&message, p.window, WM_APP, WM_APP + 400, PM_REMOVE))
        DispatchMessageW(&message);
    assert(provider->Expand() == UIA_E_ELEMENTNOTAVAILABLE);
    auto expanded = find();
    assert(expanded && expanded->get_ExpandCollapseState(&state) == S_OK &&
           state == ExpandCollapseState_Expanded);
    assert(expanded->Collapse() == S_OK);
    while (PeekMessageW(&message, p.window, WM_APP, WM_APP + 400, PM_REMOVE))
        DispatchMessageW(&message);
    assert(find()->get_ExpandCollapseState(&state) == S_OK && state == ExpandCollapseState_Collapsed);
}
static HWND visibleButton;
static BOOL WINAPI mockVisible(HWND h) { return visibleButton == h; }
// Exercise the transient native controls without showing a window, registering
// an appbar, initializing an audio endpoint or touching the user's status store.
void hiddenTest() {
    HWND host =
        CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 400, 40, nullptr, nullptr, nullptr, nullptr);
    assert(host);
    controls::Panel p;
    p.init(host, {});
    for (auto h : {p.ai, p.speaker, HWND{}}) {
        visibleButton = h;
        assert(p.visibleTrigger(true, mockVisible) == h && p.visibleTrigger(false, mockVisible) == h);
    }
    struct GestureRecorder {
        std::vector<argos::Sound> calls;
        void control(argos::Sound action) { calls.push_back(action); }
    } recorder;
    for (int delta : {120, -120, 0})
        controls::volumeGesture(delta, recorder);
    assert((recorder.calls ==
            std::vector<argos::Sound>{argos::Sound::Up, argos::Sound::Down, argos::Sound::ToggleMute}));
    p.prepare(false);
    expansionTest(p, L"done");
    assert(p.window && !IsWindowVisible(p.window) && !p.rows.empty());
    auto original = p.window;
    auto child = p.rows.back().handle;
    auto gen = p.generation;
    p.close();
    p.close();
    assert(!IsWindow(original) && !IsWindow(child) && !p.font && !p.surface && p.rows.empty());
    p.prepare(true);
    assert(p.window && !p.worker && gen != p.generation);
    p.sound.endpoint = L"mock";
    p.sound.name = L"Test speakers";
    p.sound.channels = {{L"", L"", L"Master", .5f, true}, {L"1", L"app", L"App", .2f, false}};
    p.rebuild();
    auto slider = p.rows.back().handle;
    assert(SendMessageW(slider, TBM_GETPOS, 0, 0) == 20);
    assert(SendMessageW(slider, TBM_GETPAGESIZE, 0, 0) == 10);
    SendMessageW(p.window, controls::render, gen, 0);
    assert(IsWindow(slider) && !IsWindowVisible(p.window));
    // An unstarted worker is an isolated command mailbox.
    p.worker = std::make_unique<mixer::Worker>();
    SendMessageW(slider, TBM_SETPOS, TRUE, 31);
    SendMessageW(p.body, WM_HSCROLL, TB_THUMBTRACK, LPARAM(slider));
    SendMessageW(slider, TBM_SETPOS, TRUE, 55);
    SendMessageW(p.body, WM_HSCROLL, TB_ENDTRACK, LPARAM(slider));
    assert(p.worker->requests.size() == 1 && p.worker->requests.front().percent == 55);
    assert(p.worker->requests.front().members == std::vector<S>{L"1"});
    p.worker->latest.endpoint = L"replacement";
    p.worker->latest.error = L"No active apps";
    p.worker->partialFailure = true;
    p.receive();
    assert(p.sound.endpoint == L"replacement" && p.worker->requests.size() == 1);
    p.worker->latest.error.clear();
    p.receive();
    assert(p.sound.partial);
    auto retry = std::find_if(p.rows.begin(), p.rows.end(), [](auto &r) { return r.key == L"retry"; });
    assert(retry != p.rows.end());
    retry->click();
    assert(!p.sound.partial);
    p.close();
    assert(!IsWindow(slider) && !p.worker);
    for (int scenario : {0, 1, 2}) {
        p.prepare(true);
        p.sound.endpoint = L"mock";
        p.sound.channels = {{L"", L"", L"Master", .5f, true}, {L"1", L"app", L"App", .2f, true}};
        p.rebuild();
        auto track = p.rows.back().handle;
        p.worker = std::make_unique<mixer::Worker>();
        MockBackend backend{*p.worker, p.sound};
        backend.blockFirst = true;
        backend.start();
        SendMessageW(track, TBM_SETPOS, TRUE, 31);
        SendMessageW(p.body, WM_HSCROLL, TB_THUMBTRACK, LPARAM(track));
        SendMessageW(track, TBM_SETPOS, TRUE, 73);
        if (scenario == 2) {
            p.adjust(track, TB_THUMBTRACK, p.lastWrite + 1);
            assert(p.throttled.percent == 73);
        } else
            SendMessageW(p.body, WM_HSCROLL, TB_ENDTRACK, LPARAM(track));
        if (scenario == 0) {
            MSG key{track, WM_KEYDOWN, VK_ESCAPE};
            assert(p.key(key));
        } else
            p.close();
        assert(!p.worker && backend.writes == 1 && backend.reads == 2);
        assert(backend.readback == .73f && backend.device.channels.back().mute);
    }
    p.prepare(true);
    p.sound.endpoint = L"mock";
    p.sound.channels = {{L"1", L"app", L"App", .5f, true}, {L"2", L"app", L"App", .2f, false}};
    p.rebuild();
    expansionTest(p, L"app/expand");
    p.close();
    DestroyWindow(host);
}
int main() {
    statusTests();
    fileTests();
    mixerTests();
    errorTest();
    hiddenTest();
}
