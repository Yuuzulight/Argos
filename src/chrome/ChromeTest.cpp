#ifdef NDEBUG
#error Assertions required
#endif
#include "MediaChrome.h"
#include <cassert>
#include <string>

using namespace argos::chrome;
int main() {
    static_assert(innerRadius(12,4)==8 && innerRadius(4,6)==0);
    constexpr auto shape = notch(40,100,10);
    constexpr auto a = shape.arcs;
    static_assert(a[0].from.x==30 && a[0].from.y==0 && a[0].clockwise);
    static_assert(a[1].from.y==20 && a[1].to.y==30 && !a[1].clockwise);
    static_assert(a[2].from.x==130 && a[2].to.x==140 && !a[2].clockwise);
    static_assert(a[3].to.x==150 && a[3].to.y==0 && a[3].clockwise);
    static_assert(notch(0,12,50).radius==6 && notch(0,100,40).radius==15);
    for (auto arc : a) {
        assert(std::abs(arc.to.x-arc.from.x)==10);
        assert(std::abs(arc.to.y-arc.from.y)==10);
    }
    Workspaces w;
    assert(w.pill(0).width==24 && w.pill(1).width==7);
    w.update(1,100);
    auto mid = w.pill(1).width;
    assert(mid>7 && mid<24 && w.needsFrame());
    w.update(2,0);
    assert(w.pill(1).width==mid);
    w.update(2,199);
    assert(w.needsFrame());
    w.update(2,1);
    assert(!w.needsFrame() && w.pill(2).width==24 && w.pill(1).width==7);
    std::wstring labels;
    for (unsigned i=0;i<5;++i) labels += w.pill(i,Mode::Kanji).label;
    assert(labels==L"\u4e00\u4e8c\u4e09\u56db\u4e94");
    MediaChrome m;
    static_assert(m.clipRadius==9);
    assert(!m.needsFrame());
    for (Motion gate : {Motion{true,false}, Motion{false,true}}) {
        w.update(3,50);
        assert(w.pill(3,Mode::Kanji).emphasis<1);
        w.update(3,0,gate);
        assert(!w.needsFrame() && w.pill(3,Mode::Kanji).emphasis==1);
        w.update(0,0,gate);
        assert(w.pill(0).width==24);
        m.playback(true);
        auto before = m.heights();
        m.tick(80);
        auto bars = m.heights();
        auto angle = m.degrees();
        assert(m.needsFrame() && bars!=before && bars.size()==5);
        for (double h : bars) assert(h>=2 && h<=10);
        m.playback(true,gate);
        m.tick(500);
        assert(!m.needsFrame() && m.heights()==bars && angle==m.degrees());
        m.playback(false);
        m.tick(500);
        assert(!m.needsFrame() && m.heights()==bars && angle==m.degrees());
    }
}
