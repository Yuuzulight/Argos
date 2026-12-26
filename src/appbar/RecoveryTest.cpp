#define NOMINMAX
#include "Recovery.h"
#include <cassert>
using namespace argos;

struct Clock {
    ULONGLONG elapsed = 0;
    void wait(DWORD ms) {
        assert(ms && ms <= 200 && elapsed + ms <= closeBudgetMs);
        elapsed += ms;
    }
};

void deadHelper() {
    Watchdog guard;
    guard.attemptedHide = true;
    assert(!guard.alive());
    Clock clock;
    unsigned passes = 0, shows = 0, clears = 0;
    bool queued = false, owned = true;
    auto restore = [&](ULONGLONG deadline) {
        assert(owned && clock.elapsed < deadline);
        ++passes;
        return restoreTray(queued, passes == 4,
            [&]{ return ++shows > 1; }, [&]{ queued = true; },
            [&]{ ++clears; owned = false; return true; });
    };
    auto now = [&]{ return clock.elapsed; };
    auto wait = [&](DWORD ms){ assert(owned); clock.wait(ms); };
    guard.releaseWith(restore,now,wait);
    assert(!owned && !guard.exhausted && passes == 4 && shows == 3 && clears == 1);
    guard.releaseWith(restore,now,wait);
    assert(passes == 4 && clears == 1);
}

// No thread facility is supplied. Even when creating a worker is impossible,
// release runs entirely on this caller and returns a sticky failure.
void noWorkerAvailable(DWORD requestCost, unsigned expected, ULONGLONG duration) {
    Watchdog guard;
    guard.attemptedHide = true;
    Clock clock;
    unsigned calls = 0;
    bool owned = true;
    guard.releaseWith([&](ULONGLONG deadline) {
        assert(clock.elapsed < deadline && deadline == closeBudgetMs);
        ++calls;
        return restoreTray(false,false,[&] {
            clock.elapsed += requestCost;
            return false;
        }, []{ assert(false); }, [&]{ owned = false; return true; });
    }, [&]{ return clock.elapsed; }, [&](DWORD ms){ clock.wait(ms); });
    assert(guard.exhausted && owned && calls == expected && calls <= closeAttempts);
    assert(clock.elapsed == duration && clock.elapsed <= closeBudgetMs);
    guard.release();
    assert(guard.exhausted);
}

int main() {
    deadHelper();
    noWorkerAvailable(0,10,1375);
    noWorkerAvailable(220,5,1500);
}
