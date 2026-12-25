#include "gaming/Throttle.h"
#include "measures/Gpu.h"
#include "meters/VisualKind.h"
#include "watcher/SkinWatcher.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <windows.h>
using namespace argos;
namespace fs = std::filesystem;
int main()
{
    assert(SelectVisual("Ring") == VisualKind::Arc);
    assert(SelectVisual("Ring") == SelectVisual("Arc"));
    assert(SelectVisual("Radial") == VisualKind::Arc);
    int calls = 0;
    std::optional<Reading> primary, secondary;
    auto first = [&](Metric) { return primary; };
    auto backup = [&](Metric) {
        ++calls;
        return secondary;
    };
    auto memory = MakeGpu(Metric::Memory, first, backup);
    memory->Update();
    assert(memory->ValueText() == L"N/A" && memory->ValueFraction() == 0 && calls == 1);
    secondary = Reading{1048576, 4194304, true};
    memory->Update();
    assert(memory->ValueText() == L"1 MiB (process)" && memory->ValueFraction() == .25 && calls == 2);
    primary = Reading{2097152, 4194304};
    memory->Update();
    assert(memory->ValueText() == L"2 MiB" && memory->ValueFraction() == .5 && calls == 2);
    for (auto m : {Metric::Temperature, Metric::Usage})
    {
        auto gpu = MakeGpu(m, first, backup);
        primary = Reading{105, 100};
        gpu->Update();
        assert(gpu->ValueText() == (m == Metric::Usage ? L"105%" : L"105 C") && gpu->ValueFraction() == 1);
        primary.reset();
        gpu->Update();
        assert(gpu->ValueText() == L"N/A" && calls == 2);
    }
    std::string error;
    auto clock = [&](std::string format) {
        return CreateMeasure("Clock", IniSection{"time", {{"Format", format}}}, error);
    };
    assert(!clock("%") && !clock("%Q") && !clock(std::string(129, 'a')) && !clock(""));
    auto c = clock("%% %Y-%m-%d");
    c->Update();
    assert(c->ValueText().size() == 12 && c->ValueText()[0] == '%');
    auto normal = CreateMeasure("Clock", {}, error);
    normal->Update();
    assert(normal->ValueText().size() == 8);
    bool full = false, game = false;
    Throttle t{[&] { return full; }, [&](const std::wstring &name) { return game && name == L"example.exe"; }};
    auto tick = [&] { return t.Poll(L"example.exe"); };
    assert(!tick());
    full = true;
    assert(tick() && t.paused && !tick());
    game = true;
    full = false;
    assert(!tick() && t.paused);
    game = false;
    assert(tick() && !t.paused);
    game = true;
    assert(tick() && t.paused);
    auto root = fs::temp_directory_path() / ("argos-watch-" + std::to_string(GetCurrentProcessId()));
    assert(fs::create_directory(root));
    {
        SkinWatcher watch(root.wstring());
        auto path = root / "skin.ini";
        for (int i = 0; i < 2; ++i)
        {
            std::ofstream(path) << i;
            for (int j = 0; j < 30; ++j)
            {
                Sleep(2);
                assert(!watch.Poll(100 + i * 100));
            }
        }
        assert(!watch.Poll(349));
        assert(watch.Poll(350));
        assert(!watch.Poll(501));
        fs::remove(path);
    }
    fs::remove(root);
}
