#define NOMINMAX
#include "Mixer.h"
#include <mmdeviceapi.h>
#include <audiopolicy.h>
#include <endpointvolume.h>
#include <functiondiscoverykeys_devpkey.h>
#include <wrl/client.h>
#include <filesystem>
#include <algorithm>
#include <new>

namespace mixer {
using Microsoft::WRL::ComPtr;
namespace {
constexpr GUID context = {0x93761626, 0x6701, 0x4872, {0x8f, 0x31, 0x22, 0xee, 0x08, 0xf7, 0x61, 0x57}};
struct StringOut {
    LPWSTR value{};
    ~StringOut() { CoTaskMemFree(value); }
};
S identity(IMMDevice *d) {
    StringOut id;
    return d && SUCCEEDED(d->GetId(&id.value)) && id.value ? id.value : L"";
}
S friendly(IMMDevice *d) {
    ComPtr<IPropertyStore> props;
    PROPVARIANT v{};
    S name = L"Unknown output";
    if (SUCCEEDED(d->OpenPropertyStore(STGM_READ, &props)) &&
        SUCCEEDED(props->GetValue(PKEY_Device_FriendlyName, &v)) && v.vt == VT_LPWSTR && v.pwszVal)
        name = v.pwszVal;
    PropVariantClear(&v);
    return name;
}
void identify(IAudioSessionControl2 *c, Channel &row) {
    if (c->IsSystemSoundsSession() == S_OK) {
        row.app = L"system";
        row.label = L"System sounds";
        return;
    }
    row.app = L"session:" + row.id;
    row.label = L"Unknown session";
    DWORD pid{};
    if (c->GetProcessId(&pid) != S_OK)
        return;
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!p)
        return;
    wchar_t path[32768];
    DWORD size = 32768;
    if (QueryFullProcessImageNameW(p, 0, path, &size)) {
        row.app = L"path:" + S(path, size);
        row.label = std::filesystem::path(path).filename().wstring();
    }
    CloseHandle(p);
}
// A callback may outlive Unregister. Its event belongs to the sink, never the HWND.
struct Sink final : IMMNotificationClient,
                    IAudioSessionNotification,
                    IAudioSessionEvents,
                    IAudioEndpointVolumeCallback {
    std::atomic<ULONG> refs{1};
    HANDLE event{};
    explicit Sink(HANDLE shared = nullptr) {
        if (shared)
            DuplicateHandle(GetCurrentProcess(), shared, GetCurrentProcess(), &event, 0, FALSE,
                            DUPLICATE_SAME_ACCESS);
        else
            event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    }
    // Session creation can precede enumeration. Hold the MTA reference until
    // reconciliation, and keep a separate queue for each endpoint binding.
    struct Pending {
        ComPtr<IAudioSessionControl> control;
        Pending *next;
    };
    std::atomic<Pending *> pending{nullptr};
    template <class F> void drain(F consume) {
        auto node = pending.exchange(nullptr);
        while (node) {
            auto next = node->next;
            consume(node->control);
            delete node;
            node = next;
        }
    }
    ~Sink() {
        drain([](auto &) {});
        if (event)
            CloseHandle(event);
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void **out) override {
        if (!out)
            return E_POINTER;
        *out = nullptr;
        if (id == IID_IUnknown || id == __uuidof(IMMNotificationClient))
            *out = static_cast<IMMNotificationClient *>(this);
        else if (id == __uuidof(IAudioSessionNotification))
            *out = static_cast<IAudioSessionNotification *>(this);
        else if (id == __uuidof(IAudioSessionEvents))
            *out = static_cast<IAudioSessionEvents *>(this);
        else if (id == __uuidof(IAudioEndpointVolumeCallback))
            *out = static_cast<IAudioEndpointVolumeCallback *>(this);
        else
            return E_NOINTERFACE;
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override {
        auto n = --refs;
        if (!n)
            delete this;
        return n;
    }
    HRESULT signal(LPCGUID id = nullptr) {
        if (!id || *id != context)
            SetEvent(event);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override { return signal(); }
    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override { return signal(); }
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override { return signal(); }
    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow flow, ERole role, LPCWSTR) override {
        return flow == eRender && role == eMultimedia ? signal() : S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return signal(); }
    HRESULT STDMETHODCALLTYPE OnSessionCreated(IAudioSessionControl *c) override {
        auto node = new (std::nothrow) Pending{c, pending.load()};
        if (node)
            while (!pending.compare_exchange_weak(node->next, node)) {
            }
        return signal();
    }
    HRESULT STDMETHODCALLTYPE OnNotify(PAUDIO_VOLUME_NOTIFICATION_DATA d) override {
        return signal(d ? &d->guidEventContext : nullptr);
    }
    HRESULT STDMETHODCALLTYPE OnDisplayNameChanged(LPCWSTR, LPCGUID id) override { return signal(id); }
    HRESULT STDMETHODCALLTYPE OnIconPathChanged(LPCWSTR, LPCGUID) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnSimpleVolumeChanged(float, BOOL, LPCGUID id) override { return signal(id); }
    HRESULT STDMETHODCALLTYPE OnChannelVolumeChanged(DWORD, float *, DWORD, LPCGUID id) override {
        return signal(id);
    }
    HRESULT STDMETHODCALLTYPE OnGroupingParamChanged(LPCGUID, LPCGUID id) override { return signal(id); }
    HRESULT STDMETHODCALLTYPE OnStateChanged(AudioSessionState) override { return signal(); }
    HRESULT STDMETHODCALLTYPE OnSessionDisconnected(AudioSessionDisconnectReason) override {
        return signal();
    }
};
struct Binding {
    ComPtr<Sink> sink, creation;
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<IAudioSessionManager2> manager;
    ComPtr<IAudioEndpointVolume> master;
    std::map<S, ComPtr<IAudioSessionControl2>> sessions;
    S endpoint;
    bool masterRegistered = false, creationRegistered = false;
    ~Binding() {
        reset();
        if (devices && sink)
            devices->UnregisterEndpointNotificationCallback(sink.Get());
    }
    void reset() {
        if (manager && creation && creationRegistered)
            manager->UnregisterSessionNotification(creation.Get());
        creationRegistered = false;
        creation.Reset();
        for (auto &[id, c] : sessions)
            c->UnregisterAudioSessionNotification(sink.Get());
        sessions.clear();
        manager.Reset();
        if (master && masterRegistered)
            master->UnregisterControlChangeNotify(sink.Get());
        masterRegistered = false;
        master.Reset();
        endpoint.clear();
    }
    S current(IMMDevice **d) {
        if (!devices || FAILED(devices->GetDefaultAudioEndpoint(eRender, eMultimedia, d)))
            return {};
        return identity(*d);
    }
    bool write(const Command &cmd) {
        ComPtr<IMMDevice> d;
        if (current(&d) != endpoint)
            return false;
        return apply(cmd, endpoint, [&](const S &id, int n, bool mute) {
            float v = n / 100.f;
            if (id.empty())
                return master && SUCCEEDED(n < 0 ? master->SetMute(mute, &context)
                                                 : master->SetMasterVolumeLevelScalar(v, &context));
            auto i = sessions.find(id);
            ComPtr<ISimpleAudioVolume> vol;
            AudioSessionState state{};
            if (i == sessions.end() || FAILED(i->second->GetState(&state)) ||
                state != AudioSessionStateActive || FAILED(i->second.As(&vol)))
                return false;
            return SUCCEEDED(n < 0 ? vol->SetMute(mute, &context) : vol->SetMasterVolume(v, &context));
        });
    }
    void retry() {
        reset();
        if (devices && sink)
            devices->UnregisterEndpointNotificationCallback(sink.Get());
        devices.Reset();
    }
    Snapshot query() {
        Snapshot s;
        s.error = L"Audio service unavailable. Retry.";
        if (!sink || !sink->event) {
            reset();
            return s;
        }
        if (!devices) {
            if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                        IID_PPV_ARGS(&devices)))) {
                reset();
                return s;
            }
            if (FAILED(devices->RegisterEndpointNotificationCallback(sink.Get()))) {
                devices.Reset();
                reset();
                return s;
            }
        }
        ComPtr<IMMDeviceCollection> list;
        UINT count{};
        if (FAILED(devices->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &list)) || !list ||
            FAILED(list->GetCount(&count))) {
            reset();
            return s;
        }
        for (UINT i = 0; i < count; i++) {
            ComPtr<IMMDevice> item;
            if (SUCCEEDED(list->Item(i, &item)) && item) {
                auto outId = identity(item.Get());
                if (!outId.empty())
                    s.outputs[std::move(outId)] = friendly(item.Get());
            }
        }
        ComPtr<IMMDevice> d;
        HRESULT result = devices->GetDefaultAudioEndpoint(eRender, eMultimedia, &d);
        if (FAILED(result) || !d) {
            reset();
            if (result == E_NOTFOUND)
                s.error = L"No default output device. Retry.";
            return s;
        }
        auto id = identity(d.Get());
        if (id.empty()) {
            reset();
            return s;
        }
        if (id != endpoint) {
            reset();
            creation.Attach(new (std::nothrow) Sink(sink->event));
            if (!creation || !creation->event ||
                FAILED(d->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, &master)) || !master ||
                FAILED(master->RegisterControlChangeNotify(sink.Get()))) {
                reset();
                return s;
            }
            masterRegistered = true;
            if (FAILED(d->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, &manager)) ||
                !manager || FAILED(manager->RegisterSessionNotification(creation.Get()))) {
                reset();
                return s;
            }
            creationRegistered = true;
            endpoint = id;
        }
        Channel main{L"", L"", L"Master"};
        BOOL mute{};
        ComPtr<IAudioSessionEnumerator> all;
        int n{};
        if (FAILED(master->GetMute(&mute)) || FAILED(master->GetMasterVolumeLevelScalar(&main.scalar)) ||
            FAILED(manager->GetSessionEnumerator(&all)) || !all || FAILED(all->GetCount(&n))) {
            reset();
            return s;
        }
        main.mute = mute;
        s.channels.push_back(main);
        s.endpoint = id;
        s.name = friendly(d.Get());
        s.error.clear();
        auto reconcile = [&](ComPtr<IAudioSessionControl> &raw) {
            ComPtr<IAudioSessionControl2> c;
            StringOut key;
            if (!raw || FAILED(raw.As(&c)) || FAILED(c->GetSessionInstanceIdentifier(&key.value)) ||
                !key.value || !*key.value)
                return;
            if (!sessions.count(key.value)) {
                if (SUCCEEDED(c->RegisterAudioSessionNotification(sink.Get())))
                    sessions.emplace(key.value, c);
                else
                    s.error = L"Could not subscribe to a session.";
            }
        };
        creation->drain(reconcile);
        for (int i = 0; i < n; ++i) {
            ComPtr<IAudioSessionControl> raw;
            if (SUCCEEDED(all->GetSession(i, &raw)))
                reconcile(raw);
        }
        for (auto i = sessions.begin(); i != sessions.end();) {
            auto &[key, c] = *i;
            AudioSessionState state{};
            if (FAILED(c->GetState(&state)) || state == AudioSessionStateExpired) {
                c->UnregisterAudioSessionNotification(sink.Get());
                i = sessions.erase(i);
                continue;
            }
            ++i;
            if (state != AudioSessionStateActive)
                continue;
            ComPtr<ISimpleAudioVolume> vol;
            Channel row;
            row.id = key;
            if (FAILED(c.As(&vol)) || FAILED(vol->GetMasterVolume(&row.scalar)) ||
                FAILED(vol->GetMute(&mute))) {
                s.error = L"Some sessions unavailable";
                continue;
            }
            row.mute = mute;
            identify(c.Get(), row);
            s.channels.push_back(row);
        }
        return s;
    }
};
} // namespace
void Worker::start(HWND h, UINT generation) {
    if (thread.joinable())
        stop();
    state = std::make_shared<State>();
    auto shared = state;
    thread = std::thread([shared, h, generation] {
        FinishGuard done{shared};
        auto post = [&](Snapshot s) {
            {
                std::lock_guard<std::mutex> l(shared->lock);
                shared->latest = std::move(s);
            }
            if (h && !shared->abandoned.load())
                PostMessageW(h, updated, generation, 0);
        };
        if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) {
            Snapshot s;
            s.error = L"Audio service unavailable";
            post(s);
            return;
        }
        {
            Binding b;
            b.sink.Attach(new (std::nothrow) Sink);
            if (!b.sink || !b.sink->event) {
                Snapshot s;
                s.error = L"Audio service unavailable";
                post(s);
            } else {
                run(*shared, h, generation, b, b.sink->event);
            }
        }
        CoUninitialize();
    });
}
} // namespace mixer
