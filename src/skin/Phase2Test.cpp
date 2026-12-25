#define NOMINMAX
#include "a11y/WidgetProvider.h"
#include "skin/Skin.h"
#include "theme/Theme.h"
#include <cassert>
#include <cmath>
#include <filesystem>
#include <fstream>

#ifdef NDEBUG
#error Release tests require assertions
#endif

using namespace argos;
namespace fs = std::filesystem;

double luminance(std::string color)
{
    assert(color.size() == 8 && color.substr(0, 2) == "FF");
    auto channel = [&](int offset) {
        double c = std::stoi(color.substr(offset, 2), nullptr, 16) / 255.;
        return c <= 0.04045 ? c / 12.92 : std::pow((c + .055) / 1.055, 2.4);
    };
    return .2126 * channel(2) + .7152 * channel(4) + .0722 * channel(6);
}

void colors()
{
    assert(themes.size() == 4);
    for (auto &[name, vars] : themes)
    {
        for (auto bg : {"bg", "surface"})
            for (auto fg : {"text", "muted", "accent", "danger", "border"})
            {
                double ratio = (luminance(vars.at(fg)) + .05) / (luminance(vars.at(bg)) + .05);
                assert(ratio >= ((std::string(fg) == "text" || std::string(fg) == "muted") ? 4.5 : 3.0));
            }
    }
    Tokens vars = {{"a", "@b"}, {"b", "@c"}, {"c", "ok"}};
    assert(Expand("@a / @b @missing", vars) == "ok / ok @missing");
    vars["c"] = "@a";
    assert(!Expand("@a", vars));
    vars["c"] = "@c@c";
    assert(!Expand("@c", vars));
    assert(Preset("Tokyo Night", true) == themes.at("High Contrast"));
}

void layout()
{
    std::vector<Box> items = {{20, 10}, {4, 0, 0, 0, true}, {30, 20}};
    auto b = Arrange(items, true, 3, 5, Align::Center);
    assert(b.w == 70 && b.h == 30 && items[0].y == 10 && items[2].x == 35);
    Arrange(items, true, 3, 5, Align::Stretch, {100, 50});
    assert(items[1].w == 34 && items[0].h == 40 && items[2].x == 65);
    items = {{10, 20}, {0, 4, 0, 0, true}, {20, 30}};
    b = Arrange(items, false, 3, 5, Align::End);
    assert(b.h == 70 && b.w == 30 && items[0].x == 15 && items[2].y == 35);
    Arrange(items, false, 3, 5, Align::Start, {0, 100});
    assert(items[1].h == 34 && items[0].x == 5 && items[2].y == 65);
    items.clear();
    assert(Arrange(items, false, 9, 3, Align::Start).h == 6);
}

void keyboard()
{
    Controls c;
    assert(c.key(VK_LEFT, false, 0) == Controls::Move && c.dx == -1);
    assert(c.key(VK_DOWN, true, 0) == Controls::Move && c.dy == 10);
    c.key('L', false, 0);
    assert(c.locked && c.key(VK_UP, true, 0) == Controls::None);
    assert(c.key(VK_APPS, false, 0) == Controls::Menu && c.key(VK_F10, true, 0) == Controls::Menu);
    assert(c.key(VK_SPACE, false, 0) == Controls::None);
    c.key(VK_TAB, true, 3);
    assert(c.focus == 2 && c.key(VK_RETURN, false, 3) == Controls::Invoke);
    c.key(VK_TAB, false, 3);
    assert(c.focus == 0 && c.key(VK_SPACE, false, 3) == Controls::Invoke);
}

struct Mock : Provider
{
    Preferences p{true, false, 1.5f};
    Preferences read() const override
    {
        return p;
    }
};

void fixture()
{
    auto dir = fs::temp_directory_path() / ("ArgosTest" + std::to_string(GetCurrentProcessId()));
    assert(fs::create_directory(dir));
    assert(fs::create_directory(dir / "Card"));
    auto path = dir / "Card" / "skin.ini";
    std::ofstream(dir / "theme.ini") << "[Theme]\nPreset=Tokyo Night\nspace=7\nalias=@space\nalignment=Sideways\n";
    std::ofstream(path)
        << "[Widget]\nLayout=VStack\nGap=@alias\nBackground=zzzzzzzz\n"
           "OnClick=copy-text:hello\nOnMiddleClick=toggle-lock\nOnScrollUp=reload-skin\nOnScrollDown=cmd.exe\n"
           "ClickThrough=yesplease\nAutoSize=maybe\nAlign=@alignment\n"
           "[gap]\nMeter=Spacer\nH=10\nOnClick=reload-skin:calc\n[gap2]\nMeter=Spacer\nH=5\n";
    Mock mock;
    D2DContext context; // factories only, no render target or window
    auto result = LoadSkin(path.wstring(), context, mock);
    assert(result.skin && result.diagnostics.size() == 6);
    auto d = result.diagnostics.front();
    assert(d.file == path.wstring() && d.line == 4 && d.key == "Background" && !d.fatal);
    auto checkWarning = [&](size_t index, int line, const char *key, const char *reason) {
        auto &warning = result.diagnostics.at(index);
        assert(warning.file == path.wstring() && !warning.fatal && warning.line == line && warning.key == key);
        assert(warning.reason.find(reason) != std::string::npos);
    };
    checkWarning(1, 8, "OnScrollDown", "action");
    checkWarning(2, 9, "ClickThrough", "boolean");
    checkWarning(3, 10, "AutoSize", "boolean");
    checkWarning(4, 11, "Align", "alignment");
    checkWarning(5, 15, "OnClick", "action");
    auto &skin = *result.skin;
    assert(skin.actions[3].empty() && skin.meters.at(0)->actions[0].empty());
    assert(!skin.widget.clickThrough && skin.align == Align::Start && skin.frame.h == 0);
    assert(skin.prefs.reduced && skin.prefs.scale == 1.5f && skin.layout(context).h == 22);
    assert(skin.prefs.hoverDurationMs() == 0);
    Preferences normal{false, false, 1};
    assert(normal.hoverDurationMs() > 0);
    Registry registry;
    int calls = 0;
    registry.callbacks["copy-text"] = [&](auto s) {
        assert(s == "hello");
        ++calls;
    };
    registry.callbacks["toggle-lock"] = registry.callbacks["reload-skin"] = [&](auto) { ++calls; };
    for (int i = 0; i < 4; ++i)
        assert(registry.dispatch(skin.actions[i]) == (i < 3));
    assert(!registry.dispatch("reload-skin:calc") && calls == 3);
    mock.p = {false, true, 1};
    auto high = LoadSkin(path.wstring(), context, mock);
    assert(high.skin && high.skin->prefs.high && !high.skin->prefs.reduced && high.skin->background.r == 0);
    std::ofstream(path) << "[Widget]\nBroken\n";
    auto bad = LoadSkin(path.wstring(), context, mock);
    assert(!bad.skin && bad.diagnostics.back().key == "Broken" && bad.diagnostics.back().line == 2);
    std::ofstream(path) << "[Widget]\n[Bad]\nMeter=Text\nMeasureName=missing\n";
    bad = LoadSkin(path.wstring(), context, mock);
    assert(!bad.skin && bad.diagnostics.back().key == "MeasureName" && bad.diagnostics.back().line == 4);
    std::ofstream(path) << "[Widget]\nX=42\nY=63\n";
    auto fixed = LoadSkin(path.wstring(), context, mock);
    assert(fixed.skin && fixed.skin->frame.w == 260 && fixed.skin->widget.x == 42 && !fixed.skin->stack);
    // Exercise v1.1 meters in a themed stack without a render target or GPU measure.
    mock.p = {false, false, 1};
    std::ofstream(path) << "[Widget]\nLayout=HStack\nGap=2\n"
                           "[Time]\nMeasure=Clock\nFormat=%Y\n"
                           "[Panel]\nMeter=RoundRect\nW=10\nH=20\nBorderColor=@border\nBorderWidth=1\nCornerRadius="
                           "4\nOnClick=toggle-lock\n"
                           "[History]\nMeter=Sparkline\nMeasureName=Time\nSamples=10\nStrokeWidth=1\nW=50\nH=20\n"
                           "[Dial]\nMeter=Ring\nMeasureName=Time\nW=20\nH=20\n";
    auto combined = LoadSkin(path.wstring(), context, mock);
    assert(combined.skin && combined.diagnostics.empty());
    combined.skin->UpdateMeasures();
    assert(combined.skin->layout(context).w == 84);
    assert(combined.skin->meters.at(0)->actions[0] == "toggle-lock");
    assert(combined.skin->meters.at(2)->m_bounds.left == 64);
    fs::remove(path);
    fs::remove(dir / "theme.ini");
    fs::remove(dir / "Card");
    fs::remove(dir);
}
static int posts;
static WPARAM ticket;
static BOOL WINAPI RecordPost(HWND hwnd, UINT message, WPARAM w, LPARAM l)
{
    assert(hwnd == HWND_MESSAGE && message == invokeWidget && l == 0);
    ++posts;
    ticket = w;
    return TRUE;
}
void automation()
{
    auto p = Microsoft::WRL::Make<WidgetProvider>(HWND_MESSAGE, L"Card", true, &RecordPost);
    assert(p->get_ProviderOptions(nullptr) == E_POINTER);
    assert(p->GetPatternProvider(UIA_InvokePatternId, nullptr) == E_POINTER);
    assert(p->GetPropertyValue(UIA_NamePropertyId, nullptr) == E_POINTER);
    assert(p->get_HostRawElementProvider(nullptr) == E_POINTER);
    ComPtr<IUnknown> pattern;
    assert(p->GetPatternProvider(UIA_InvokePatternId, &pattern) == S_OK && pattern);
    ComPtr<IInvokeProvider> invoke;
    assert(pattern.As(&invoke) == S_OK);
    assert(invoke->Invoke() == S_OK && posts == 1 && p->accepts(ticket));
    auto next = Microsoft::WRL::Make<WidgetProvider>(HWND_MESSAGE, L"New", true, &RecordPost);
    assert(!next->accepts(ticket));
    p->detach();
    p->detach();
    ProviderOptions options{};
    VARIANT v;
    ComPtr<IRawElementProviderSimple> host;
    assert(!p->accepts(ticket));
    assert(p->get_ProviderOptions(&options) == UIA_E_ELEMENTNOTAVAILABLE);
    assert(p->GetPropertyValue(UIA_NamePropertyId, &v) == UIA_E_ELEMENTNOTAVAILABLE && v.vt == VT_EMPTY);
    assert(p->get_HostRawElementProvider(&host) == UIA_E_ELEMENTNOTAVAILABLE && !host);
    assert(p->GetPatternProvider(UIA_InvokePatternId, &pattern) == UIA_E_ELEMENTNOTAVAILABLE && !pattern);
    p.Reset();
    assert(invoke->Invoke() == UIA_E_ELEMENTNOTAVAILABLE && posts == 1);
    auto passive = Microsoft::WRL::Make<WidgetProvider>(HWND_MESSAGE, L"Text", false, &RecordPost);
    assert(passive->GetPatternProvider(UIA_InvokePatternId, &pattern) == S_OK && !pattern);
    assert(passive->Invoke() == UIA_E_NOTSUPPORTED && posts == 1);
}
int main()
{
    automation();
    colors();
    layout();
    keyboard();
    fixture();
}
