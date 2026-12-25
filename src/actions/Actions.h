#pragma once
#include <array>
#include <functional>
#include <map>
#include <string>
#include <windows.h>

namespace argos
{
inline constexpr const char *events[] = {"OnClick", "OnMiddleClick", "OnScrollUp", "OnScrollDown"};
using Bindings = std::array<std::string, 4>;
struct Registry
{
    using Handler = std::function<void(std::string)>;
    std::map<std::string, Handler> callbacks;
    static bool validBuiltin(const std::string &action)
    {
        return action == "toggle-skin" || action == "reload-skin" || action == "open-skin-folder" ||
               action == "toggle-lock" || action == "copy-text" || action.rfind("copy-text:", 0) == 0;
    }
    bool dispatch(const std::string &action, bool execute = true) const
    {
        auto split = action.find(':');
        auto name = action.substr(0, split);
        auto it = callbacks.find(name);
        if (it == callbacks.end() || (split != action.npos && name != "copy-text"))
            return false;
        if (execute)
            it->second(split == action.npos ? "" : action.substr(split + 1));
        return true;
    }
};
struct Controls
{
    bool locked = false;
    int focus = -1;
    enum Result
    {
        None,
        Move,
        Invoke,
        Menu
    };
    int dx = 0, dy = 0;
    Result key(int vk, bool shift, int count)
    {
        int step = shift ? 10 : 1;
        dx = dy = 0;
        if (vk == 'L')
            locked = !locked;
        if (vk == VK_TAB && count)
            focus = focus < 0 ? (shift ? count - 1 : 0) : (focus + count + (shift ? -1 : 1)) % count;
        if (vk == VK_APPS || (shift && vk == VK_F10))
            return Menu;
        if ((vk == VK_SPACE || vk == VK_RETURN) && focus >= 0 && focus < count)
            return Invoke;
        if (!locked)
        {
            if (vk == VK_LEFT || vk == VK_RIGHT)
                dx = vk == VK_LEFT ? -step : step;
            if (vk == VK_UP || vk == VK_DOWN)
                dy = vk == VK_UP ? -step : step;
        }
        return dx || dy ? Move : None;
    }
};
} // namespace argos
