#define NOMINMAX
#include <winsock2.h>
#include <afunix.h>
#include <windows.h>
#include <bcrypt.h>
#include <wincrypt.h>
#define _SILENCE_EXPERIMENTAL_COROUTINE_DEPRECATION_WARNINGS
#include "TilingIpc.h"
#include <algorithm>
#include <condition_variable>
#include <mutex>
#include <sstream>
#include <thread>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>

namespace argos::tiling {
using namespace winrt::Windows::Data::Json;
namespace {
JsonObject object(std::string_view input) {
    if (input.empty() || input.size() > limit)
        throw std::invalid_argument("size");
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, input.data(), int(input.size()), nullptr, 0);
    Text s(n, 0);
    if (!n ||
        !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, input.data(), int(input.size()), s.data(), n) ||
        s.find(wchar_t(0)) != s.npos)
        throw std::invalid_argument("utf8");
    return JsonObject::Parse(s);
}
unsigned focus(JsonObject ring, unsigned count) {
    double n = ring.GetNamedNumber(L"focused");
    if (!(n >= 0 && n < count) || unsigned(n) != n)
        throw std::invalid_argument("focus");
    return unsigned(n);
}
} // namespace
std::optional<Workspace> parse(Backend b, std::string_view bytes) {
    try {
        auto root = object(bytes);
        Workspace w{{}, SIZE_MAX, true};
        bool glaze = b == Backend::GlazeWM;
        JsonArray list{nullptr};
        if (glaze) {
            if (!root.GetNamedBoolean(L"success"))
                return {};
            list = root.GetNamedObject(L"data").GetNamedArray(L"workspaces");
        } else if (b == Backend::Komorebi) {
            if (root.HasKey(L"state"))
                root = root.GetNamedObject(L"state");
            auto monitors = root.GetNamedObject(L"monitors");
            auto all = monitors.GetNamedArray(L"elements");
            auto spaces = all.GetObjectAt(focus(monitors, all.Size())).GetNamedObject(L"workspaces");
            list = spaces.GetNamedArray(L"elements");
            w.active = focus(spaces, list.Size());
        } else
            return {};
        if (list.Size() > 128)
            return {};
        for (unsigned i = 0; i < list.Size(); ++i) {
            auto item = list.GetObjectAt(i);
            if (glaze && item.GetNamedBoolean(L"hasFocus")) {
                if (w.active != SIZE_MAX)
                    return {};
                w.active = i;
            }
            Text name;
            if (glaze ||
                (item.HasKey(L"name") && item.GetNamedValue(L"name").ValueType() != JsonValueType::Null))
                name = item.GetNamedString(L"name");
            if (name.empty() && !glaze)
                name = std::to_wstring(i + 1);
            if (name.empty() || name.size() > 128 ||
                std::any_of(name.begin(), name.end(), [](auto c) { return c < 32; }))
                return {};
            w.ids.push_back(name);
        }
        if (w.active < w.ids.size())
            return w;
    } catch (...) {
    }
    return {};
}

bool Frames::feed(std::string_view bytes, const std::function<bool(unsigned, std::string_view)> &receive) {
    if (closed || bytes.size() > 16384)
        return false;
    pending.append(bytes);
    size_t offset = 0;
    while (pending.size() - offset >= 2) {
        auto p = reinterpret_cast<const unsigned char *>(pending.data() + offset);
        unsigned op = p[0] & 15;
        bool final = p[0] & 128;
        if ((p[0] & 112) || (p[1] & 128) || (op != 0 && op != 1 && op != 8 && op != 9 && op != 10))
            return false;
        if (op >= 8 && (!final || p[1] > 125 || (op == 8 && p[1] == 1)))
            return false;
        if (op < 8 && ((op == 0) != fragmented))
            return false;
        size_t len = p[1], header = len == 126 ? 4 : len == 127 ? 10 : 2;
        if (pending.size() - offset < header)
            break;
        if (header > 2) {
            len = 0;
            for (size_t i = 2; i < header; i++) {
                len = len * 256 + p[i];
                if (len > limit)
                    return false;
            }
            if (len < (header == 4 ? 126u : 65536u))
                return false;
        }
        if (op < 8 && partial.size() + len > limit)
            return false;
        if (pending.size() - offset < header + len)
            break;
        std::string_view payload(pending.data() + offset + header, len);
        if (op >= 8) {
            if (op == 8) {
                closed = true;
                if (len) {
                    unsigned code = unsigned(p[header]) * 256 + p[header + 1];
                    if (code < 1000 || code == 1004 || code == 1005 || code == 1006 ||
                        (code > 1014 && code < 3000) || code >= 5000)
                        return false;
                    if (len > 2 && !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, payload.data() + 2,
                                                        int(len - 2), nullptr, 0))
                        return false;
                }
                // Reply synchronously before the caller tears down the transport.
                receive(op, payload);
                return false;
            }
            if (op == 9 && !receive(op, payload))
                return false;
        } else {
            partial.append(payload);
            fragmented = !final;
            if (final) {
                if (!receive(1, partial))
                    return false;
                partial.clear();
            }
        }
        offset += header + len;
    }
    pending.erase(0, offset);
    return true;
}
std::string masked(unsigned opcode, std::string_view text, uint32_t key) {
    if (text.size() > 125)
        return {};
    std::string out{char(128 | opcode), char(128 | text.size())};
    out.append(reinterpret_cast<const char *>(&key), 4);
    for (size_t i = 0; i < text.size(); ++i)
        out += char(text[i] ^ out[2 + i % 4]);
    return out;
}
namespace {
std::string base64(const BYTE *data, DWORD count) {
    char buf[64];
    DWORD n = sizeof buf;
    if (!CryptBinaryToStringA(data, count, CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, buf, &n))
        throw std::runtime_error("base64");
    return buf;
}
} // namespace
bool upgrade(std::string_view headers, const std::string &key) {
    if (headers.find('\0') != headers.npos)
        return false;
    auto challenge = key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    BYTE digest[20];
    DWORD n = sizeof digest;
    if (!CryptHashCertificate(0, CALG_SHA1, 0, (BYTE *)challenge.data(), DWORD(challenge.size()), digest, &n))
        return false;
    std::istringstream stream{std::string(headers)};
    std::string line;
    if (!std::getline(stream, line) || line.compare(0, 13, "HTTP/1.1 101 "))
        return false;
    bool accept = false, ws = false, connection = false;
    while (std::getline(stream, line) && line != "\r") {
        auto pos = line.find(':');
        if (pos == line.npos)
            return false;
        auto name = line.substr(0, pos), value = line.substr(pos + 1);
        value.erase(0, value.find_first_not_of(" \t"));
        value.erase(value.find_last_not_of(" \t\r") + 1);
        if (!_stricmp(name.c_str(), "Sec-WebSocket-Accept")) {
            if (accept || value != base64(digest, n))
                return false;
            accept = true;
        }
        if (!_stricmp(name.c_str(), "Upgrade"))
            ws = !_stricmp(value.c_str(), "websocket");
        if (!_stricmp(name.c_str(), "Sec-WebSocket-Extensions") ||
            !_stricmp(name.c_str(), "Sec-WebSocket-Protocol"))
            return false;
        if (!_stricmp(name.c_str(), "Connection")) {
            std::istringstream tokens(value);
            std::string token;
            while (std::getline(tokens, token, ',')) {
                token.erase(0, token.find_first_not_of(" \t"));
                token.erase(token.find_last_not_of(" \t") + 1);
                if (!_stricmp(token.c_str(), "Upgrade"))
                    connection = true;
            }
        }
    }
    return accept && ws && connection;
}

Message classify(std::string_view payload) {
    try {
        auto msg = object(payload);
        if (msg.HasKey(L"success") && !msg.GetNamedBoolean(L"success"))
            return Message::Invalid;
        auto data = msg.GetNamedObject(L"data");
        if (data.HasKey(L"eventType") || msg.HasKey(L"subscriptionId"))
            return Message::Event;
        if (data.HasKey(L"workspaces"))
            return Message::Snapshot;
        if (data.HasKey(L"subscriptionId"))
            return Message::Subscribed;
    } catch (...) {
    }
    return Message::Invalid;
}

void Provider::tick(Channel &channel, Backend wanted, uint64_t now) {
    if (wanted != preference) {
        preference = wanted;
        retry = 0;
        delay = 500;
    }
    if (connected != Backend::Auto && wanted != Backend::Auto && wanted != connected) {
        channel.close();
        latest.reset();
        connected = Backend::Auto;
        retry = 0;
    }
    if (wanted == Backend::WindowsVirtualDesktop || now < retry)
        return;
    for (auto b : {Backend::GlazeWM, Backend::Komorebi}) {
        if ((wanted != Backend::Auto && wanted != b) || (connected != Backend::Auto && connected != b))
            continue;
        auto data = channel.poll(b);
        if (data && data->empty() && latest)
            return;
        if (data) {
            auto sample = parse(b, *data);
            if (sample) {
                latest = std::move(sample);
                connected = b;
                delay = 500;
                return;
            }
        }
        channel.close();
        latest.reset();
        connected = Backend::Auto;
    }
    retry = now + delay;
    delay = std::min<uint64_t>(delay * 2, 30000);
}

namespace {
struct Socket {
    SOCKET fd = INVALID_SOCKET;
    ~Socket() { reset(); }
    void reset() {
        if (fd != INVALID_SOCKET)
            closesocket(fd);
        fd = INVALID_SOCKET;
    }
    bool open(sockaddr *address, int size) {
        fd = socket(address->sa_family, SOCK_STREAM, 0);
        u_long nonblocking = 1;
        if (fd == INVALID_SOCKET || ioctlsocket(fd, FIONBIO, &nonblocking))
            return false;
        if (connect(fd, address, size)) {
            if (WSAGetLastError() != WSAEWOULDBLOCK)
                return false;
            fd_set write{}, error{};
            FD_SET(fd, &write);
            FD_SET(fd, &error);
            timeval timeout{0, 250000};
            if (select(0, nullptr, &write, &error, &timeout) != 1 || !FD_ISSET(fd, &write))
                return false;
        }
        return true;
    }
    bool sendAll(std::string s) {
        return !s.empty() && send(fd, s.data(), int(s.size()), 0) == int(s.size());
    }
    int read(char *buffer, int capacity, int ms) {
        fd_set ready{};
        FD_SET(fd, &ready);
        timeval timeout{0, ms * 1000};
        int result = select(0, &ready, nullptr, nullptr, &timeout);
        if (result <= 0)
            return result;
        int n = recv(fd, buffer, capacity, 0);
        return n == 0 ? -2 : n; // Distinguish orderly EOF from a socket error.
    }
};
struct Native final : Channel {
    Socket ws;
    Frames frames;
    HANDLE pipe = INVALID_HANDLE_VALUE;
    uint64_t refresh = 0;
    bool dirty = false;
    std::string initial;
    ~Native() { close(); }
    void close() override {
        ws.reset();
        frames = {};
        initial.clear();
        dirty = false;
        if (pipe != INVALID_HANDLE_VALUE)
            CloseHandle(pipe);
        pipe = INVALID_HANDLE_VALUE;
    }
    bool writeFrame(unsigned op, std::string_view text) {
        uint32_t mask;
        return !BCryptGenRandom(nullptr, (BYTE *)&mask, sizeof mask, BCRYPT_USE_SYSTEM_PREFERRED_RNG) &&
               ws.sendAll(masked(op, text, mask));
    }
    bool handshake() {
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(6123);
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (!ws.open((sockaddr *)&addr, sizeof addr))
            return false;
        BYTE nonce[16];
        if (BCryptGenRandom(nullptr, nonce, sizeof nonce, BCRYPT_USE_SYSTEM_PREFERRED_RNG))
            return false;
        auto key = base64(nonce, sizeof nonce);
        if (!ws.sendAll("GET / HTTP/1.1\r\nHost: 127.0.0.1:6123\r\nConnection: Upgrade\r\nUpgrade: "
                        "websocket\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: " +
                        key + "\r\n\r\n"))
            return false;
        auto end = GetTickCount64() + 800;
        while (GetTickCount64() < end && initial.size() < 8192) {
            char buf[1024];
            int n = ws.read(buf, sizeof buf, 200);
            if (n <= 0)
                return false;
            initial.append(buf, n);
            auto pos = initial.find("\r\n\r\n");
            if (pos != initial.npos) {
                if (!upgrade(initial.substr(0, pos + 4), key))
                    return false;
                initial.erase(0, pos + 4);
                return writeFrame(1, "sub -e all");
            }
        }
        return false;
    }
    std::optional<std::string> glaze() {
        bool fresh = ws.fd == INVALID_SOCKET;
        if (fresh && !handshake())
            return {};
        bool sent = false;
        bool query = fresh || dirty || GetTickCount64() >= refresh;
        std::string result;
        auto end = GetTickCount64() + 1000;
        for (int pass = 0; pass < 128 && GetTickCount64() < end; ++pass) {
            if (query && !sent) {
                sent = true;
                if (!writeFrame(1, "query workspaces"))
                    return {};
                dirty = false;
                refresh = GetTickCount64() + 15000;
            }
            char buf[16384];
            int n = initial.empty() ? ws.read(buf, sizeof buf, query ? 250 : 0) : 0;
            if (n < 0)
                return {};
            if (!n && initial.empty()) {
                if (query)
                    continue;
                return result;
            }
            auto bytes = initial.empty() ? std::string_view(buf, n) : std::string_view(initial);
            if (!frames.feed(bytes, [&](unsigned op, std::string_view text) {
                    if (op == 8 || op == 9)
                        return writeFrame(op == 8 ? 8 : 10, text);
                    switch (classify(text)) {
                    case Message::Invalid:
                        return false;
                    case Message::Snapshot:
                        result.assign(text);
                        break;
                    case Message::Event:
                        dirty = true;
                        break;
                    case Message::Subscribed:
                        break;
                    }
                    return true;
                }))
                return {};
            initial.clear();
            if (!result.empty())
                return result;
            if (!query && !dirty)
                return result;
            query = true;
        }
        return {};
    }
    // Komorebi accepts tagged JSON commands on its local AF_UNIX control socket.
    bool command(Socket &socket, const std::string &json) {
        wchar_t local[MAX_PATH];
        DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
        if (!n || n >= MAX_PATH)
            return false;
        auto path = winrt::to_string(Text(local) + L"\\komorebi\\komorebi.sock");
        SOCKADDR_UN addr{};
        addr.sun_family = AF_UNIX;
        if (path.size() >= sizeof addr.sun_path)
            return false;
        memcpy(addr.sun_path, path.data(), path.size());
        return socket.open((sockaddr *)&addr, sizeof addr) && socket.sendAll(json + "\n") &&
               !shutdown(socket.fd, SD_SEND);
    }
    std::optional<std::string> komorebi() {
        if (pipe == INVALID_HANDLE_VALUE) {
            auto name =
                "argos-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(GetTickCount64());
            pipe = CreateNamedPipeA(
                ("\\\\.\\pipe\\" + name).c_str(), PIPE_ACCESS_INBOUND | FILE_FLAG_FIRST_PIPE_INSTANCE,
                PIPE_TYPE_BYTE | PIPE_NOWAIT | PIPE_REJECT_REMOTE_CLIENTS, 1, 0, DWORD(limit), 0, nullptr);
            Socket subscription;
            if (pipe == INVALID_HANDLE_VALUE ||
                !command(subscription, R"({"type":"AddSubscriberPipe","content":")" + name + "\"}"))
                return {};
            auto end = GetTickCount64() + 500;
            while (!ConnectNamedPipe(pipe, nullptr)) {
                DWORD error = GetLastError();
                if (error == ERROR_PIPE_CONNECTED)
                    break;
                if (error != ERROR_PIPE_LISTENING || GetTickCount64() >= end)
                    return {};
                Sleep(20);
            }
        } else {
            // Pipe writes can split or coalesce. Treat bytes as invalidations and
            // request a single consistent snapshot for the whole burst.
            DWORD available = 0;
            if (!PeekNamedPipe(pipe, nullptr, 0, nullptr, &available, nullptr) || available > limit)
                return {};
            if (!available && GetTickCount64() < refresh)
                return std::string{};
            while (available) {
                char buf[16384];
                DWORD read = 0;
                if (!ReadFile(pipe, buf, std::min<DWORD>(available, sizeof buf), &read, nullptr) || !read)
                    return {};
                available -= read;
            }
        }
        Socket state;
        if (!command(state, R"({"type":"State"})"))
            return {};
        auto end = GetTickCount64() + 1000;
        std::string result;
        while (GetTickCount64() < end) {
            char buf[16384];
            int n = state.read(buf, sizeof buf, 250);
            if (n == -2 && !result.empty()) {
                refresh = GetTickCount64() + 15000;
                return result;
            }
            if (n <= 0 || result.size() + n > limit)
                return {};
            result.append(buf, n);
        }
        return {};
    }
    std::optional<std::string> poll(Backend b) override {
        try {
            return b == Backend::GlazeWM ? glaze() : komorebi();
        } catch (...) {
            return {};
        }
    }
};
struct Monitor {
    Backend requested;
    bool stop = false;
    std::condition_variable changed;
    std::mutex lock;
    std::optional<Workspace> latest;
    std::thread worker;
    explicit Monitor(Backend initialBackend)
        : requested(initialBackend), worker([this] {
              WSADATA data{};
              if (WSAStartup(MAKEWORD(2, 2), &data))
                  return;
              try {
                  winrt::init_apartment();
                  {
                      Native native;
                      Provider provider;
                      std::unique_lock guard(lock);
                      while (!stop) {
                          auto selected = requested;
                          guard.unlock();
                          provider.tick(native, selected, GetTickCount64());
                          guard.lock();
                          if (selected != requested)
                              continue;
                          latest = provider.latest;
                          auto wake = [&] { return stop || selected != requested; };
                          if (selected == Backend::WindowsVirtualDesktop)
                              changed.wait(guard, wake);
                          else {
                              auto now = GetTickCount64();
                              auto ms = provider.retry > now ? provider.retry - now : 100;
                              changed.wait_for(guard, std::chrono::milliseconds(ms), wake);
                          }
                      }
                  }
                  winrt::uninit_apartment();
              } catch (...) {
                  std::lock_guard guard(lock);
                  latest.reset();
              }
              WSACleanup();
          }) {}
    ~Monitor() {
        {
            std::lock_guard guard(lock);
            stop = true;
        }
        changed.notify_one();
        worker.join();
    }
};
} // namespace
Read<Workspace> live(Read<Workspace> fallback, std::function<Backend()> preference) {
    return
        [fallback, preference, monitor = std::shared_ptr<Monitor>{}]() mutable -> std::optional<Workspace> {
            auto b = preference();
            if (b != Backend::WindowsVirtualDesktop && !monitor) {
                try {
                    monitor = std::make_shared<Monitor>(b);
                } catch (...) {
                    return fallback();
                }
            }
            if (monitor) {
                std::lock_guard guard(monitor->lock);
                if (monitor->requested != b) {
                    monitor->requested = b;
                    monitor->latest.reset();
                    monitor->changed.notify_one();
                }
                if (b != Backend::WindowsVirtualDesktop && monitor->latest)
                    return monitor->latest;
            }
            return fallback();
        };
}
} // namespace argos::tiling
