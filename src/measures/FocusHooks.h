#pragma once
#include <windows.h>
#include <functional>

namespace argos {
// Publish the event receiver only after both subscriptions succeed.
class FocusHooks {
    HWINEVENTHOOK foreground{}, name{};
    std::function<void(HWINEVENTHOOK)> release;

  public:
    FocusHooks(std::function<HWINEVENTHOOK(DWORD)> install, std::function<void(HWINEVENTHOOK)> uninstall)
        : release(uninstall) {
        foreground = install(EVENT_SYSTEM_FOREGROUND);
        if (!foreground)
            return;
        name = install(EVENT_OBJECT_NAMECHANGE);
        if (!name) {
            release(foreground);
            foreground = nullptr;
        }
    }
    FocusHooks(const FocusHooks &) = delete;
    FocusHooks &operator=(const FocusHooks &) = delete;
    explicit operator bool() const { return name != nullptr; }
    ~FocusHooks() {
        if (name)
            release(name);
        if (foreground)
            release(foreground);
    }
};
} // namespace argos
