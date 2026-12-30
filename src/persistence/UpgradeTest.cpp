#define NOMINMAX
#include "manager/ManagerV2Model.h"
#include "persistence/State.h"
#include "persistence/SeedSkins.h"
#include <cassert>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <shlobj.h>

namespace fs = std::filesystem;
using namespace argos;

static std::string ReadFixture(const fs::path& file) {
    std::ifstream input(file, std::ios::binary);
    assert(input);
    return std::string(std::istreambuf_iterator<char>(input), {});
}

static void Settings(const fs::path& path) {
    const std::string appearance = "[Appearance]\nTheme=2\nScale=125\nTint=98\n[Layout]\nProfile=1\n";
    const std::string games = "[Gaming]\nApp=0,Old Game.exe\nApp=1,Test.exe\n";
    const auto v10 = appearance + games;
    const auto v11 = appearance + "WorkspaceBackend=Komorebi\n" + games;
    const auto v12 = appearance + "WorkspaceBackend=Komorebi\nreplace_taskbar=true\n"
        "switcher_modifiers=6\nswitcher_key=75\n" + games;
    for (auto& bytes : {v10, v11, v12}) {
        std::ofstream(path, std::ios::binary) << bytes;
        ManagerV2Model m;
        assert(m.load(path));
        auto& p = m.applied();
        assert(p.scale == 125 && p.theme == 2 && p.tint == 98 && p.profile == 1);
        assert(p.games.size() == 2 && p.processes() == L"Test.exe");
        assert(p.workspaceBackend == (bytes == v10 ? "Auto" : "Komorebi"));
        assert(p.replaceTaskbar == (bytes == v12));
        assert(p.modifiers == (bytes == v12 ? 6 : MOD_ALT) && p.key == (bytes == v12 ? 75 : VK_SPACE));
        assert(m.apply(path) && m.apply(path) && ReadFixture(path) == bytes);
    }

    const std::string custom = "; keep\r\n[Appearance]\nTheme=2\nCustom = #00FF00\r\n"
        "[Layout]\nProfile=1\nFuture=on\n[Gaming]\nOther=42\nApp=1,Game.exe\n[Extension]\nKey=a=b";
    std::ofstream(path, std::ios::binary) << custom;
    ManagerV2Model m;
    assert(m.load(path) && m.live().theme == 2 && m.live().scale == 100 && m.live().tint == 100);
    assert(m.appearance(2, 115, 100, 1));
    m.toggle(0);
    m.replacement(true);
    auto tmp = path.wstring() + L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    std::ofstream(fs::path(tmp)) << "interrupted";
    assert(!m.apply(path) && ReadFixture(path) == custom && ReadFixture(tmp) == "interrupted");
    fs::remove(tmp);
    m.revert();
    assert(m.appearance(2, 115, 100, 1));
    m.toggle(0);
    m.replacement(true);
    assert(m.apply(path));
    auto updated = ReadFixture(path);
    for (auto token : {"; keep\r\n", "Custom = #00FF00\r\n", "Future=on\n", "Other=42\n", "[Extension]\nKey=a=b"})
        assert(updated.find(token) != updated.npos);
    assert(m.load(path) && m.live().scale == 115 && m.live().replaceTaskbar && !m.live().games[0].enabled);
    m.remove(0);
    assert(m.apply(path) && m.load(path) && m.live().games.empty());
    assert(m.add(L"New.exe") && m.apply(path) && m.load(path) && m.live().processes() == L"New.exe");
    for (auto invalid : {"Theme=1\nTheme=2", "Scale=", "Tint=bad", "Theme=3\nTint=bad"}) {
        auto broken = std::string("[Appearance]\n") + invalid + "\n[Layout]\nProfile=0\n[Gaming]\n";
        std::ofstream(path, std::ios::binary) << broken;
        assert(!m.load(path));
        m.revert();
        assert(!m.apply(path) && ReadFixture(path) == broken);
    }
}

static void Layout(const fs::path& path) {
    std::string bytes = "[Skin:Clock]\nEnabled=1\nMonitor=3\nX=-22\nY=130\nClickThrough=1\nTopmost=0\n"
                        "Custom=keep\n[Future]\nVersion=3\n";
    std::ofstream(path, std::ios::binary) << bytes;
    Profile p;
    assert(p.Open(path) && p.SaveOnExit(true) && ReadFixture(path) == bytes);
    auto& clock = p.widgets.at(L"Clock");
    assert(clock.x == -22 && clock.monitor == 3 && !clock.locked && clock.clickThrough && !clock.topmost);
    clock.locked = true;
    assert(p.SaveChanges());
    auto updated = ReadFixture(path);
    assert(updated.find("Custom=keep\n[Future]\nVersion=3\n") != updated.npos);
    assert(LoadState(path)->at(L"Clock").locked);
    std::ofstream(path, std::ios::binary) << bytes;
    clock.x = 7;
    assert(!p.SaveChanges() && ReadFixture(path) == bytes);
    std::ofstream(path) << "[broken";
    assert(!p.SaveOnExit(true) && ReadFixture(path) == "[broken");
}

enum class Startup { Custom, Fresh, Edit, Bar };

static bool Launch(const fs::path& install, Startup mode) {
    bool bar = mode == Startup::Bar;
    auto exe = install / (bar ? L"argos_bar.exe" : L"ArgosManager.exe");
    auto command = L"\"" + exe.wstring() + L"\"";
    if (mode == Startup::Custom) command += L" \"" + (install / "skins").wstring() + L"\"";
    if (bar) command += L" --solid --normal";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION child{};
    if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE, 0,
                        nullptr, nullptr, &si, &child)) return false;
    bool ok = false;
    for (int i = 0; i < 100 && !ok; ++i) {
        Sleep(50);
        HWND window = nullptr;
        while ((window = FindWindowExW(nullptr, window, bar ? L"ArgosPills" : L"ArgosD2DWindowClass", nullptr))) {
            DWORD pid = 0;
            GetWindowThreadProcessId(window, &pid);
            if (pid != child.dwProcessId || !IsWindowVisible(window)) continue;
            if (bar) {
                ok = WaitForSingleObject(child.hProcess, 500) == WAIT_TIMEOUT &&
                     PostMessageW(window, WM_CLOSE, 0, 0);
                break;
            }
            // SettingsPanel's theme selector and Apply button.
            HWND theme = GetDlgItem(window, 101), apply = GetDlgItem(window, 111);
            if (theme && apply && IsWindowEnabled(apply) && SendMessageW(theme, CB_GETCURSEL, 0, 0) == (mode == Startup::Fresh ? 0 : 2)) {
                if (mode == Startup::Edit) {
                    if (SendMessageW(theme, CB_SETCURSEL, 1, 0) != 1) break;
                    SendMessageW(window, WM_COMMAND, MAKEWPARAM(101, CBN_SELCHANGE), LPARAM(theme));
                }
                SendMessageW(window, WM_COMMAND, MAKEWPARAM(111, BN_CLICKED), LPARAM(apply));
                ok = IsWindowEnabled(apply);
            }
            break;
        }
    }
    if (!bar) PostThreadMessageW(child.dwThreadId, WM_QUIT, 0, 0);
    if (WaitForSingleObject(child.hProcess, 3000) != WAIT_OBJECT_0) {
        TerminateProcess(child.hProcess, 1);
        ok = false;
    }
    DWORD exitCode = 1;
    GetExitCodeProcess(child.hProcess, &exitCode);
    CloseHandle(child.hThread);
    CloseHandle(child.hProcess);
    return ok && !exitCode;
}

// Only an ephemeral GitHub-hosted runner can opt into real known-folder
// lookup. Refuse to use any existing profile. Local CTest stays in custom mode.
static void HostedSmoke(const fs::path& install) {
    char flag[32]{};
    DWORD requested = GetEnvironmentVariableA("ARGOS_HOSTED_SMOKE", flag, sizeof(flag));
    if (!requested) return;
    assert(requested == 13 && std::string(flag) == "github-hosted");
    assert(GetEnvironmentVariableA("GITHUB_ACTIONS", flag, sizeof(flag)) == 4 && std::string(flag) == "true");
    PWSTR path{};
    assert(SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &path)));
    fs::path local(path);
    CoTaskMemFree(path);
    auto profile = local / "Argos";
    assert(fs::create_directory(profile));
    auto skins = profile / "Skins";
    auto settings = profile / "settings.ini";
    std::cout << "Launching packaged Manager in new hosted LocalAppData profile" << std::endl;
    assert(Launch(install, Startup::Fresh));
    ManagerV2Model model;
    assert(model.load(settings) && model.live().theme == 0 && model.live().games.size() == 2);
    for (auto name : {"Clock", "CPU", "RAM", "Disk"})
        assert(ReadFixture(skins / name / "skin.ini") == ReadFixture(install / "defaults" / "skins" / name / "skin.ini"));

    auto fixtures = install / "skins";
    auto state = ReadFixture(fixtures / "state.ini");
    auto expected = ReadFixture(fixtures / "settings.ini");
    auto clock = skins / "Clock" / "skin.ini";
    auto customized = ReadFixture(clock) + "\n; user customization\n";
    std::ofstream(clock, std::ios::binary) << customized;
    std::ofstream(settings, std::ios::binary) << expected;
    std::ofstream(profile / "state.ini", std::ios::binary) << state;
    assert(fs::copy_file(fixtures / "theme.ini", skins / "theme.ini"));
    std::cout << "Applying theme in populated hosted profile" << std::endl;
    assert(Launch(install, Startup::Edit));
    expected.replace(expected.find("Theme=2"), 7, "Theme=1");
    auto verify = [&] {
        auto actual = ReadFixture(settings);
        if (actual != expected) {
            auto diff = std::mismatch(expected.begin(), expected.end(), actual.begin(), actual.end());
            std::cerr << "Settings size " << actual.size() << ", expected " << expected.size()
                      << ", first mismatch at byte " << (diff.first - expected.begin()) << std::endl;
        }
        assert(actual == expected);
        assert(ReadFixture(profile / "state.ini") == state && ReadFixture(clock) == customized);
        assert(ReadFixture(skins / "theme.ini") == ReadFixture(fixtures / "theme.ini"));
    };
    verify();
    std::cout << "Hosted default Manager startup, sample seeding and theme Apply passed" << std::endl;
    if (GetShellWindow() && FindWindowW(L"Shell_TrayWnd", nullptr)) {
        assert(fs::create_directory(local / "MashironLabs"));
        assert(model.load(settings) && !model.live().replaceTaskbar);
        assert(Launch(install, Startup::Bar));
        verify();
        assert(fs::is_directory(local / "MashironLabs" / "Argos" / "status"));
        std::cout << "Hosted bar started and closed with profile intact" << std::endl;
    } else {
        std::cout << "Bar launch skipped because the runner has no Explorer shell" << std::endl;
    }
    // The disposable VM owns the synthetic profile until teardown.
}

int wmain(int argc, wchar_t** argv) {
    assert(argc == 5);
    fs::path install = argv[1];
    fs::path profile = argv[2];
    assert(fs::create_directory(profile));
    auto samples = fs::path(argv[3]) / "defaults" / "skins";
    assert(SeedSkins(samples, profile / "Skins"));
    for (auto name : {"Clock", "CPU", "RAM", "Disk"})
        assert(ReadFixture(profile / "Skins" / name / "skin.ini") == ReadFixture(samples / name / "skin.ini"));
    auto cpu = profile / "Skins" / "CPU" / "skin.ini";
    std::ofstream(cpu) << "edited";
    assert(SeedSkins(samples, profile / "Skins") && ReadFixture(cpu) == "edited");
    Settings(profile / "settings.ini");
    Layout(profile / "state.ini");
    assert(Launch(install, Startup::Custom));
    if (std::wstring(argv[4]) == L"2") HostedSmoke(install);
    return 0;
}
