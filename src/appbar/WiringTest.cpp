#define NOMINMAX
#ifdef NDEBUG
#error Assertions required
#endif
#include "Presentation.h"
#include "measures/PassiveStats.h"
#include "drawers/LiveData.h"
#include "theme/LiveTheme.h"
#include <cassert>

using namespace argos;

double luminance(const std::string &hex) {
    auto channel = [&](int pos) {
        double c = std::stoi(hex.substr(pos, 2), nullptr, 16) / 255.;
        return c <= .04045 ? c / 12.92 : std::pow((c+.055)/1.055, 2.4);
    };
    return .2126*channel(2) + .7152*channel(4) + .0722*channel(6);
}

void delayedReopen(bool replacement) {
    drawers::LocalMedia local;
    drawers::LiveData data;
    drawers::PresentedMedia actions;
    int oldCalls = 0, newCalls = 0, opens = 0;
    Media a{L"A", L"", Playback::Playing, 5, 100,
            [&](Transport) { ++oldCalls; return true; },
            [&](int64_t) { ++oldCalls; return true; }};
    Media b{L"B", L"", Playback::Paused, 0, 60,
            [&](Transport t) { ++newCalls; return t == Transport::Next; },
            [&](int64_t seconds) { ++newCalls; return seconds == 30; }};
    using Cache = std::optional<Media>;
    auto first = std::make_shared<Cache>(a);
    auto second = std::make_shared<Cache>();
    auto create = [&]() -> Read<Media> {
        auto cache = ++opens == 1 ? first : second;
        return [cache] { return *cache; };
    };
    auto paint = [&] {
        local.sample(data, create);
        actions.commit(data, true);
    };
    auto disabled = [&] {
        assert(data.media.title.empty() && !data.send && !data.seekSeconds);
        for (int i = 0; i < 3; ++i) assert(!actions.invoke(i));
        assert(!actions.seek(.5) && oldCalls == 0 && newCalls == 0);
    };
    paint();
    assert(data.media.title == L"A" && data.send && data.seekSeconds);
    local.close(data, actions);
    assert(first.use_count() == 1);
    disabled();
    paint();
    disabled();
    *first = a; // The old request completes after reopen.
    paint();
    disabled();
    *second = replacement ? Cache{b} : Cache{};
    paint();
    assert(opens == 2);
    if (replacement) {
        assert(data.media.title == L"B" && actions.invoke(2) && actions.seek(.5));
        assert(newCalls == 2 && oldCalls == 0);
    } else disabled();
}

int main() {
    delayedReopen(true);
    delayedReopen(false);
    ManagerV2Model model;
    auto file = std::filesystem::temp_directory_path() /
        (L"argos-wiring-" + std::to_wstring(GetCurrentProcessId()) + L".ini");
    assert(model.appearance(4, 100, 100, 0) && model.apply(file));
    ManagerV2Model bar;
    assert(bar.load(file) && bar.applied().theme == 4);
    std::filesystem::remove(file);
    int calls = 0;
    chroma::RGBA pixel{230, 100, 140};
    LiveTheme theme{[&] { ++calls; return chroma::extract(&pixel, 1); }};
    auto first = theme.tokens(bar.applied().theme, false);
    theme.notify(WM_SETTINGCHANGE, SPI_GETDESKWALLPAPER);
    assert(theme.tokens(4, false) == first && calls == 1);
    pixel = {10, 190, 90};
    theme.notify(WM_SETTINGCHANGE, SPI_SETDESKWALLPAPER);
    assert(theme.tokens(4, true).at("bg") == "FF000000" && calls == 1);
    auto second = theme.tokens(4, false);
    assert(calls == 2 && theme.preview(4, false).background == (std::stoul(second.at("bg"), nullptr, 16) & 0xffffff));
    appliedTheme = second;
    for (auto key : {"bg","surface","border","text","muted","accent","accent_soft"}) {
        assert(first.at(key) != second.at(key));
        assert(Expand(std::string("@")+key, Preset("", false)) == second.at(key));
    }
    assert(Preset("", true).at("text") == "FFFFFFFF");
    for (auto &palette : {first, second})
        for (auto key : {"text","muted","accent"})
            assert((luminance(palette.at("bg"))+.05)/(luminance(palette.at(key))+.05) >=
                   (std::string(key) == "accent" ? 3. : 4.5));

    Presentation view;
    assert(view.mode == Indicators::Numbers && view.layout(1, 16).margin == 8);
    view.configure(L"--notch --dots");
    assert(view.layout(2, 32).reservation() == 60 && view.mode == Indicators::Dots);
    auto pts = outline(20, 100, 2);
    assert(pts.front().x == 20 && pts.front().y == 0 && pts.back().x == 260);
    assert(pts[16].x == 40 && pts[16].y == 20 && pts[33].y == 60);
    assert(pts[8].x > 30 && pts[8].y < 10);
    for (auto gate : {chrome::Motion{true,false}, chrome::Motion{false,true}}) {
        view.update(2, true, {});
        view.frame(60);
        assert(view.animating() && view.indicator(2).width > 7 && view.indicator(2).width < 24);
        auto wave = view.vinyl.heights();
        auto angle = view.vinyl.degrees();
        view.update(0, true, gate);
        assert(!view.animating() && view.indicator(0).width == 24 && view.indicator(2).width == 7);
        view.frame(300);
        assert(view.vinyl.heights() == wave && view.vinyl.degrees() == angle);
        view.update(0, false, {});
        view.frame(300);
        assert(view.vinyl.heights() == wave && !view.animating());
    }
    view.configure(L"--kanji");
    assert(!view.sculpted);
    for (unsigned i = 0; i < 5; ++i)
        assert(view.indicator(i).label == L"\u4e00\u4e8c\u4e09\u56db\u4e94"[i]);

    drawers::DrawerController drawer;
    drawers::DrawerLayout layout{};
    drawers::DrawerAccess access;
    assert(drawer.key(VK_RETURN, 10, false));
    auto refresh = [&](std::optional<bool> high, std::optional<bool> animations, float scale = 1) {
        access.refresh(layout, drawer, drawers::Kind::Media, {10,0,80,30}, {0,0,800,200},
                       scale, false, false, high, animations);
        assert(drawer.open);
    };
    refresh(false, true);
    assert(layout.shadowAlpha > 0 && !access.reduced && drawer.opacity(20, access.reduced) < 1);
    layout.wheel(20);
    refresh(true, true, 2);
    assert(access.contrast && !layout.shadowAlpha && layout.scroll == 20 && layout.maxScroll > 200);
    refresh(false, false);
    assert(!access.contrast && layout.shadowAlpha > 0 && access.reduced);
    assert(drawer.opacity(20, access.reduced) == 1 && drawer.offset(20, access.reduced, false) == 0);
    refresh(false, true);
    assert(!access.reduced && drawer.opacity(21, access.reduced) == 1);
    refresh({}, true);
    assert(access.contrast && !layout.shadowAlpha && access.reduced);
    refresh(false, {});
    assert(!layout.shadowAlpha && access.reduced);
    refresh(false, true);
    assert(layout.shadowAlpha > 0 && !access.reduced);

    PassiveStats stats;
    assert(!stats.read(0, 0));
    stats.receive(0, 0, 10);
    stats.receive(1, 82, 11);
    stats.receive(1, 101, 12);
    stats.receive(8, 80, 12);
    assert(stats.read(0, 12) == 0 && stats.read(1, 12) == 82);
    stats.receive(1, -1, 13);
    assert(!stats.read(1, 13) && !stats.read(0, 5011));
    constexpr ULONGLONG sampled = 0x1fffffffeULL;
    auto late = StatsMessage::pack(true, 81, sampled);
    stats.deliver(late.header, late.low, sampled + 5001);
    assert(!stats.read(1, sampled + 5001));
    auto fresh = StatsMessage::pack(false, 92, sampled);
    stats.deliver(fresh.header, fresh.low, sampled + 4999);
    assert(stats.read(0, sampled + 5000) == 92 && !stats.read(0, sampled + 5001));
    drawers::LiveData next;
    next.system.percent = {0, {}, 60, 45, {}};
    std::vector<Transport> sent;
    Media song{L"track", L"artist", Playback::Playing, 90, 120,
        [&](Transport action) { sent.push_back(action); return true; }};
    std::vector<int64_t> seeks;
    song.seekSeconds = [&](int64_t seconds) { seeks.push_back(seconds); return true; };
    next.bind(song);
    song.seekSeconds = {};
    song.state = Playback::Paused;
    auto painted = next;
    int replacement = 0;
    song.send = [&](Transport) { ++replacement; return false; };
    song.track = L"new";
    next.bind(song);
    assert(painted.media.title == L"track" && painted.media.artist == L"artist");
    assert(painted.media.duration == 120 && painted.media.elapsed == 90);
    assert(painted.system.value(0) == "0 %" && painted.system.value(1) == "Unavailable");
    assert(painted.system.value(2) == "60 %" && painted.system.value(3) == "45 %");
    assert(painted.system.value(4) == "Unavailable");
    for (int i = 0; i < 3; ++i) assert(painted.invoke(i));
    assert((sent == std::vector<Transport>{Transport::Prev, Transport::PlayPause, Transport::Next}));
    assert(!painted.invoke(3) && !replacement);
    drawers::PresentedMedia actions;
    actions.commit(painted, true);
    assert(actions.invoke(1) && sent.size() == 4);
    sent.clear();
    actions.commit(next, false);
    assert(painted.timeline() == L"Playing   1:30 / 2:00");
    assert(next.timeline() == L"Paused   1:30 / 2:00");
    assert(drawers::formatTime(3605) == L"1:00:05" && drawers::formatTime(-1) == L"0:00");
    assert(actions.seek(-1) && actions.seek(.25) && actions.seek(2));
    assert(!actions.seek(NAN) && (seeks == std::vector<int64_t>{0, 30, 120}));
    for (int i = 0; i < 3; ++i) assert(actions.invoke(i));
    assert((sent == std::vector<Transport>{Transport::Prev, Transport::PlayPause, Transport::Next}));
    assert(replacement == 0);
    actions.commit(next, true);
    assert(!actions.invoke(1) && replacement == 1);
    assert(!actions.seek(.5));
    actions.reset();
    actions.commit(painted, false);
    for (int i = 0; i < 3; ++i) assert(!actions.invoke(i));
    assert(sent.size() == 3 && replacement == 1);
    next.bind({});
    actions.commit(next, true);
    assert(!actions.seek(.5) && next.timeline() == L"No session   --:-- / --:--");
    assert(!next.invoke(1) && next.media.title.empty() && replacement == 1);
}
