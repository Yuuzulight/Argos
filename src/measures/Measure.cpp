#include "Desktop.h"
#include "measures/Measure.h"
#include <windows.h>
#include <cwchar>
#include <ctime>
#include "measures/Gpu.h"

using namespace argos;

namespace {

class ClockMeasure : public Measure {
    std::wstring format;
    std::wstring text;
public:
    explicit ClockMeasure(std::wstring f) : format(std::move(f)) {}
    void Update() override {
        auto now = std::time(nullptr);
        std::tm local{};
        wchar_t buf[512]{};
        text = !localtime_s(&local, &now) && std::wcsftime(buf, 512, format.c_str(), &local)
            ? buf : L"N/A";
    }
    std::wstring ValueText() const override { return text; }
    double ValueFraction() const override { return 0; }
};

class CPUUsageMeasure : public Measure {
public:
    void Update() override {
        FILETIME idleTime, kernelTime, userTime;
        if (!GetSystemTimes(&idleTime, &kernelTime, &userTime)) {
            return;
        }
        ULONGLONG idle = ToULL(idleTime);
        // lpKernelTime includes idle time on Windows, so kernel+user is the
        // right "total" denominator and (total - idleDelta) is busy time.
        ULONGLONG total = ToULL(kernelTime) + ToULL(userTime);

        if (m_haveSample) {
            ULONGLONG idleDelta = idle - m_lastIdle;
            ULONGLONG totalDelta = total - m_lastTotal;
            m_fraction = totalDelta == 0 ? 0.0
                                          : 1.0 - (static_cast<double>(idleDelta) / totalDelta);
        }
        m_lastIdle = idle;
        m_lastTotal = total;
        m_haveSample = true;
    }
    std::wstring ValueText() const override {
        wchar_t buf[8];
        swprintf_s(buf, L"%d%%", static_cast<int>(m_fraction * 100.0 + 0.5));
        return buf;
    }
    double ValueFraction() const override {
        return m_fraction;
    }

private:
    static ULONGLONG ToULL(const FILETIME& ft) {
        return (static_cast<ULONGLONG>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
    }

    bool m_haveSample = false;
    ULONGLONG m_lastIdle = 0;
    ULONGLONG m_lastTotal = 0;
    double m_fraction = 0.0;
};

class MemoryUsageMeasure : public Measure {
public:
    void Update() override {
        MEMORYSTATUSEX status{};
        status.dwLength = sizeof(status);
        if (GlobalMemoryStatusEx(&status)) {
            m_fraction = status.dwMemoryLoad / 100.0;
        }
    }
    std::wstring ValueText() const override {
        wchar_t buf[8];
        swprintf_s(buf, L"%d%%", static_cast<int>(m_fraction * 100.0 + 0.5));
        return buf;
    }
    double ValueFraction() const override {
        return m_fraction;
    }

private:
    double m_fraction = 0.0;
};

class DiskUsageMeasure : public Measure {
public:
    explicit DiskUsageMeasure(std::wstring rootPath) : m_rootPath(std::move(rootPath)) {}

    void Update() override {
        ULARGE_INTEGER freeBytes{}, totalBytes{};
        if (GetDiskFreeSpaceExW(m_rootPath.c_str(), nullptr, &totalBytes, &freeBytes) &&
            totalBytes.QuadPart != 0) {
            ULONGLONG used = totalBytes.QuadPart - freeBytes.QuadPart;
            m_fraction = static_cast<double>(used) / static_cast<double>(totalBytes.QuadPart);
        }
    }
    std::wstring ValueText() const override {
        wchar_t buf[8];
        swprintf_s(buf, L"%d%%", static_cast<int>(m_fraction * 100.0 + 0.5));
        return buf;
    }
    double ValueFraction() const override {
        return m_fraction;
    }

private:
    std::wstring m_rootPath;
    double m_fraction = 0.0;
};

}

std::wstring argos::ToWide(const std::string& s) {
    if (s.empty()) return L"";
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    if (len <= 0) return L"";
    std::wstring w(len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), len);
    w.resize(len - 1); // drop the null terminator MultiByteToWideChar counted
    return w;
}

std::unique_ptr<Measure> argos::CreateMeasure(const std::string& className, const IniSection& config,
                                               std::string& outError) {
    if (auto desktop = DesktopMeasure(className)) return desktop;
    if (className == "GPUUsage") return NativeGpu(Metric::Usage);
    if (className == "VRAMUsage") return NativeGpu(Metric::Memory);
    if (className == "GPUTemp") return NativeGpu(Metric::Temperature);
    if (className == "Clock") {
        auto key = config.Find("Format");
        auto format = key ? ToWide(*key) : L"%H:%M:%S";
        // UCRT may invoke its invalid parameter handler on unknown directives.
        bool valid = !format.empty() && format.size() <= 128 && format.find(L'\0') == std::wstring::npos;
        for (size_t i = 0; valid && i < format.size(); ++i) {
            if (format[i] == L'%')
                valid = ++i < format.size() && std::wcschr(L"aAbBcdHIjmMpSUwWxXyY%", format[i]);
        }
        if (!valid) {
            outError = "invalid Clock Format";
            return nullptr;
        }
        return std::make_unique<ClockMeasure>(format);
    }
    if (className == "CPUUsage") {
        return std::make_unique<CPUUsageMeasure>();
    }
    if (className == "MemoryUsage") {
        return std::make_unique<MemoryUsageMeasure>();
    }
    if (className == "DiskUsage") {
        const std::string* drive = config.Find("Drive");
        std::string letter = (drive && !drive->empty()) ? drive->substr(0, 1) : "C";
        std::wstring root = ToWide(letter) + L":\\";
        return std::make_unique<DiskUsageMeasure>(root);
    }
    outError = "unknown measure class \"" + className + "\"";
    return nullptr;
}
