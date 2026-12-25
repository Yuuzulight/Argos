#define NOMINMAX
#ifdef NDEBUG
#error Assertions required
#endif
#include "TilingIpc.h"
#include "appbar/Presentation.h"
#include <cassert>
#include <roapi.h>
using namespace argos;
using namespace argos::tiling;
constexpr auto g = Backend::GlazeWM, k = Backend::Komorebi, a = Backend::Auto,
               d = Backend::WindowsVirtualDesktop;
const std::string first =
    R"({"success":true,"data":{"workspaces":[{"name":"web","hasFocus":true},{"name":"dev","hasFocus":false}]}})";
const std::string second =
    R"({"success":true,"data":{"workspaces":[{"name":"web","hasFocus":false},{"name":"dev","hasFocus":true}]}})";
const std::string state =
    R"({"monitors":{"focused":1,"elements":[{},{"workspaces":{"focused":1,"elements":[{"name":null},{"name":"\u4e8c"}]}}]}})";
struct Fake : Channel {
    std::optional<std::string> glaze, komo;
    int calls = 0, closed = 0;
    std::optional<std::string> poll(Backend b) override {
        ++calls;
        return b == g ? glaze : komo;
    }
    void close() override { ++closed; }
};
void framing() {
    assert(upgrade("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: "
                   "Upgrade\r\nSec-WebSocket-Accept: s3pPLMBiTxaQ9kYGzzhZRbK+xOo=\r\n\r\n",
                   "dGhlIHNhbXBsZSBub25jZQ=="));
    assert(!upgrade("HTTP/1.1 101 OK\r\n\r\n", "key"));
    assert(masked(1, "Hello", 0x3d21fa37) == std::string("\x81\x85\x37\xfa\x21\x3d\x7f\x9f\x4d\x51\x58", 11));
    auto handshake = [](std::string connection, std::string extra = {}) {
        return upgrade("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: " +
                           connection + "\r\n" + extra +
                           "Sec-WebSocket-Accept: s3pPLMBiTxaQ9kYGzzhZRbK+xOo=\r\n\r\n",
                       "dGhlIHNhbXBsZSBub25jZQ==");
    };
    assert(handshake("keep-alive, \tuPgRaDe  , other"));
    assert(handshake("Upgrade\r\nConnection: keep-alive"));
    assert(!handshake("keep-alive, XUpgrade"));
    assert(!handshake("Upgrade", "sec-websocket-extensions: permessage-deflate\r\n"));
    assert(!handshake("Upgrade", "Sec-WebSocket-Protocol: chat\r\n"));

    Frames closing;
    std::vector<std::string> replies;
    auto reply = [&](unsigned op, std::string_view payload) {
        replies.push_back(masked(op, payload, 0x04030201));
        return true;
    };
    assert(closing.feed("\x88\x04\x03", reply) && replies.empty());
    assert(!closing.feed("\xe8ok\x81\x01z", reply));
    assert(!closing.feed(std::string("\x88\0", 2), reply));
    assert(replies.size() == 1 && replies[0] == std::string("\x88\x84\x01\x02\x03\x04\x02\xealo", 10));
    assert(!Frames{}.feed("\x88\x02\x03\xed", reply)); // reserved status 1005
    assert(!Frames{}.feed("\x88\x03\x03\xe8\xff", reply));
    assert(replies.size() == 1);
    assert(!Frames{}.feed(std::string("\x88\0", 2), reply));
    assert(replies.size() == 2 && replies.back() == std::string("\x88\x80\x01\x02\x03\x04", 6));
    Frames frames;
    std::vector<std::string> messages;
    auto receive = [&](unsigned op, std::string_view s) {
        messages.emplace_back(s);
        return op == 9 || op == 1;
    };
    std::string stream = "\x01\x02hi\x89\x01!\x80\x01?\x81\x01z";
    for (char c : stream)
        assert(frames.feed({&c, 1}, receive));
    assert((messages == std::vector<std::string>{"!", "hi?", "z"}));
    for (std::string bad :
         {"\x81\x81", "\x80\x01", "\x82\x01", "\x09\x01", "\x89\x7e", "\xc1\x01", "\x88\x01"}) {

        assert(!Frames{}.feed(bad, receive));
    }
    assert(!Frames{}.feed(std::string("\x81\x7f\0\0\0\0\0\x10\0\x01", 10), receive));
    assert(!Frames{}.feed(std::string("\x81\x7e\0\x01", 4), receive));
    assert(frames.feed(std::string("\x81\x7e\0\x7e", 4) + std::string(126, 'x'), receive));
    assert(messages.back().size() == 126);
    frames.fragmented = true;
    frames.partial.resize(limit);
    assert(!frames.feed("\x80\x01x", receive));
}
int main() {
    assert(SUCCEEDED(RoInitialize(RO_INIT_MULTITHREADED)));
    framing();
    Workspace many{std::vector<Text>(60, L"guid"), 58};
    WorkspaceMeasure desktops([&] { return many; });
    desktops.Update();
    auto full = desktops.ValueText();
    assert(WorkspaceLabel(many, full, 500, 600) == L"[59]");
    assert(WorkspaceLabel(many, full, 310, 280) == L"[59]");
    assert(WorkspaceLabel(many, full, 310, 320) == full);
    many.named = true;
    many.ids[58] = L"dev";
    assert(WorkspaceLabel(many, full, 500, 600) == L"[dev]");
    assert(classify(first) == Message::Snapshot);
    assert(classify(R"({"success":true,"data":{"subscriptionId":"abc"}})") == Message::Subscribed);
    assert(classify(R"({"subscriptionId":"abc","data":{"eventType":"focus_changed"}})") == Message::Event);
    assert(classify(R"({"success":false,"data":{}})") == Message::Invalid);
    assert(classify("{") == Message::Invalid);
    auto windows = live([] { return Workspace{{L"guid"}, 0}; }, [] { return d; });
    assert(windows()->ids.front() == L"guid");
    assert(backend("Auto") == a && backend("GlazeWM") == g && backend("Komorebi") == k &&
           backend("WindowsVirtualDesktop") == d && !backend("invalid"));
    for (auto b : {g, k}) {
        assert(!parse(b, "{") && !parse(b, "{}") && !parse(b, std::string(limit + 1, ' ')) &&
               !parse(b, "\xff"));
    }
    assert(!parse(g, first.substr(0, first.size() - 2)));
    assert(!parse(g, std::string(first).replace(first.find("false"), 5, "true")));
    assert(!parse(g, std::string(first).replace(first.rfind("true"), 4, "false")));
    assert(!parse(k, std::string(state).replace(state.find(":1"), 2, ":2")));
    assert(!parse(k, std::string(state).replace(state.rfind(":1"), 2, ":0.5")));
    auto named = parse(k, "{\"state\":" + state + "}");
    assert(named && named->active == 1 && named->ids[0] == L"1" && named->ids[1] == L"\u4e8c");
    Provider p;
    Fake f;
    WorkspaceMeasure w([&]() -> std::optional<Workspace> {
        if (p.latest)
            return p.latest;
        return Workspace{{L"guid"}, 0};
    });
    p.tick(f, a, 0);
    w.Update();
    assert(f.calls == 2 && w.ValueText() == L"[1]");
    f.glaze = first;
    p.tick(f, a, 499);
    assert(f.calls == 2);
    p.tick(f, a, 500);
    w.Update();
    assert(w.ValueText() == L"[web] dev");
    Presentation view;
    view.mode = Indicators::Dots;
    view.update(unsigned(w.sample()->active), false, {});
    assert(view.indicator(0).width == 24);
    f.glaze = second;
    p.tick(f, a, 600);
    w.Update();
    assert(w.ValueText() == L"web [dev]");
    view.update(unsigned(w.sample()->active), false, {});
    view.frame(200);
    assert(view.indicator(1).width == 24 && view.indicator(0).width == 7);
    view.mode = Indicators::Kanji;
    assert(view.indicator(1).label == L'\u4e8c' && view.indicator(1).emphasis == 1);
    f.glaze = "";
    p.tick(f, a, 700);
    assert(p.latest->active == 1);
    f.glaze = "bad";
    f.komo = state;
    p.tick(f, a, 800);
    assert(p.connected == k);
    p.tick(f, d, 900);
    assert(!p.latest && f.closed == 4);
    f.komo.reset();
    p.tick(f, k, 1000);
    assert(!p.latest && p.retry == 1500);
    for (int i = 0; i < 10; ++i)
        p.tick(f, k, p.retry);
    assert(p.delay == 30000);
    RoUninitialize();
}
