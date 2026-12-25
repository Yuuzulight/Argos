#pragma once
#include "Desktop.h"
#include <string_view>

namespace argos::tiling {
enum class Backend { Auto, GlazeWM, Komorebi, WindowsVirtualDesktop };
inline std::optional<Backend> backend(std::string_view name) {
    if (name == "Auto")
        return Backend::Auto;
    if (name == "GlazeWM")
        return Backend::GlazeWM;
    if (name == "Komorebi")
        return Backend::Komorebi;
    if (name == "WindowsVirtualDesktop")
        return Backend::WindowsVirtualDesktop;
    return {};
}
constexpr size_t limit = 1024 * 1024;
struct Frames {
    std::string pending, partial;
    bool fragmented = false, closed = false;
    // Each input chunk is at most 16 KiB. Control frames can interrupt a message.
    bool feed(std::string_view bytes, const std::function<bool(unsigned, std::string_view)> &receive);
};
std::string masked(unsigned opcode, std::string_view text, uint32_t key);
bool upgrade(std::string_view headers, const std::string &key);
std::optional<Workspace> parse(Backend, std::string_view);
enum class Message { Invalid, Subscribed, Event, Snapshot };
Message classify(std::string_view payload);
struct Channel {
    virtual ~Channel() = default;
    // Empty means idle. A missing result signals a failed connection.
    virtual std::optional<std::string> poll(Backend) = 0;
    virtual void close() = 0;
};
struct Provider {
    Backend connected = Backend::Auto, preference = Backend::Auto;
    uint64_t retry = 0, delay = 500;
    std::optional<Workspace> latest;
    void tick(Channel &, Backend, uint64_t now);
};
Read<Workspace> live(Read<Workspace> fallback, std::function<Backend()> preference);
} // namespace argos::tiling

namespace argos {
std::unique_ptr<Measure> BarWorkspace(std::function<tiling::Backend()>);
}
