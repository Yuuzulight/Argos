#define NOMINMAX
#include "SettingsPanel.h"
#include <cassert>
using namespace argos;
int main()
{
    ManagerV2Model m;
    assert(!m.live().replaceTaskbar && m.live().modifiers == MOD_ALT && m.live().key == VK_SPACE);
    m.replacement(true);
    auto path = std::filesystem::temp_directory_path() / (L"argos-" + std::to_wstring(GetCurrentProcessId()) + L".ini");
    assert(m.appearance(1, 120, 97, 2));
    assert(!m.appearance(1, 121, 97, 2) && m.strip()->line == 3 && m.live().scale == 120 && !m.apply(path));
    assert(m.appearance(3, 200, 97, 1) && m.live().tint == 100);
    assert(!m.add(L"") && m.add(L"Game.exe") && !m.add(L"game.EXE") && !m.canApply());
    assert(m.add(L"two.exe"));
    m.toggle(0);
    m.remove(0);
    assert(m.undo() && !m.undo() && !m.live().games[0].enabled);
    assert(m.apply(path));
    m.remove(1);
    m.revert();
    assert(m.live().games.size() == 2);
    ManagerV2Model copy;
    assert(copy.load(path) && copy.live().replaceTaskbar && copy.live().processes() == L"two.exe" && copy.live().theme == 3);
    copy.toggle(0);
    assert(!copy.apply(path / L"missing") && copy.applied().processes() == L"two.exe");
    assert(m.apply(path));
    auto contents = [&]() {
        std::ifstream file(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(file), {});
    };
    auto original = contents();
    auto configured = original;
    configured.replace(configured.find("WorkspaceBackend=Auto"), 21, "WorkspaceBackend=Komorebi");
    std::ofstream(path, std::ios::binary) << configured;
    ManagerV2Model backendModel;
    assert(backendModel.load(path) && backendModel.applied().workspaceBackend == "Komorebi");
    assert(backendModel.apply(path) && contents() == configured);
    configured.replace(configured.find("Komorebi"), 8, "Unknown");
    std::ofstream(path, std::ios::binary) << configured;
    assert(!backendModel.load(path));
    configured.erase(configured.find("WorkspaceBackend="), 25);
    std::ofstream(path, std::ios::binary) << configured;
    assert(backendModel.load(path) && backendModel.applied().workspaceBackend == "Auto");
    auto legacy = std::string("[Appearance]\nTheme=1\nScale=100\nTint=98\n[Layout]\nProfile=1\n");
    std::ofstream(path) << legacy << "[Gaming]\n";
    assert(backendModel.load(path) && !backendModel.live().replaceTaskbar);
    std::ofstream(path) << legacy << "replace_taskbar=1\n[Gaming]\n";
    assert(!backendModel.load(path));
    std::ofstream(path) << legacy << "switcher_modifiers=6\nswitcher_key=75\n[Gaming]\n";
    assert(backendModel.load(path) && backendModel.live().key == 75 && backendModel.live().modifiers == 6);
    auto external = original;
    external.replace(external.find("Theme=3"), 7, "Theme=2");
    std::ofstream(path, std::ios::binary) << external;
    assert(!m.apply(path) && !m.canApply() && m.strip()->target == L"Settings" && contents() == external);
    m.revert();
    assert(!m.apply(path) && contents() == external);
    m.revert();
    std::ofstream(path)
        << "; custom settings\n[Appearance]\nTheme=1\n\nScale=103\nTint=98\n[Layout]\nProfile=1\n[Gaming]\n";
    auto malformed = contents();
    assert(!m.apply(path) && m.strip()->line == 5 && m.strip()->field == L"Appearance.Scale" &&
           contents() == malformed);
    assert(!m.load(path) && m.strip()->line == 5 && m.strip()->field == L"Appearance.Scale" &&
           m.strip()->target == L"Scale" && !m.canApply());
    assert(m.live().theme == 3 && m.live().scale == 200);
    m.revert();
    assert(m.canApply() && !m.add(L"../test.exe"));
    ManagerV2Model fresh;
    assert(!fresh.apply(path) && contents() == malformed);
    std::filesystem::remove(path);
    m.revert();
    assert(!m.apply(path) && !std::filesystem::exists(path));
    RECT primary{0, 0, 1200, 800}, secondary{-800, 20, 0, 600};
    EditMode::ProfileCursor vertical, horizontal;
    assert(vertical.place(primary, 0, 100, 300)->top == 12);
    assert(vertical.place(primary, 0, 100, 100)->top == 324);
    assert(horizontal.place(primary, 2, 300, 100)->left == 12);
    assert(horizontal.place(primary, 2, 100, 100)->left == 324);
    for (int profile : {0, 1})
    {
        EditMode::ProfileCursor cursor;
        auto first = cursor.place(primary, profile, 200, 400);
        auto second = cursor.place(primary, profile, 150, 390);
        assert(first && second);
        auto check = [&](RECT r, LONG left, LONG width, LONG height) {
            assert(r.left == left && r.top == 12 && r.right - r.left == width && r.bottom - r.top == height);
            assert(r.left >= primary.left && r.top >= primary.top && r.right <= primary.right &&
                   r.bottom <= primary.bottom);
        };
        check(*first, profile == 0 ? 12 : 988, 200, 400);
        check(*second, profile == 0 ? 224 : 826, 150, 390);
        assert(first->right <= second->left || second->right <= first->left);
    }
    EditMode::ProfileCursor mixedWidths, full;
    assert(mixedWidths.place(primary, 0, 300, 200));
    assert(mixedWidths.place(primary, 0, 100, 200));
    assert(mixedWidths.place(primary, 0, 150, 400)->left == 324);
    assert(full.place(primary, 0, 900, 400));
    assert(!full.place(primary, 0, 300, 390));
    assert(full.place(primary, 0, 100, 376)->bottom == 800);
    EditMode edit;
    EditMode::Layout mixed = {{-700, 40, -600, 100}, {-900, 0, 20, 650}, {3000, 0, 4500, 900}};
    edit.rescue(mixed, primary, {primary, secondary});
    assert(mixed[0].left == -700 && mixed[0].top == 40);
    assert(mixed[1].left == -800 && mixed[1].right == 0 && mixed[1].top == 20 && mixed[1].bottom == 600);
    assert(mixed[2].left == 0 && mixed[2].right == 1200 && mixed[2].bottom == 800);
    assert(edit.undo(mixed) && mixed[2].right == 4500);
    edit.toggle();
    assert(edit.guides(0, 100)[1] == 50);
    EditMode::Layout widgets = {{4000, -500, 4100, -400}, {-200, 0, 2000, 3000}};
    edit.rescue(widgets, {-800, 20, 0, 600});
    assert(widgets[0].left == -100 && widgets[0].top == 20 && widgets[1].bottom == 600 && widgets[1].left == -800);
    edit.restoreDefaultSkin(widgets, {});
    assert(edit.undo(widgets) && widgets.size() == 2 && edit.undo(widgets) && widgets[0].left == 4000 &&
           !edit.undo(widgets));
}
