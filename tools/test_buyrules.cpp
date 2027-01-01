#include "../source/src/buyrules.h"
#include <cassert>
#include <cstdio>
int main()
{
    assert(roundkeepweapon(true, 0, 1));
    assert(roundkeepweapon(true, 1, 0));
    assert(!roundkeepweapon(false, 30, 30));
    assert(!roundkeepweapon(true, 0, 0));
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
    // Offline 2v2: a human death does not resolve a round while a friendly bot lives.
    TeamRound local;
    BuyAccount human, friendly, enemy1, enemy2;
    local.begin(0);
    assert(local.ready(ROUND_PREPARE, 0, 2, 2));
    local.fight(ROUND_PREPARE);
    assert(human.spend(BUY_SHOTGUN) && human.points == 100);
    assert(friendly.spend(BUY_SUBGUN) && friendly.points == 0);
    assert(!local.resolve(3100, 1, 2));
    friendly.credit(BUY_KILL_REWARD);
    assert(!local.resolve(3200, 1, 1));
    friendly.credit(BUY_KILL_REWARD);
    assert(local.resolve(3300, 1, 0));
    human.credit(BUY_WIN_REWARD); friendly.credit(BUY_WIN_REWARD);
    enemy1.credit(BUY_LOSS_REWARD); enemy2.credit(BUY_LOSS_REWARD);
    assert(human.points == 1600 && friendly.points == 2100);
    assert(enemy1.points == 1950 && enemy2.points == 1950);
    assert(!local.resolve(3400, 1, 0));
    assert(!local.canStart(8299, 600000, 2, 2));
    assert(local.canStart(8300, 600000, 2, 2));
    local.begin(8300);
    human.round(); friendly.round();
    assert(human.points == 1600 && friendly.points == 2100);
    std::puts("Buy rules: all assertions passed");
}
