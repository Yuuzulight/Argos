#define _SILENCE_EXPERIMENTAL_COROUTINE_DEPRECATION_WARNINGS
#include "Inbox.h"
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.UI.Notifications.Management.h>
namespace argos {
using namespace winrt::Windows::UI::Notifications;
using namespace winrt::Windows::UI::Notifications::Management;
using Listener = UserNotificationListener;
using Status = UserNotificationListenerAccessStatus;
using Done = std::function<void(Access,Alerts)>;
struct WindowsNotifications : NotificationProvider {
    static void collect(Listener listener, Status status, Done done) {
        if (status != Status::Allowed) return done(Access::Denied,{});
        listener.GetNotificationsAsync(NotificationKinds::Toast).Completed([done](auto const &op, auto) {
            try {
                Alerts items;
                for (auto const &n : op.GetResults()) {
                    try {
                        Alert a{n.Id(),n.CreationTime().time_since_epoch().count(),
                            n.AppInfo().DisplayInfo().DisplayName().c_str()};
                        auto binding = n.Notification().Visual().GetBinding(KnownNotificationBindings::ToastGeneric());
                        if (binding) {
                            auto lines = binding.GetTextElements();
                            if (lines.Size()) a.title = lines.GetAt(0).Text().c_str();
                            if (lines.Size()>1) a.preview = lines.GetAt(1).Text().c_str();
                        }
                        items.push_back(std::move(a));
                        if (items.size() == 2 * maxAlerts) boundHistory(items);
                    } catch (...) {} // Expired or unsupported toast.
                }
                done(Access::Allowed,std::move(items));
            } catch (...) { done(Access::Unavailable,{}); }
        });
    }
    void fetch(bool request, Done done) override {
        try {
            auto listener = Listener::Current();
            if (!request) return collect(listener,listener.GetAccessStatus(),done);
            listener.RequestAccessAsync().Completed([listener,done](auto const &op,auto) {
                try { collect(listener,op.GetResults(),done); }
                catch (...) { done(Access::Unavailable,{}); }
            });
        } catch (...) { done(Access::Unavailable,{}); }
    }
    bool dismiss(unsigned id) override {
        try { Listener::Current().RemoveNotification(id); return true; }
        catch (...) { return false; }
    }
};
std::unique_ptr<NotificationProvider> systemNotifications() { return std::make_unique<WindowsNotifications>(); }
}
