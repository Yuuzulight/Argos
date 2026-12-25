#pragma once
#include <algorithm>
#include <vector>

namespace argos
{
struct Box
{
    float w = 0, h = 0, x = 0, y = 0;
    bool spacer = false;
};
enum class Align
{
    Start,
    Center,
    End,
    Stretch
};

inline Box Arrange(std::vector<Box> &items, bool row, float gap, float pad, Align align, Box frame = {})
{
    // Normalize to main/cross axes. Zero frame dimensions hug content.
    if (!row)
        std::swap(frame.w, frame.h);
    float length = items.empty() ? 0 : gap * (items.size() - 1), cross = 0;
    int springs = 0;
    for (auto &b : items)
    {
        if (!row)
            std::swap(b.w, b.h);
        length += b.w;
        cross = (std::max)(cross, b.h);
        springs += b.spacer;
    }
    if (!frame.w)
        frame.w = length + 2 * pad;
    if (!frame.h)
        frame.h = cross + 2 * pad;
    float extra = (std::max)(0.f, frame.w - length - 2 * pad);
    float pos = pad;
    for (auto &b : items)
    {
        if (b.spacer)
            b.w += extra / springs;
        if (align == Align::Stretch)
            b.h = (std::max)(0.f, frame.h - 2 * pad);
        float slack = frame.h - 2 * pad - b.h;
        b.x = pos;
        b.y = pad + (align == Align::Center ? slack / 2 : align == Align::End ? slack : 0);
        pos += b.w + gap;
        if (!row)
        {
            std::swap(b.w, b.h);
            std::swap(b.x, b.y);
        }
    }
    if (!row)
        std::swap(frame.w, frame.h);
    return frame;
}
} // namespace argos
