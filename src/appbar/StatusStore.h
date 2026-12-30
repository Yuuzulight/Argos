#pragma once
#include "Usage.h"
#include <thread>
#include <fstream>

namespace usage {
namespace fs = std::filesystem;
constexpr UINT changed = WM_APP + 350;
struct Store : Feed {
    fs::path folder;
    HANDLE stop{};
    std::thread watcher;
    std::map<S, ULONGLONG> deadlines;
    UINT retryDelay(ULONGLONG tick = GetTickCount64()) const {
        if (deadlines.empty())
            return 0;
        ULONGLONG earliest = ~ULONGLONG{};
        for (auto &[key, due] : deadlines)
            earliest = std::min(earliest, due);
        return earliest <= tick ? 1 : UINT(earliest - tick);
    }
    ~Store() {
        if (stop) {
            SetEvent(stop);
            if (watcher.joinable())
                watcher.join();
            CloseHandle(stop);
        }
    }
    static bool safe(const fs::path &p) {
        auto a = GetFileAttributesW(p.c_str());
        return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_REPARSE_POINT);
    }
    template <class CheckRegular>
    static bool acceptEntry(const fs::path &path, CheckRegular checkRegular) {
        if (_wcsicmp(path.extension().c_str(), L".json") || !safe(path))
            return false;
        std::error_code entryEc;
        return checkRegular(entryEc) && !entryEc;
    }
    void start(HWND bar, fs::path root) {
        folder = root / L"MashironLabs" / L"Argos" / L"status";
        std::error_code ec;
        fs::create_directories(folder, ec);
        if (ec || !safe(folder)) {
            error = true;
            return;
        }
        auto path = folder.parent_path() / L"status-read.txt";
        if (safe(path)) {
            std::ifstream in(path);
            char line[132];
            while (seen.size() < 2048 && in.getline(line, sizeof line))
                seen.emplace(line, line + strlen(line));
        }
        stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (stop)
            watcher = std::thread([this, bar] {
                while (WaitForSingleObject(stop, 0) == WAIT_TIMEOUT) {
                    HANDLE watch = safe(folder)
                                       ? FindFirstChangeNotificationW(folder.c_str(), FALSE,
                                                                      FILE_NOTIFY_CHANGE_FILE_NAME |
                                                                          FILE_NOTIFY_CHANGE_LAST_WRITE |
                                                                          FILE_NOTIFY_CHANGE_SIZE)
                                       : INVALID_HANDLE_VALUE;
                    PostMessageW(bar, changed, 0, 0);
                    if (watch == INVALID_HANDLE_VALUE) {
                        if (WaitForSingleObject(stop, 2000) != WAIT_TIMEOUT)
                            return;
                        continue;
                    }
                    HANDLE events[] = {stop, watch};
                    while (WaitForMultipleObjects(2, events, FALSE, INFINITE) == WAIT_OBJECT_0 + 1) {
                        if (!FindNextChangeNotification(watch))
                            break;
                        PostMessageW(bar, changed, 0, 0);
                    }
                    FindCloseChangeNotification(watch);
                }
            });
        scan();
    }
    void save() {
        auto path = folder.parent_path() / L"status-read.txt";
        HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS,
                               FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        if (h == INVALID_HANDLE_VALUE) {
            error = true;
            return;
        }
        BY_HANDLE_FILE_INFORMATION info{};
        if (GetFileInformationByHandle(h, &info) && !(info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
            info.nNumberOfLinks == 1) {
            std::string data;
            for (auto &k : seen) {
                for (auto c : k)
                    data += char(c);
                data += "\n";
            }
            DWORD n{};
            if (!WriteFile(h, data.data(), DWORD(data.size()), &n, nullptr) || n != data.size() ||
                !SetEndOfFile(h))
                error = true;
        } else
            error = true;
        CloseHandle(h);
    }
    static std::string read(const fs::path &path) {
        HANDLE h =
            CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                        nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        require(h != INVALID_HANDLE_VALUE);
        struct Guard {
            HANDLE h;
            ~Guard() { CloseHandle(h); }
        } guard{h};
        BY_HANDLE_FILE_INFORMATION info{};
        require(GetFileType(h) == FILE_TYPE_DISK && GetFileInformationByHandle(h, &info) &&
                !(info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)));
        std::string data(65537, 0);
        DWORD count{};
        require(ReadFile(h, data.data(), DWORD(data.size()), &count, nullptr));
        data.resize(count);
        return data;
    }
    void scan(ULONGLONG tick = GetTickCount64()) {
        std::map<S, ULONGLONG> pending;
        overflow = false;
        error = false;
        std::error_code ec;
        if (folder.empty() || !safe(folder)) {
            deadlines.clear();
            error = true;
            for (auto &[k, s] : sources)
                s.invalid = true;
            return;
        }
        std::map<S, Source> next;
        for (fs::directory_iterator i(folder, ec), end; i != end && !ec; i.increment(ec)) {
            auto path = i->path();
            if (!acceptEntry(path, [&](std::error_code &entryEc) { return i->is_regular_file(entryEc); }))
                continue;
            if (next.size() >= 32) {
                overflow = true;
                break;
            }
            auto key = path.stem().wstring();
            auto &s = next[key];
            if (sources.count(key))
                s = sources.at(key);
            try {
                auto value = decode(key, read(path), now());
                if (s.label.empty() || value.updated >= s.updated)
                    s = std::move(value);
            } catch (InvalidFeed failure) {
                auto found = deadlines.find(key);
                auto due = found == deadlines.end() ? tick + 250 : found->second;
                if (s.invalid || tick >= due) {
                    s.invalid = true;
                    s.tooLarge = failure.limitExceeded;
                } else
                    pending[key] = due;
            }
        }
        if (ec) {
            deadlines.clear();
            error = true;
            for (auto &[k, s] : sources)
                s.invalid = true;
            return;
        }
        sources.swap(next);
        deadlines.swap(pending);
        if (!overflow && deadlines.empty()) {
            std::set<S> keep;
            for (auto &[k, s] : sources)
                for (auto &a : s.alerts)
                    if (seen.count(a.key))
                        keep.insert(a.key);
            if (keep != seen) {
                seen.swap(keep);
                save();
            }
        }
    }
};
} // namespace usage
