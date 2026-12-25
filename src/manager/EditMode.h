#pragma once
#include <algorithm>
#include <optional>
#include <vector>
#include <windows.h>
namespace argos
{
struct EditMode
{
    using Layout = std::vector<RECT>;
    bool enabled = false;
    std::vector<Layout> history;
    void toggle()
    {
        enabled = !enabled;
    }
    std::vector<LONG> guides(LONG a, LONG b) const
    {
        return enabled ? std::vector<LONG>{a, a + (b - a) / 2, b} : std::vector<LONG>{};
    }
    void change(Layout &current, Layout next)
    {
        history.push_back(current);
        current = std::move(next);
    }
    bool undo(Layout &current)
    {
        if (history.empty())
            return false;
        current = std::move(history.back());
        history.pop_back();
        return true;
    }
    struct ProfileCursor
    {
        static constexpr LONG gap = 12;
        LONG along = gap, across = gap, widest = 0;

        // Vertical profiles form columns. The horizontal bar uses the same
        // packing rule with the axes exchanged to form rows.
        std::optional<RECT> place(RECT work, int profile, LONG width, LONG height)
        {
            if (width <= 0 || height <= 0) return std::nullopt;
            const bool row = profile == 2;
            const LONG length = row ? width : height, breadth = row ? height : width;
            const LONG limit = row ? work.right - work.left : work.bottom - work.top;
            const LONG span = row ? work.bottom - work.top : work.right - work.left;
            if (length > limit - gap || breadth > span - across) return std::nullopt;

            if (length > limit - along) {
                if (breadth > span - across - widest - gap) return std::nullopt;
                across += widest + gap;
                along = gap;
                widest = 0;
            }
            const LONG x = profile == 1 ? work.right - across - width : work.left + (row ? along : across);
            const LONG y = work.top + (row ? across : along);
            widest = (std::max)(widest, breadth);
            along += length + gap;
            return RECT{x, y, x + width, y + height};
        }
    };
    void rescue(Layout &current, RECT fallback, const Layout &areas = {})
    {
        auto next = current;
        for (auto &r : next)
        {
            RECT work = fallback;
            long long largest = 0;
            for (auto area : areas)
            {
                LONG dx = (std::min)(r.right, area.right) - (std::max)(r.left, area.left);
                LONG dy = (std::min)(r.bottom, area.bottom) - (std::max)(r.top, area.top);
                if (dx > 0 && dy > 0 && 1LL * dx * dy > largest)
                {
                    largest = 1LL * dx * dy;
                    work = area;
                }
            }
            auto w = (std::min)(r.right - r.left, work.right - work.left),
                 h = (std::min)(r.bottom - r.top, work.bottom - work.top);
            r.left = std::clamp(r.left, work.left, work.right - w);
            r.top = std::clamp(r.top, work.top, work.bottom - h);
            r.right = r.left + w;
            r.bottom = r.top + h;
        }
        change(current, std::move(next));
    }
    void restoreDefaultSkin(Layout &current, const Layout &defaults)
    {
        change(current, defaults);
    }
};
} // namespace argos
