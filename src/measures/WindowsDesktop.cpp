#define NOMINMAX
#include <winsock2.h>
#include <windows.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <shobjidl.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <wrl/client.h>
#include <cmath>
#include "Desktop.h"
namespace argos {
namespace {
using Microsoft::WRL::ComPtr;
struct Apartment {
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    ~Apartment() {
        if (SUCCEEDED(hr))
            CoUninitialize();
    }
};
std::optional<Workspace> desktops() {
    Apartment apartment;
    ComPtr<IVirtualDesktopManager> manager;
    GUID active{};
    if (FAILED(CoCreateInstance(CLSID_VirtualDesktopManager, nullptr, CLSCTX_ALL,
                                IID_PPV_ARGS(&manager))) ||
        FAILED(manager->GetWindowDesktopId(GetForegroundWindow(), &active)) || active == GUID_NULL)
        return {};
    auto id = [](GUID g) {
        wchar_t buf[40]{};
        StringFromGUID2(g, buf, 40);
        return Text(buf);
    };
    GUID ids[256]{};
    DWORD bytes = sizeof(ids);
    Workspace result{{}, SIZE_MAX};
    if (RegGetValueW(HKEY_CURRENT_USER,
                     LR"(Software\Microsoft\Windows\CurrentVersion\Explorer\VirtualDesktops)",
                     L"VirtualDesktopIDs", RRF_RT_REG_BINARY, nullptr, ids, &bytes) == ERROR_SUCCESS &&
        bytes % sizeof(GUID) == 0) {
        for (size_t i = 0; i < bytes / sizeof(GUID); ++i) {
            if (ids[i] == active)
                result.active = i;
            result.ids.push_back(id(ids[i]));
        }
    }
    if (result.active == SIZE_MAX)
        return Workspace{{id(active)}, 0};
    return result;
}
// Out-of-context callbacks are dispatched on the installing message-loop thread.
// Share one pair of hooks between all skins on that thread.
struct Events {
    static thread_local Events *owner;
    HWINEVENTHOOK foreground{}, name{};
    std::optional<Focus> cache;
    void capture(HWND window) {
        cache.reset();
        if (!window)
            return;
        wchar_t title[4096]{}, path[32768]{};
        GetWindowTextW(window, title, 4096);
        DWORD pid{}, length = 32768;
        GetWindowThreadProcessId(window, &pid);
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        Text app;
        if (process) {
            if (QueryFullProcessImageNameW(process, 0, path, &length)) {
                app = path;
                app.erase(0, app.find_last_of(L'\\') + 1);
            }
            CloseHandle(process);
        }
        cache = Focus{title, app};
    }
    static void CALLBACK event(HWINEVENTHOOK, DWORD type, HWND window, LONG object, LONG, DWORD, DWORD) {
        if (!owner || (type == EVENT_OBJECT_NAMECHANGE && object != OBJID_WINDOW))
            return;
        auto current = GetForegroundWindow();
        if (type == EVENT_SYSTEM_FOREGROUND || current == window)
            owner->capture(current);
    }
    Events() {
        owner = this;
        foreground = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, event, 0,
                                     0, WINEVENT_OUTOFCONTEXT);
        name = SetWinEventHook(EVENT_OBJECT_NAMECHANGE, EVENT_OBJECT_NAMECHANGE, nullptr, event, 0, 0,
                               WINEVENT_OUTOFCONTEXT);
        if (foreground && name)
            capture(GetForegroundWindow());
    }
    ~Events() {
        owner = nullptr;
        if (name)
            UnhookWinEvent(name);
        if (foreground)
            UnhookWinEvent(foreground);
    }
};
thread_local Events *Events::owner = nullptr;
std::optional<Snapshot> network() {
    PMIB_IF_TABLE2 raw = nullptr;
    if (GetIfTable2(&raw) != NO_ERROR || !raw)
        return {};
    std::unique_ptr<MIB_IF_TABLE2, decltype(&FreeMibTable)> table(raw, FreeMibTable);
    Snapshot result{GetTickCount64()};
    for (ULONG i = 0; i < raw->NumEntries; ++i) {
        auto &row = raw->Table[i];
        if (row.OperStatus == IfOperStatusUp && row.Type != IF_TYPE_SOFTWARE_LOOPBACK)
            result.links[row.InterfaceLuid.Value] = {row.InOctets, row.OutOctets};
    }
    return result;
}
std::optional<Battery> power() {
    SYSTEM_POWER_STATUS s{};
    if (!GetSystemPowerStatus(&s) || s.BatteryFlag & 128 || s.BatteryLifePercent > 100)
        return {};
    return Battery{s.BatteryLifePercent, (s.BatteryFlag & 8) != 0,
                   s.ACLineStatus <= 1 ? std::optional<bool>(s.ACLineStatus != 0) : std::nullopt};
}
std::optional<Volume> endpoint(std::optional<Sound> action) {
    Apartment apartment;
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<IMMDevice> device;
    ComPtr<IAudioEndpointVolume> volume;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                IID_PPV_ARGS(&devices))) ||
        FAILED(devices->GetDefaultAudioEndpoint(eRender, eMultimedia, &device)) ||
        FAILED(device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr,
                                reinterpret_cast<void **>(volume.GetAddressOf()))))
        return {};
    BOOL muted;
    float scalar;
    if (FAILED(volume->GetMute(&muted)))
        return {};
    if (action) {
        HRESULT hr = *action == Sound::Up     ? volume->VolumeStepUp(nullptr)
                     : *action == Sound::Down ? volume->VolumeStepDown(nullptr)
                                              : volume->SetMute(!muted, nullptr);
        if (FAILED(hr) || FAILED(volume->GetMute(&muted)))
            return {};
    }
    if (FAILED(volume->GetMasterVolumeLevelScalar(&scalar)) || !std::isfinite(scalar))
        return {};
    return Volume{int(std::round(scalar * 100)), muted != FALSE};
}
} // namespace
std::unique_ptr<Measure> DesktopMeasure(const std::string &name) {
    if (name == "Workspace")
        return std::make_unique<WorkspaceMeasure>(desktops);
    if (name == "ActiveWindow") {
        static thread_local std::weak_ptr<Events> weak;
        auto events = weak.lock();
        if (!events)
            weak = events = std::make_shared<Events>();
        return std::make_unique<ActiveWindowMeasure>([events] { return events->cache; });
    }
    if (name == "Media")
        return NativeMedia();
    if (name == "Network")
        return std::make_unique<NetworkMeasure>(network);
    if (name == "Battery")
        return std::make_unique<BatteryMeasure>(power);
    if (name == "AudioVolume")
        return std::make_unique<AudioVolumeMeasure>([] { return endpoint({}); },
                                                    [](Sound s) { return endpoint(s).has_value(); });
    return {};
}
} // namespace argos
