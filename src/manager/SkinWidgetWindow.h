#pragma once
#include "a11y/WidgetProvider.h"
#include "engine/LayeredWindow.h"
#include "skin/Skin.h"
#include <cmath>
#include <optional>
#include <windowsx.h>

namespace argos
{
inline constexpr UINT widgetRequest = WM_APP + 77;
class SkinWidgetWindow : public LayeredWindow
{
    std::unique_ptr<Skin> skin;
    bool paused = false;
    Controls controls;
    Registry registry;
    ComPtr<WidgetProvider> provider;
    std::vector<int> stops;
    ULONGLONG hoverStart = 0;
    static constexpr UINT_PTR hoverTimer = 2;
    int hover = -1, down = -1;
    bool moved = false;
    Bindings &actions(int i)
    {
        return i == 0 ? skin->actions : skin->meters[i - 1]->actions;
    }
    D2D1_RECT_F bounds(int i)
    {
        return i == 0 ? D2D1::RectF(0, 0, m_widthPx * 96.f / Dpi(), m_heightPx * 96.f / Dpi())
                      : skin->meters[i - 1]->m_bounds;
    }
    int hit(POINT p, int event = -1)
    {
        float x = p.x * 96.f / Dpi(), y = p.y * 96.f / Dpi();
        for (int i = int(skin->meters.size()); i >= 0; --i)
        {
            auto r = bounds(i);
            if (x < r.left || x >= r.right || y < r.top || y >= r.bottom)
                continue;
            if (event >= 0)
            {
                if (registry.dispatch(actions(i)[event], false))
                    return i;
            }
            else
                for (auto &a : actions(i))
                    if (registry.dispatch(a, false))
                        return i;
        }
        return -1;
    }
    void copy(const std::wstring &text)
    {
        auto bytes = (text.size() + 1) * sizeof(wchar_t);
        auto mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
        if (!mem)
            return;
        auto ptr = GlobalLock(mem);
        if (ptr)
        {
            memcpy(ptr, text.c_str(), bytes);
            GlobalUnlock(mem);
            if (OpenClipboard(Handle()))
            {
                if (EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, mem))
                    mem = nullptr;
                CloseClipboard();
            }
        }
        if (mem)
            GlobalFree(mem);
    }
    void refresh()
    {
        std::wstring text;
        for (auto &m : skin->measures)
            text += m->ValueText() + L" ";
        if (provider)
            provider->update(text);
        auto b = skin->layout(Context());
        auto dip = [](float n) { return int(std::clamp(std::ceil(n), 1.f, 4096.f)); };
        DipSize next{dip(b.w), dip(b.h)};
        if (next.width != m_canvas.width || next.height != m_canvas.height || !Context().IsReady())
        {
            m_canvas = next;
            if (!ResizeCanvas(Handle(), Dpi(), ScreenX(), ScreenY()))
                return;
        }
        Render();
    }
    void menu()
    {
        PostMessageW(Handle(), WM_RBUTTONUP, 0, 0);
    }

  public:
    std::optional<POINT> restoredAt;
    std::function<POINT(POINT)> snap;
    POINT DragPosition(POINT p) override
    {
        return snap ? snap(p) : p;
    }
    std::function<void()> onMoved;
    void OnDragFinished() override
    {
        if (onMoved)
            onMoved();
    }
    void detachProvider()
    {
        if (provider)
            provider->detach();
        provider.Reset();
    }
    ~SkinWidgetWindow() override
    {
        detachProvider();
    }
    void OnDestroy() override
    {
        detachProvider();
    }
    void SetSkin(std::unique_ptr<Skin> data, const std::wstring &name, HWND manager)
    {
        detachProvider();
        stops.clear();
        controls.focus = hover = down = -1;
        skin = std::move(data);
        registry.callbacks["toggle-lock"] = [this](auto) {
            positionLocked = !positionLocked;
            OnDragFinished();
        };
        registry.callbacks["copy-text"] = [this](auto text) { copy(ToWide(text)); };
        int code = 0;
        for (auto key : {"toggle-skin", "reload-skin", "open-skin-folder"})
        {
            registry.callbacks[key] = [this, manager, op = ++code](auto) {
                PostMessageW(manager, widgetRequest, op, reinterpret_cast<LPARAM>(Handle()));
            };
        }
        for (int i = 0; i <= int(skin->meters.size()); ++i)
            if (registry.dispatch(actions(i)[0], false))
                stops.push_back(i);
        provider = Microsoft::WRL::Make<WidgetProvider>(Handle(), name, !stops.empty());
        if (!paused) refresh();
    }
    void Pause(bool suspend)
    {
        paused = suspend;
        SetUpdateTimer(paused ? 0 : skin->widget.updateIntervalMs);
        if (!paused) OnTimer();
        ShowWindow(Handle(), paused ? SW_HIDE : SW_SHOWNOACTIVATE);
    }
    void OnTimer() override
    {
        if (!paused && skin)
        {
            skin->UpdateMeasures();
            refresh();
        }
    }
    bool editing = false;
    POINT DefaultPosition() const { return {skin->widget.x, skin->widget.y}; }
    void OnPaint(D2DContext &ctx, float w, float h) override
    {
        if (paused || !skin)
            return;
        if (skin->card)
            ctx.FillRoundedRect(bounds(0), skin->radius, skin->background);
        skin->RenderMeters(ctx);
        if (editing) {
            auto guide = D2D1::ColorF(0xbfc4ff, .85f);
            for (float x : {0.f, w / 2, w - 1}) ctx.FillRoundedRect({x, 0, x+1, h}, 0, guide);
            for (float y : {0.f, h / 2, h - 1}) ctx.FillRoundedRect({0, y, w, y+1}, 0, guide);
        }
        if (hover >= 0)
        {
            auto duration = skin->prefs.hoverDurationMs();
            float progress = duration ? (std::min)(1.f, float(GetTickCount64() - hoverStart) / duration) : 1.f;
            ctx.FillRoundedRect(bounds(hover), 3, D2D1::ColorF(0xffffff, 0.12f * progress));
        }
        if (controls.focus >= 0)
        {
            auto r = bounds(stops[controls.focus]);
            auto c = D2D1::ColorF(0xffff00, 1.f);
            ctx.FillRoundedRect({r.left, r.top, r.right, r.top + 2}, 0, c);
            ctx.FillRoundedRect({r.left, r.bottom - 2, r.right, r.bottom}, 0, c);
        }
    }
    void OnKeyDown(WPARAM key) override
    {
        if (!skin)
            return;
        if (key == 'L')
        {
            registry.dispatch("toggle-lock");
            return;
        }
        controls.locked = positionLocked;
        switch (controls.key(int(key), GetKeyState(VK_SHIFT) < 0, int(stops.size())))
        {
        case Controls::Move:
            SetPosition(ScreenX() + controls.dx, ScreenY() + controls.dy);
            OnDragFinished();
            break;
        case Controls::Menu:
            menu();
            break;
        case Controls::Invoke:
            registry.dispatch(actions(stops[controls.focus])[0]);
            break;
        default:
            break;
        }
        Render();
    }
    LRESULT WndProc(HWND hwnd, UINT msg, WPARAM w, LPARAM l) override
    {
        if (skin)
        {
            POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
            switch (msg)
            {
            case WM_TIMER:
                if (w == hoverTimer)
                {
                    if (hover < 0 || GetTickCount64() - hoverStart >= skin->prefs.hoverDurationMs())
                        KillTimer(hwnd, hoverTimer);
                    Render();
                    return 0;
                }
                break;
            case WM_SYSKEYDOWN:
                if (w == VK_F10 && GetKeyState(VK_SHIFT) < 0)
                {
                    menu();
                    return 0;
                }
                break;
            case invokeWidget:
                // Ignore requests queued before a reload, even if the HWND was reused.
                if (provider && provider->accepts(w) && !stops.empty())
                    registry.dispatch(actions(stops[controls.focus < 0 ? 0 : controls.focus])[0]);
                return 0;
            case WM_GETOBJECT:
                if (provider && LONG(l) == UiaRootObjectId)
                    return UiaReturnRawElementProvider(hwnd, w, l, provider.Get());
                break;
            case WM_KILLFOCUS:
                controls.focus = -1;
                Render();
                break;
            case WM_CONTEXTMENU:
                menu();
                return 0;
            case WM_LBUTTONDOWN:
                SetFocus(hwnd);
                down = hit(p, 0);
                moved = false;
                if (positionLocked)
                {
                    SetCapture(hwnd);
                    return 0;
                }
                break;
            case WM_LBUTTONUP: {
                int target = down;
                down = -1;
                if (!m_dragging && GetCapture() == hwnd)
                    ReleaseCapture();
                if (!moved && target >= 0 && target == hit(p, 0))
                    registry.dispatch(actions(target)[0]);
                break;
            }
            case WM_CAPTURECHANGED:
                down = -1;
                break;
            case WM_MBUTTONUP:
            case WM_MOUSEWHEEL: {
                if (msg == WM_MOUSEWHEEL)
                    ScreenToClient(hwnd, &p);
                int event = msg == WM_MBUTTONUP ? 1 : GET_WHEEL_DELTA_WPARAM(w) > 0 ? 2 : 3;
                int i = hit(p, event);
                if (i >= 0)
                    registry.dispatch(actions(i)[event]);
                return 0;
            }
            case WM_MOUSEMOVE: {
                TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, hwnd, 0};
                TrackMouseEvent(&track);
                if (m_dragging && (p.x != m_dragStartCursor.x - m_dragStartWindow.x ||
                                   p.y != m_dragStartCursor.y - m_dragStartWindow.y))
                    moved = true;
                int i = hit(p);
                if (hover != i)
                {
                    hover = i;
                    hoverStart = GetTickCount64();
                    if (i >= 0 && skin->prefs.hoverDurationMs())
                        SetTimer(hwnd, hoverTimer, 16, nullptr);
                    Render();
                }
                break;
            }
            case WM_MOUSELEAVE:
                hover = -1;
                Render();
                break;
            }
        }
        return LayeredWindow::WndProc(hwnd, msg, w, l);
    }
};
} // namespace argos
