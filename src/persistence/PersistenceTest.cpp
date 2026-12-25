#include "persistence/AutoStart.h"
#include "persistence/State.h"
#include "skin/IniParser.h"
#include <windows.h>
#include <cassert>
#include <fstream>

using namespace argos;
namespace fs = std::filesystem;

namespace {
struct FakeRun : RunValue {
    std::optional<std::wstring> value = L"";
    int writes = 0;
    int removes = 0;
    bool fail = false;
    std::optional<std::wstring> Read() override { return value; }
    bool Write(const std::wstring& command) override {
        ++writes;
        if (fail) return false;
        value = command;
        return true;
    }
    bool Remove() override {
        ++removes;
        if (fail) return false;
        value = L"";
        return true;
    }
};

void TestStartup() {
    FakeRun run;
    AutoStart startup(run, L"C:\\My Apps\\Argos.exe");
    assert(startup.Enabled() == false);
    assert(startup.Toggle() && startup.Enabled() == true);
    assert(run.value == L"\"C:\\My Apps\\Argos.exe\" --tray");
    run.fail = true;
    assert(!startup.Toggle() && startup.Enabled() == true);
    run.fail = false;
    assert(startup.Toggle() && startup.Enabled() == false);
    run.fail = true;
    assert(!startup.Toggle() && startup.Enabled() == false);
    run.value.reset();
    assert(!startup.Enabled() && !startup.Toggle());
    run.value = L"";
    assert(!AutoStart(run, L"").Toggle());
    assert(!AutoStart(run, std::wstring(260, L'x')).Toggle());
    assert(run.writes == 2 && run.removes == 2);
}

void TestState(const fs::path& root) {
    auto path = root / "state.ini";
    assert(!LoadState(path));
    State state{ { L"Clock", { true, 2, -25, 83, true, false } },
                 { L"\u6642]", {} } };
    assert(SaveState(path, state));
    auto loaded = LoadState(path);
    assert(loaded && loaded->size() == 2 && !loaded->at(L"\u6642]").enabled);
    auto w = loaded->at(L"Clock");
    assert(w.enabled && w.monitor == 2 && w.x == -25 && w.y == 83 && w.clickThrough && !w.topmost);

    // Deny delete sharing: the write succeeds but replacement must fail.
    HANDLE lock = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                              OPEN_EXISTING, 0, nullptr);
    assert(lock != INVALID_HANDLE_VALUE);
    assert(!SaveState(path, {}));
    CloseHandle(lock);
    assert(LoadState(path)->size() == 2);
    assert(std::distance(fs::directory_iterator(root), fs::directory_iterator{}) == 1);
    assert(SaveState(path, {}) && LoadState(path)->empty());
    assert(!SaveState(path, { { L"..\\Clock", {} } }));
    state[L"Clock"].x = 65537;
    assert(!SaveState(path, state) && LoadState(path)->empty());

    auto reject = [&](const std::string& text) {
        std::ofstream(path, std::ios::binary) << text;
        assert(!LoadState(path));
    };
    const std::string valid = "[Skin:A]\nEnabled=1\nMonitor=0\nX=5\nY=1\nClickThrough=0\nTopmost=1\n";
    for (auto bad : { "X=4x", "X=-65537", "X=999999999999", "Enabled=1", "Y=5", "X=" }) {
        auto text = valid;
        reject(text.replace(text.find("X=5"), 3, bad));
    }
    assert(!ParseIni("[A]\n[B]", 1).Ok());
    reject(valid + valid);
    reject(valid + "Topmost=0\n");
    reject(valid + "[bad");
    reject("[Skin:A]\nEnabled=2\nMonitor=0\nX=5\nY=1\nClickThrough=0\nTopmost=1\n");
    reject("[Skin:A]\nEnabled=1\nMonitor=128\nX=5\nY=1\nClickThrough=0\nTopmost=1\n");
    reject(std::string(kMaxIniLineBytes + 1, ' '));
    std::string large;
    while (large.size() <= kMaxIniBytes) large += std::string(4095, ' ') + "\n";
    reject(large);
}
}

int main() {
    TestStartup();
    auto root = fs::temp_directory_path() / ("argos-state-" + std::to_string(GetCurrentProcessId()));
    assert(fs::create_directory(root));
    TestState(root);
    fs::remove_all(root);
}
