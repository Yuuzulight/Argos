#define NOMINMAX
#include "SettingsPanel.h"
#include <cassert>
using namespace argos;
int main()
{
    ManagerV2Model m;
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
    assert(copy.load(path) && copy.live().processes() == L"two.exe" && copy.live().theme == 3);
    copy.toggle(0);
    assert(!copy.apply(path / L"missing") && copy.applied().processes() == L"two.exe");
    std::filesystem::remove(path);
    EditMode edit;
    edit.toggle();
    assert(edit.guides(0, 100)[1] == 50);
    EditMode::Layout widgets = {{4000, -500, 4100, -400}, {-200, 0, 2000, 3000}};
    edit.rescue(widgets, {-800, 20, 0, 600});
    assert(widgets[0].left == -100 && widgets[0].top == 20 && widgets[1].bottom == 600 && widgets[1].left == -800);
    edit.restoreDefaultSkin(widgets, {});
    assert(edit.undo(widgets) && widgets.size() == 2 && edit.undo(widgets) && widgets[0].left == 4000 &&
           !edit.undo(widgets));
}
