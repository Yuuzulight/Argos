#include "measures/Gpu.h"
#include "PassiveStats.h"
#include <algorithm>
#include <cmath>
#include <dxgi1_4.h>
#include <windows.h>
#include <wrl/client.h>
namespace argos
{
namespace
{
class Gpu final : public Measure
{
    Metric metric;
    Probe primary, fallback;
    std::optional<Reading> sample;

  public:
    Gpu(Metric m, Probe p, Probe f) : metric(m), primary(std::move(p)), fallback(std::move(f))
    {
    }
    void Update() override
    {
        sample = primary(metric);
        if (!sample && metric == Metric::Memory)
            sample = fallback(metric);
        if (sample && !(sample->maximum > 0))
            sample.reset();
    }
    double ValueFraction() const override
    {
        return sample ? std::clamp(sample->value / sample->maximum, 0., 1.) : 0.;
    }
    std::wstring ValueText() const override
    {
        if (!sample)
            return L"N/A";
        if (metric == Metric::Memory)
            return std::to_wstring(std::llround(sample->value / 1048576)) +
                   (sample->process ? L" MiB (process)" : L" MiB");
        return std::to_wstring(std::llround(sample->value)) + (metric == Metric::Usage ? L"%" : L" C");
    }
};
// Minimal nvml.dll C ABI. Resolve only on the first requested sample.
struct Nvml
{
    HMODULE dll = LoadLibraryExW(L"nvml.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    void *device = nullptr;
    using Status = int(__cdecl *)();
    Status shutdown = nullptr;
    template <class T> T symbol(const char *name)
    {
        return reinterpret_cast<T>(GetProcAddress(dll, name));
    }
    Nvml()
    {
        if (!dll)
            return;
        auto init = symbol<Status>("nvmlInit_v2");
        auto stop = symbol<Status>("nvmlShutdown");
        auto get = symbol<int(__cdecl *)(unsigned, void **)>("nvmlDeviceGetHandleByIndex_v2");
        if (init && stop && get && !init())
        {
            shutdown = stop;
            if (get(0, &device))
                device = nullptr;
        }
    }
    ~Nvml()
    {
        if (shutdown)
            shutdown();
        if (dll)
            FreeLibrary(dll);
    }
    std::optional<Reading> read(Metric m)
    {
        if (!device)
            return {};
        if (m == Metric::Usage)
        {
            struct Util
            {
                unsigned gpu, memory;
            } u{};
            auto fn = symbol<int(__cdecl *)(void *, Util *)>("nvmlDeviceGetUtilizationRates");
            if (fn && !fn(device, &u))
                return Reading{double(u.gpu), 100};
        }
        else if (m == Metric::Temperature)
        {
            unsigned c = 0;
            auto fn = symbol<int(__cdecl *)(void *, unsigned, unsigned *)>("nvmlDeviceGetTemperature");
            if (fn && !fn(device, 0, &c))
                return Reading{double(c), 100};
        }
        else
        {
            struct Memory
            {
                unsigned long long total, free, used;
            } v{};
            auto fn = symbol<int(__cdecl *)(void *, Memory *)>("nvmlDeviceGetMemoryInfo");
            if (fn && !fn(device, &v) && v.total)
                return Reading{double(v.used), double(v.total)};
        }
        return {};
    }
};
std::optional<Reading> Dxgi(Metric)
{
    using Microsoft::WRL::ComPtr;
    ComPtr<IDXGIFactory1> factory;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))))
        return {};
    ComPtr<IDXGIAdapter1> adapter;
    for (UINT i = 0; SUCCEEDED(factory->EnumAdapters1(i, adapter.ReleaseAndGetAddressOf())); ++i)
    {
        DXGI_ADAPTER_DESC1 desc{};
        ComPtr<IDXGIAdapter3> gpu;
        DXGI_QUERY_VIDEO_MEMORY_INFO info{};
        if (SUCCEEDED(adapter->GetDesc1(&desc)) && !(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) &&
            SUCCEEDED(adapter.As(&gpu)) &&
            SUCCEEDED(gpu->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &info)) && info.Budget)
            return Reading{double(info.CurrentUsage), double(info.Budget), true};
    }
    return {};
}
} // namespace
std::unique_ptr<Measure> MakeGpu(Metric m, Probe p, Probe f)
{
    return std::make_unique<Gpu>(m, std::move(p), std::move(f));
}
std::unique_ptr<Measure> NativeGpu(Metric m)
{
    return MakeGpu(
        m,
        [](Metric k) {
            static Nvml nv;
            auto value = nv.read(k);
            auto sampled = GetTickCount64();
            if (k != Metric::Temperature && statsMessage()) {
                if (HWND bar = FindWindowW(L"ArgosPills", nullptr)) {
                    int percent = -1;
                    if (value && !value->process && value->maximum > 0)
                        percent = int(std::lround(100 * std::clamp(value->value / value->maximum, 0., 1.)));
                    auto msg = StatsMessage::pack(k == Metric::Memory, percent, sampled);
                    PostMessageW(bar, statsMessage(), msg.header, msg.low);
                }
            }
            return value;
        },
        Dxgi);
}
} // namespace argos
