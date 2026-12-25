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
    void rescue(Layout &current, RECT work)
    {
        auto next = current;
        for (auto &r : next)
        {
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
