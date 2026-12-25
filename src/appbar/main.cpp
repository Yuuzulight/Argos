#define NOMINMAX
#include "AppBar.h"
#include "backdrop/Backdrop.h"
#include "measures/Desktop.h"
#include <windowsx.h>
#include <shellscalingapi.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <uxtheme.h>
#include <array>

namespace {
using namespace argos;
using Microsoft::WRL::ComPtr;
constexpr UINT refresh = WM_APP + 124;
struct Pill {
    RECT bounds;
    Measure *measure;
    Text label;
    SessionControl transport;
};
struct Clock : Measure {
    Text label;
    void Update() override {
        SYSTEMTIME time{};
        GetLocalTime(&time);
        wchar_t buf[16]{};
        swprintf_s(buf, L"%02u:%02u", unsigned(time.wHour), unsigned(time.wMinute));
        label = buf;
    }
    Text ValueText() const override { return label; }
    double ValueFraction() const override { return 0; }
};
struct Bar {
    HWND hwnd{};
    std::unique_ptr<AppBar> bar;
    Layer layer = Layer::AlwaysOnTop;
    Material material = Material::Acrylic;
    Finish finish{};
    Geometry geometry{};
    float scale = 1;
    UINT restart = RegisterWindowMessageW(L"TaskbarCreated");
    ComPtr<IDWriteFactory> write;
    ComPtr<ID2D1Factory> factory;
    ComPtr<IDWriteTextFormat> font;
    std::array<std::unique_ptr<Measure>, 7> sources{
        std::make_unique<Clock>(),     DesktopMeasure("Workspace"), DesktopMeasure("ActiveWindow"),
        DesktopMeasure("AudioVolume"), DesktopMeasure("Battery"),   DesktopMeasure("Network"),
        DesktopMeasure("Media")};
    std::vector<Pill> pills, painted;
    bool arranging = false;
    DWRITE_TEXT_METRICS metrics(const Text &text) {
        ComPtr<IDWriteTextLayout> layout;
        DWRITE_TEXT_METRICS result{};
        if (SUCCEEDED(write->CreateTextLayout(text.data(), UINT32(text.size()), font.Get(), 65536, 4096,
                                              &layout)))
            layout->GetMetrics(&result);
        return result;
    }
    bool arrange() {
        if (arranging)
            return true;
        arranging = true;
        struct Reset {
            bool &flag;
            ~Reset() { flag = false; }
        } reset{arranging};
        MONITORINFO info{sizeof(info)};
        auto primary = PrimaryMonitor(MonitorFromPoint);
        if (!primary || !GetMonitorInfoW(primary, &info))
            return false;
        UINT dpiX{}, dpiY{};
        if (FAILED(GetDpiForMonitor(primary, MDT_EFFECTIVE_DPI, &dpiX, &dpiY)))
            dpiX = GetDpiForSystem();
        scale = dpiX / 96.f;
        DWORD percent = 100, bytes = sizeof(percent);
        if (RegGetValueW(HKEY_CURRENT_USER, LR"(Software\Microsoft\Accessibility)", L"TextScaleFactor",
                         RRF_RT_REG_DWORD, nullptr, &percent, &bytes) != ERROR_SUCCESS)
            percent = 100;
        font.Reset();
        if (FAILED(write->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_MEDIUM,
                                           DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                           14.f * std::clamp<DWORD>(percent, 100, 225) / 100.f, L"en-us",
                                           &font)))
            return false;
        font->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        font->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        geometry = Layout(scale, metrics(L"Ag").height * scale);
        finish = Backdrop(hwnd, material);
        if (!bar->reserve(info.rcMonitor, geometry.reservation(), layer, primary))
            return false;
        update();
        return true;
    }
    void update() {
        RECT client{};
        GetClientRect(hwnd, &client);
        auto g = geometry;
        int left = g.side, right = client.right - g.side;
        std::vector<Pill> next;
        HRGN mask = CreateRectRgn(0, 0, 0, 0);
        for (size_t i = 0; i < sources.size(); ++i) {
            auto *source = sources[i].get();
            source->Update();
            Text label = source->ValueText();
            if (label == L"Unavailable")
                continue;
            if (i == 2 || i == 6)
                label = Ellipsize(label, [this](const Text &s) { return metrics(s).width; });
            int width = int(std::ceil(metrics(label).width * scale)) + 2 * g.padding;
            if (width > right - left)
                continue;
            int x = (i == 1 || i == 2) ? left : right - width;
            if ((i == 1 || i == 2))
                left += width + g.gap;
            else
                right -= width + g.gap;
            RECT r{x, g.margin, x + width, g.margin + g.height};
            auto media = dynamic_cast<MediaMeasure *>(source);
            next.push_back({r, source, label, media ? media->binding() : SessionControl{}});
            HRGN shape =
                CreateRoundRectRgn(r.left, r.top, r.right + 1, r.bottom + 1, g.height, g.height);
            CombineRgn(mask, mask, shape, RGN_OR);
            DeleteObject(shape);
        }
        pills.swap(next);
        if (!SetWindowRgn(hwnd, mask, FALSE))
            DeleteObject(mask);
        InvalidateRect(hwnd, nullptr, FALSE);
    }
    static D2D1_COLOR_F systemColor(int index) {
        auto c = GetSysColor(index);
        return D2D1::ColorF(GetRValue(c) / 255.f, GetGValue(c) / 255.f, GetBValue(c) / 255.f);
    }
    bool draw(HDC dc, RECT bounds) {
        ComPtr<ID2D1DCRenderTarget> target;
        auto props = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_SOFTWARE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
        if (FAILED(factory->CreateDCRenderTarget(&props, &target)) ||
            FAILED(target->BindDC(dc, &bounds)))
            return false;
        ComPtr<ID2D1SolidColorBrush> brush;
        if (FAILED(target->CreateSolidColorBrush(D2D1::ColorF(0xffffff), &brush)))
            return false;
        target->BeginDraw();
        target->Clear(D2D1::ColorF(0, 0.f));
        target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        auto ink = finish.contrast ? systemColor(COLOR_WINDOWTEXT) : D2D1::ColorF(0xf3f6ff);
        for (auto &p : pills) {
            auto r = p.bounds;
            float radius = geometry.radius() - .5f;
            auto shape = D2D1::RoundedRect(
                D2D1::RectF(r.left + .5f, r.top + .5f, r.right - .5f, r.bottom - .5f), radius, radius);
            brush->SetColor(finish.contrast ? systemColor(COLOR_WINDOW) : Tint(finish.alpha));
            target->FillRoundedRectangle(shape, brush.Get());
            brush->SetColor(finish.contrast ? ink : D2D1::ColorF(0xe1edff, .42f));
            target->DrawRoundedRectangle(shape, brush.Get(), 1.f);
            brush->SetColor(ink);
            target->SetTransform(D2D1::Matrix3x2F::Scale(scale, scale));
            target->DrawText(p.label.c_str(), UINT32(p.label.size()), font.Get(),
                             D2D1::RectF((r.left + geometry.padding) / scale, r.top / scale,
                                         r.right / scale, r.bottom / scale),
                             brush.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
            target->SetTransform(D2D1::Matrix3x2F::Identity());
        }
        return SUCCEEDED(target->EndDraw());
    }
    void paint() {
        PAINTSTRUCT ps{};
        HDC dest = BeginPaint(hwnd, &ps);
        RECT r{};
        GetClientRect(hwnd, &r);
        HDC dc{};
        auto buffer = BeginBufferedPaint(dest, &r, BPBF_TOPDOWNDIB, nullptr, &dc);
        bool ok = draw(buffer ? dc : dest, r);
        if (buffer)
            ok = SUCCEEDED(EndBufferedPaint(buffer, ok)) && ok;
        // A timer may have sampled a new player before WM_PAINT runs.
        if (ok)
            painted = pills;
        EndPaint(hwnd, &ps);
    }
    void action(UINT msg, WPARAM keys, LPARAM pos) {
        POINT pt{GET_X_LPARAM(pos), GET_Y_LPARAM(pos)};
        if (msg == WM_MOUSEWHEEL)
            ScreenToClient(hwnd, &pt);
        for (auto &p : painted)
            if (PtInRect(&p.bounds, pt)) {
                int wheel = msg == WM_MOUSEWHEEL ? GET_WHEEL_DELTA_WPARAM(keys) : 0;
                if (auto audio = dynamic_cast<AudioVolumeMeasure *>(p.measure))
                    audio->control(wheel ? wheel > 0 ? Sound::Up : Sound::Down : Sound::ToggleMute);
                if (p.transport)
                    p.transport(wheel ? wheel > 0 ? Transport::Next : Transport::Prev
                                      : Transport::PlayPause);
                break;
            }
    }
};
LRESULT CALLBACK procedure(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    auto self = reinterpret_cast<Bar *>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (!self)
        return DefWindowProcW(h, msg, wp, lp);
    if (msg == self->restart) {
        self->bar->explorerRestarted();
        PostMessageW(h, refresh, 0, 0);
        return 0;
    }
    switch (msg) {
    case AppBar::callback:
        if (wp == ABN_POSCHANGED && !self->arranging)
            PostMessageW(h, refresh, 0, 0);
        return 0;
    case WM_DPICHANGED:
    case WM_DISPLAYCHANGE:
    case WM_SETTINGCHANGE:
    case WM_THEMECHANGED:
    case WM_DWMCOMPOSITIONCHANGED:
        if (!self->arranging || msg == WM_DPICHANGED || msg == WM_DISPLAYCHANGE)
            PostMessageW(h, refresh, 0, 0);
        return 0;
    case refresh:
        if (!self->arrange())
            DestroyWindow(h);
        return 0;
    case WM_TIMER:
        self->update();
        return 0;
    case WM_MOUSEWHEEL:
    case WM_LBUTTONUP:
        self->action(msg, wp, lp);
        return 0;
    case WM_RBUTTONUP:
        DestroyWindow(h);
        return 0;
    case WM_PAINT:
        self->paint();
        return 0;
    case WM_DESTROY:
        SetWindowLongPtrW(h, GWLP_USERDATA, 0);
        self->bar.reset();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
} // namespace
int APIENTRY wWinMain(HINSTANCE instance, HINSTANCE, PWSTR args, int) {
    Bar b;
    Text flags = args;
    if (flags.find(L"--normal") != Text::npos)
        b.layer = Layer::Normal;
    if (flags.find(L"--bottom") != Text::npos)
        b.layer = Layer::DesktopBottom;
    if (flags.find(L"--mica") != Text::npos)
        b.material = Material::Mica;
    if (flags.find(L"--solid") != Text::npos)
        b.material = Material::None;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown **>(b.write.GetAddressOf()))) ||
        FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, b.factory.GetAddressOf())))
        return 1;
    WNDCLASSW wc{};
    wc.hInstance = instance;
    wc.lpfnWndProc = procedure;
    wc.lpszClassName = L"ArgosPills";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    if (!RegisterClassW(&wc))
        return 1;
    b.hwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, L"Argos", WS_POPUP,
                             0, 0, 1, 1, nullptr, nullptr, instance, nullptr);
    if (!b.hwnd)
        return 1;
    b.bar = std::make_unique<AppBar>(b.hwnd);
    SetWindowLongPtrW(b.hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&b));
    if (!b.arrange())
        return 1;
    BufferedPaintInit();
    ShowWindow(b.hwnd, SW_SHOWNOACTIVATE);
    SetTimer(b.hwnd, 1, 1000, nullptr);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    BufferedPaintUnInit();
    return 0;
}
