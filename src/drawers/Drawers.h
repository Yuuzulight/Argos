#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
namespace argos::drawers
{
struct Rect
{
    float left, top, right, bottom;
};
enum class Kind
{
    Calendar,
    Media,
    System
};
struct DrawerLayout
{
    static constexpr float radius = 16, padding = 16, gap = 12, insideStrokePixels = 1, shadowY = 6, blur = 20;
    Rect bounds;
    bool above;
    float shadowAlpha, maxScroll, scroll = 0;
    void wheel(float delta)
    {
        scroll = std::clamp(scroll + delta, 0.f, maxScroll);
    }
    static DrawerLayout place(Kind kind, Rect pill, Rect work, float scale = 1, bool hc = false)
    {
        float width = kind == Kind::Calendar ? 336.f : kind == Kind::Media ? 360.f : 384.f;
        float height = kind == Kind::Calendar ? 420.f : kind == Kind::Media ? 212.f : 236.f;
        float left = work.left + 12, right = (std::max)(left, work.right - 12);
        float top = work.top + 12, bottom = (std::max)(top, work.bottom - 12);
        scale = (std::max)(scale, 1.f);
        width = (std::min)(width * scale, right - left);
        height *= scale;
        float x = std::clamp((pill.left + pill.right - width) / 2, left, right - width);
        float down = bottom - pill.bottom - 8, up = pill.top - 8 - top;
        bool above = down < height && up > down;
        float h = std::clamp(above ? up : down, 0.f, (std::min)(height, bottom - top));
        float y = std::clamp(above ? pill.top - 8 - h : pill.bottom + 8, top, bottom - h);
        return {{x, y, x + width, y + h}, above, hc ? 0.f : .2f, height - h};
    }
};
struct DrawerController
{
    bool open = false;
    std::function<void()> restore;
    float initial = 0;
    uint64_t start = 0;
    float opacity(uint64_t now, bool reduced) const
    {
        if (reduced)
            return open ? 1.f : 0.f;
        float t = (std::min)(1.f, float(now - (std::min)(now, start)) / (open ? 140 : 100));
        return open ? 1 - (1 - initial) * (1 - t) * (1 - t) : initial * (1 - t * t);
    }
    float offset(uint64_t now, bool reduced, bool above) const
    {
        return (above ? 4 : -4) * (1 - opacity(now, reduced));
    }
    bool key(int vk, uint64_t now, bool reduced, std::function<void()> trigger = {})
    {
        if (open ? vk != 27 : (vk != 13 && vk != 32))
            return false;
        initial = opacity(now, reduced);
        start = now;
        open = !open;
        if (open)
            restore = std::move(trigger);
        else if (restore)
        {
            auto focus = std::move(restore);
            focus();
        }
        return true;
    }
};
struct DrawerAccess
{
    bool contrast = true, reduced = true;
    void refresh(DrawerLayout &layout, DrawerController &motion, Kind kind, Rect pill, Rect work,
                 float scale, bool presetHigh, bool gaming, std::optional<bool> high,
                 std::optional<bool> animations)
    {
        bool failed = !high.has_value() || !animations.has_value();
        contrast = presetHigh || high.value_or(true);
        reduced = failed || gaming || !animations.value_or(false);
        auto scroll = layout.scroll;
        layout = DrawerLayout::place(kind, pill, work, scale, contrast || failed);
        layout.wheel(scroll);
        // Do not replay a snapped opening if animation is enabled again.
        if (motion.open && reduced) motion.initial = 1;
    }
};
struct Date
{
    int year, month, day;
    bool operator==(Date d) const
    {
        return year == d.year && month == d.month && day == d.day;
    }
};
struct Calendar
{
    static constexpr int cell = 40;
    static constexpr const char *weekdays[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    Date today, selected;
    explicit Calendar(Date local) : today(local), selected(local)
    {
    }
    int days() const
    {
        static constexpr int lengths[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
        int y = selected.year;
        return lengths[selected.month - 1] + (selected.month == 2 && y % 4 == 0 && (y % 100 != 0 || y % 400 == 0));
    }
    void month(int direction)
    {
        auto &d = selected;
        if ((d.month += direction) == 13)
        {
            d.month = 1;
            ++d.year;
        }
        else if (d.month == 0)
        {
            d.month = 12;
            --d.year;
        }
        d.day = (std::min)(d.day, days());
    }
    bool key(int vk)
    {
        if (vk < 37 || vk > 40)
            return false;
        int n = selected.day + (vk == 37 ? -1 : vk == 38 ? -7 : vk == 39 ? 1 : 7);
        if (n < 1)
        {
            month(-1);
            n += days();
        }
        else if (n > days())
        {
            n -= days();
            month(1);
        }
        selected.day = n;
        return true;
    }
    struct Cell
    {
        int day;
        bool outline, underline;
    };
    std::array<Cell, 42> grid() const
    {
        std::array<Cell, 42> cells{};
        // Gregorian weekday of the first, Sunday zero.
        static constexpr int offsets[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
        int m = selected.month, y = selected.year - (m < 3);
        int first = (y + y / 4 - y / 100 + y / 400 + offsets[m - 1] + 1) % 7;
        for (int i = 1; i <= days(); ++i)
            cells[first + i - 1] = {i, today == Date{selected.year, m, i}, selected.day == i};
        return cells;
    }
};
struct Media
{
    static constexpr int art = 72, target = 44;
    enum class Button
    {
        Previous,
        PlayPause,
        Next
    };
    struct Transport
    {
        const wchar_t *name;
        int key;
    };
    static constexpr Transport controls[] = {{L"Previous", 0xb1}, {L"Play/Pause", 0xb3}, {L"Next", 0xb0}};
    static int command(int key, int focused)
    {
        if (key == 37)
            return 0;
        if (key == 39)
            return 2;
        if (key == 13 || key == 32)
            return focused >= 0 && focused < 3 ? focused : 1;
        return -1;
    }
    std::wstring title, artist;
    int elapsed = 0, duration = 0;
    void scrub(float fraction)
    {
        elapsed = int(std::clamp(fraction, 0.f, 1.f) * (std::max)(duration, 0));
    }
};
struct System
{
    static constexpr int meter = 6;
    static constexpr const char *labels[] = {"CPU", "GPU", "RAM", "Disk", "VRAM"};
    std::array<std::optional<int>, 5> percent{};
    std::string value(size_t i) const
    {
        auto p = percent.at(i);
        return p && *p >= 0 && *p <= 100 ? std::to_string(*p) + " %" : "Unavailable";
    }
};
} // namespace argos::drawers
