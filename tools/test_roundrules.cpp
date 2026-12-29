#include "../source/src/roundrules.h"
#include <cassert>
#include <cstdio>

int main()
{
    TeamRound r;
    assert(r.phase == ROUND_WAIT && r.remaining(0) == 0);
    assert(!r.canStart(0, 600000, 1, 0));
    assert(!r.canStart(0, 600000, 0, 1));
    assert(r.canStart(1000, 600000, 2, 2));
    r.begin(1000, 600000);
    assert(r.remaining(1000) == 115000 && r.remaining(2000) == 114000);
    assert(!r.canStart(4000, 600000, 2, 1));
    assert(!r.resolve(4000, 1, 2));
    assert(r.resolve(5000, 0, 2));
    assert(r.phase == ROUND_BREAK && r.winner == 1 && r.wins[1] == 1);
    assert(!r.resolve(5001, 0, 2) && r.wins[1] == 1);
    assert(!r.canStart(9999, 600000, 2, 2));
    assert(r.canStart(10000, 600000, 2, 2));
    r.begin(10000, 600000);
    assert(r.resolve(125000, 2, 1));
    assert(r.wins[0] == 1 && r.wins[1] == 1);
    r.begin(130000, 600000);
    assert(r.resolve(245000, 2, 2) && r.winner == -1);
    assert(r.wins[0] == 1 && r.wins[1] == 1);
    r.begin(250000, 600000);
    assert(r.resolve(250100, 0, 0) && r.winner == -1);
    r.wait();
    assert(r.wins[0] == 1 && r.wins[1] == 1);
    assert(!r.canStart(599999, 600000, 2, 0));
    r.begin(599000, 600000);
    assert(r.remaining(599000) == 1000);
    assert(r.resolve(600000, 1, 0));
    assert(!r.canStart(605000, 600000, 1, 1));
    r.reset();
    assert(r.phase == ROUND_WAIT && r.wins[0] == 0 && r.wins[1] == 0);
    std::puts("Round rules: all assertions passed");
}
