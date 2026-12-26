#pragma once
#include <windows.h>
#include <shlobj.h>
#include <dwmapi.h>
#include <algorithm>
#include <filesystem>
#include <future>
#include <atomic>
#include <thread>
#include <functional>
#include <optional>
#include <sstream>
#include <cwctype>
#include <vector>
#include <set>
namespace argos {
inline int fuzzy(const std::wstring &text, const std::wstring &query) {
    if (query.empty()) return 1;
    int score = 0;
    size_t pos = 0;
    for (auto ch : query) {
        size_t start = pos;
        while (pos < text.size() && towlower(text[pos]) != towlower(ch)) ++pos;
        if (pos == text.size()) return -1;
        score += 1 + (pos == 0 ? 30 : !iswalnum(text[pos-1]) ? 12 : 0)
                 + (pos == start ? 16 : 0);
        ++pos;
    }
    return score + (pos == text.size() && query.size() == pos ? 60 : 0);
}
struct Choice {
    std::wstring name, detail;
    HWND window{};
    DWORD pid{};
    int score{};
    bool run() const {
        if (window) {
            DWORD current{};
            GetWindowThreadProcessId(window,&current);
            if (pid != current || !IsWindowVisible(window)) return false;
            if (IsIconic(window)) ShowWindowAsync(window,SW_RESTORE);
            return SetForegroundWindow(window) != FALSE;
        }
        SHELLEXECUTEINFOW info{sizeof(info)};
        info.fMask = SEE_MASK_ASYNCOK;
        info.lpFile = detail.c_str();
        info.nShow = SW_SHOWNORMAL;
        return ShellExecuteExW(&info) != FALSE;
    }
};
using Choices = std::vector<Choice>;
inline BOOL CALLBACK candidate(HWND h, LPARAM data) {
    auto ex = GetWindowLongPtrW(h,GWL_EXSTYLE);
    DWORD cloak{}, pid{};
    GetWindowThreadProcessId(h,&pid);
    if (!pid || pid == GetCurrentProcessId() || !IsWindowVisible(h) || h == GetShellWindow() ||
        (ex & (WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE)) ||
        (GetWindow(h,GW_OWNER) && !(ex & WS_EX_APPWINDOW)) ||
        (SUCCEEDED(DwmGetWindowAttribute(h,DWMWA_CLOAKED,&cloak,sizeof(cloak))) && cloak))
        return TRUE;
    wchar_t title[512]{}, cls[128]{};
    GetClassNameW(h,cls,128);
    for (auto name : {L"Progman",L"WorkerW",L"Shell_TrayWnd",L"Shell_SecondaryTrayWnd",
                      L"Windows.UI.Core.CoreWindow",L"Shell_InputSwitchTopLevelWindow"})
        if (!wcscmp(name,cls)) return TRUE;
    if (!GetWindowTextW(h,title,512)) return TRUE;
    wchar_t path[1024]{};
    DWORD size = 1024;
    std::wstring app = L"PID " + std::to_wstring(pid);
    if (auto process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid)) {
        if (QueryFullProcessImageNameW(process,0,path,&size))
            app = std::filesystem::path(path).filename().wstring();
        CloseHandle(process);
    }
    for (auto helper : {L"ShellExperienceHost.exe", L"SearchHost.exe", L"StartMenuExperienceHost.exe",
                        L"TextInputHost.exe", L"LockApp.exe"})
        if (!_wcsicmp(app.c_str(),helper)) return TRUE;
    reinterpret_cast<Choices *>(data)->push_back({title,app,h,pid});
    return TRUE;
}
// Never truncate executable paths. Skip oversized entries instead.
inline constexpr size_t maxApps = 4096;
inline bool indexable(size_t count, size_t name, size_t path) {
    return count < maxApps && name <= 256 && path <= 1024;
}
inline Choices applications(const std::atomic_bool &cancel) {
    namespace fs = std::filesystem;
    Choices apps;
    std::set<std::wstring> found;
    auto add = [&](const fs::directory_entry &entry, const wchar_t *ext) {
        auto &path = entry.path();
        std::error_code ec;
        if (_wcsicmp(path.extension().c_str(),ext) || !entry.is_regular_file(ec)) return;
        auto name = path.stem().wstring(), key = name;
        if (!indexable(apps.size(), name.size(), path.native().size())) return;
        std::transform(key.begin(),key.end(),key.begin(),towlower);
        if (found.insert(key).second) apps.push_back({name,path.wstring()});
    };
    std::error_code ec;
    auto options = fs::directory_options::skip_permission_denied;
    for (auto folder : {FOLDERID_StartMenu,FOLDERID_CommonStartMenu}) {
        if (cancel) return {};
        PWSTR root{};
        if (FAILED(SHGetKnownFolderPath(folder,0,nullptr,&root))) continue;
        fs::recursive_directory_iterator it(root,options,ec);
        CoTaskMemFree(root);
        for (; !cancel && !ec && it != fs::recursive_directory_iterator{}; it.increment(ec)) {
            if (it.depth() >= 10 || (GetFileAttributesW(it->path().c_str()) & FILE_ATTRIBUTE_REPARSE_POINT))
                it.disable_recursion_pending();
            add(*it,L".lnk");
            if (apps.size() == maxApps) return apps;
        }
    }
    wchar_t env[32768]{};
    if (GetEnvironmentVariableW(L"PATH",env,32768) < 32768) {
        std::wistringstream paths(env);
        for (std::wstring path; std::getline(paths,path,L';');) {
            if (cancel) return {};
            if (path.size()>1 && path.front()==L'"' && path.back()==L'"') path = path.substr(1,path.size()-2);
            if (!fs::path(path).is_absolute() || path.find(L"\\\\")==0) continue;
            for (fs::directory_iterator it(path,options,ec); !cancel && !ec && it != fs::directory_iterator{}; it.increment(ec)) {
                add(*it,L".exe");
                if (apps.size() == maxApps) return apps;
            }
        }
    }
    return apps;
}
// Input always targets the last successfully presented frame.
template<class Item> struct PaintedRows {
    std::vector<Item> visible;
    int highlighted = -1;
    void publish(const std::vector<Item> &items, int first, int rows, int selected) {
        visible.assign(items.begin()+first, items.begin()+std::min(int(items.size()),first+rows));
        highlighted = selected-first;
    }
    std::optional<Item> target(int mouseRow = -1) const {
        int i = mouseRow < 0 ? highlighted : mouseRow;
        if (i < 0 || i >= int(visible.size())) return {};
        return visible[i];
    }
};
struct Launcher {
    std::shared_ptr<std::atomic_bool> cancel = std::make_shared<std::atomic_bool>(false);
    std::future<Choices> indexing;
    using Scan = std::function<Choices(const std::atomic_bool &)>;
    explicit Launcher(Scan scan = applications) {
        // A filesystem call on a redirected drive may never return. The worker
        // owns its promise and cancellation flag and never touches the UI.
        std::promise<Choices> result;
        indexing = result.get_future();
        try {
            std::thread([stop=cancel,scan=std::move(scan),out=std::move(result)]() mutable {
                try {
                    auto items = scan(*stop);
                    if (!*stop) out.set_value(std::move(items));
                } catch (...) {} // Broken promise leaves window search available.
            }).detach();
        } catch (const std::system_error &) {}
    }
    ~Launcher() { *cancel = true; }
    Choices apps, results;
    std::wstring query;
    void release() {
        Choices{}.swap(results);
        std::wstring{}.swap(query);
    }
    void search() {
        if (indexing.valid() && indexing.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            try { apps = indexing.get(); } catch (...) {}
        }
        results.clear();
        EnumWindows(candidate,reinterpret_cast<LPARAM>(&results));
        results.insert(results.end(),apps.begin(),apps.end());
        for (auto &item : results) {
            item.score = fuzzy(item.name,query);
            if (item.window) item.score = std::max(item.score,fuzzy(item.detail,query));
        }
        results.erase(std::remove_if(results.begin(),results.end(),[](auto &v){return v.score<0;}),results.end());
        std::stable_sort(results.begin(),results.end(),[](auto &a,auto &b){return a.score>b.score;});
    }
};
}
