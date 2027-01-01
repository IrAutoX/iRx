#include "../source/src/roundrules.h"
#include "../source/src/devicerules.h"
#include <cassert>
#include <cstdio>

int main()
{
    TeamRound r;
    assert(r.phase == ROUND_WAIT && r.remaining(0) == 0);
    assert(!r.canStart(0, 600000, 1, 0));
    assert(!r.canStart(0, 600000, 0, 1));
    assert(r.canStart(1000, 600000, 2, 2));
    r.begin(1000);
    assert(r.phase == ROUND_START && r.remaining(1000) == ROUND_SPAWN_GRACE);
    assert(!r.ready(1001, 1, 1, 2));
    assert(!r.ready(6000, 0, 0, 2));
    assert(!r.resolve(1001, 0, 2));
    assert(!r.ready(1200, 0, 2, 2));
    assert(r.ready(4000, 0, 2, 2));
    r.fight(4000);
    assert(r.phase == ROUND_LIVE && r.remaining(4000) == ROUND_DURATION);
    assert(!r.canStart(4000, 600000, 2, 1));
    assert(!r.resolve(4000, 1, 2));
    // Unequal survivors and an expired clock never decide a round.
    assert(r.remaining(119000) == 0);
    assert(!r.resolve(116200, 1, 2));
    assert(!r.canFinishMatch(600000, 600000));
    assert(!r.resolve(600001, 2, 1));
    assert(r.resolve(600002, 0, 2));
    assert(r.phase == ROUND_BREAK && r.winner == 1 && r.wins[1] == 1);
    assert(!r.resolve(600003, 0, 2) && r.wins[1] == 1);
    assert(!r.canFinishMatch(605001, 600000));
    assert(r.canFinishMatch(605002, 600000));
    assert(!r.canStart(605002, 600000, 2, 2));

    r.reset();
    r.begin(0);
    assert(!r.ready(100, 0, 1, 1));
    assert(r.ready(3000, 0, 1, 1));
    r.fight(3000);
    assert(r.resolve(3120, 1, 0));
    assert(!r.canStart(8119, 600000, 2, 2));
    assert(r.canStart(8120, 600000, 2, 2));
    r.begin(8120);
    assert(!r.ready(8121, 2, 1, 1));
    assert(r.ready(13120, 0, 1, 1));
    r.fight(13120);
    assert(r.resolve(13121, 0, 0) && r.winner == -1);
    assert(r.wins[0] == 1 && r.wins[1] == 0);
    r.wait(20000);
    assert(!r.canStart(19999, 600000, 2, 2));
    assert(r.canStart(20000, 600000, 2, 2));
    r.reset();
    assert(r.phase == ROUND_WAIT && r.wins[0] == 0 && r.wins[1] == 0);
    DeviceRound d;
    assert(!d.use(0,3,7,1,0)); // blue cannot plant
    assert(!d.use(0,3,7,0,-1));
    assert(d.use(0,3,7,0,0)); assert(!d.use(200,4,7,0,0));
    d.tick(100,false); assert(d.phase==DEVICE_IDLE);
    assert(d.use(1000,3,8,0,1));
    for(int t=1150;t<=3500;t+=150) { assert(d.use(t,3,8,0,1)); d.tick(t,true); }
    // Complete from confirmed hold at 3500.
    d.tick(3500,true); assert(d.phase==DEVICE_ARMED);
    assert(d.winner(0,0,1)==-2); // post-plant survives attackers' elimination
    assert(!d.use(3600,4,9,1,0));
    assert(d.use(3600,4,9,1,1));
    d.tick(4300,true); assert(d.phase==DEVICE_ARMED); // release/timeout
    assert(d.use(4400,4,9,1,1));
    for(int t=4550;t<=9400;t+=150) { d.use(t,4,9,1,1); d.tick(t,true); }
    d.tick(9400,true); assert(d.phase==DEVICE_DEFUSED && d.winner(3000,1,1)==1);
    d.reset(); assert(d.winner(0,2,2)==1);
    assert(d.use(1000,3,7,0,0));
    for(int t=1150;t<=3500;t+=150) { d.use(t,3,7,0,0); d.tick(t,true); }
    d.tick(3500,true); assert(d.phase==DEVICE_ARMED);
    d.tick(38500,true); assert(d.phase==DEVICE_BURST && d.winner(2000,1,1)==0);
    r.reset(); r.begin(0); r.fight(3000); assert(r.finish(4000,0)); assert(!r.finish(4001,0));
    std::puts("Round and demolition rules: all assertions passed");
}

