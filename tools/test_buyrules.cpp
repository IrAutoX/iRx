#include "../source/src/buyrules.h"
#include <cassert>
#include <cstdio>
int main()
{
    BuyAccount a;
    assert(a.points == BUY_START_POINTS);
    assert(!a.spend(-1) && !a.spend(BUY_NUM));
    assert(!a.spend(BUY_SNIPER));
    assert(a.spend(BUY_GRENADE) && a.points == 700);
    assert(a.spend(BUY_ARMOUR) && a.points == 50);
    assert(!a.spend(BUY_AMMO));
    a.credit(BUY_KILL_REWARD); assert(a.points == 350);
    a.credit(BUY_WIN_REWARD); assert(a.points == 1850);
    a.credit(1000000000); assert(a.points == BUY_MAX_POINTS);
    a.grenades = 2; a.round(); assert(a.grenades == 0 && a.points == BUY_MAX_POINTS);
    assert(buywindow(ROUND_START, -50));
    assert(buywindow(ROUND_LIVE, 0) && buywindow(ROUND_LIVE, BUY_WINDOW-1));
    assert(!buywindow(ROUND_LIVE, -1) && !buywindow(ROUND_LIVE, BUY_WINDOW));
    assert(!buywindow(ROUND_BREAK, 100) && !buywindow(ROUND_WAIT, 0));
    a.reset(); assert(a.points == BUY_START_POINTS && a.grenades == 0);
    std::puts("Buy rules: all assertions passed");
}
