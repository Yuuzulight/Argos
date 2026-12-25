#pragma once
#include <algorithm>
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
        LONG offset = 12;
        POINT place(RECT work, int profile, LONG width, LONG height)
        {
            POINT p{profile == 1 ? work.right - width - 12 : work.left + 12, work.top + 12};
            if (profile == 2)
            {
                p.x = work.left + offset;
                offset += width + 12;
            }
            else
            {
                p.y = work.top + offset;
                offset += height + 12;
            }
            return p;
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
