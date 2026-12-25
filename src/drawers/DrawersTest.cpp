#include "Drawers.h"
#include <cassert>
using namespace argos::drawers;
int main()
{
    Rect work{-800, 0, 0, 600};
    auto a = DrawerLayout::place(Kind::Calendar, {-800, 10, -760, 40}, work);
    assert(!a.above && a.bounds.top == 48 && a.bounds.left == -788 && a.bounds.right == -452 && a.shadowAlpha == .2f);
    auto b = DrawerLayout::place(Kind::System, {-30, 550, 0, 590}, work, 3, true);
    assert(b.above && b.bounds.bottom == 542 && b.bounds.right == -12 && b.bounds.left == -788 && !b.shadowAlpha);
    b.wheel(999);
    assert(b.scroll == b.maxScroll && b.scroll > 0);
    b.wheel(-999);
    assert(!b.scroll);
    DrawerController c;
    int focus = 0;
    assert(c.key(13, 100, false, [&] { ++focus; }));
    assert(c.offset(100, false, false) == -4 && c.opacity(170, false) == .75f && c.opacity(240, false) == 1);
    assert(c.key(27, 240, false) && focus == 1 && c.opacity(290, false) == .75f && !c.opacity(340, false));
    assert(!c.key(27, 350, true) && c.key(32, 350, true) && c.opacity(350, true) == 1 && c.key(27, 351, true) &&
           !c.opacity(351, true));
    Calendar cal({2024, 2, 29});
    auto grid = cal.grid();
    assert(grid[4].day == 1 && grid[32].outline && grid[32].underline && !grid[33].day);
    assert(cal.key(39) && cal.selected.month == 3 && cal.selected.day == 1);
    assert(cal.key(38) && cal.selected.day == 23 && cal.key(40) && cal.key(37) && cal.selected == cal.today);
    Calendar century({2100, 1, 31});
    century.month(1);
    assert(century.selected.day == 28);
    assert(Media::command(37, -1) == 0 && Media::command(39, -1) == 2);
    assert(Media::command(32, -1) == 1 && Media::command(27, 1) == -1);
    const wchar_t *names[] = {L"Previous", L"Play/Pause", L"Next"};
    int keys[] = {0xb1, 0xb3, 0xb0};
    for (int i = 0; i < 3; ++i)
    {
        assert(Media::command(13, i) == i && Media::command(32, i) == i);
        assert(std::wstring(Media::controls[i].name) == names[i] && Media::controls[i].key == keys[i]);
    }
    Media media;
    media.duration = 300;
    media.scrub(.5f);
    assert(media.elapsed == 150);
    System sys;
    sys.percent[0] = 0;
    assert(sys.value(0) == "0 %" && sys.value(1) == "Unavailable");
}
