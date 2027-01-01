#ifndef IRX_BUYRULES_H
#define IRX_BUYRULES_H

#include "roundrules.h"

enum BuyItem { BUY_CARBINE, BUY_SHOTGUN, BUY_SUBGUN, BUY_SNIPER, BUY_ASSAULT, BUY_GRENADE, BUY_ARMOUR, BUY_AMMO, BUY_NUM };
enum BuyResult { BUY_SYNC, BUY_OK, BUY_CLOSED, BUY_FUNDS, BUY_FULL, BUY_INVALID };
enum { BUY_START_POINTS = 1000, BUY_MAX_POINTS = 16000, BUY_WINDOW = 20000,
       BUY_KILL_REWARD = 300, BUY_WIN_REWARD = 1500, BUY_LOSS_REWARD = 950, BUY_DRAW_REWARD = 1200 };

inline int buyprice(int item)
{
    static const int prices[BUY_NUM] = { 1200, 900, 1000, 2200, 1600, 300, 650, 200 };
    return item >= 0 && item < BUY_NUM ? prices[item] : 0;
}
inline const char *buyname(int item)
{
    static const char *names[BUY_NUM] = { "Carbine", "Shotgun", "SMG", "Sniper rifle", "Assault rifle", "Grenade", "Body armour", "Reserve ammo" };
    return item >= 0 && item < BUY_NUM ? names[item] : "Unknown item";
}
inline bool buywindow(int phase, int elapsed)
{
    return phase == ROUND_START || (phase == ROUND_LIVE && elapsed >= 0 && elapsed < BUY_WINDOW);
}
// Never keep equipment from a lost life or a completely empty primary.
inline bool roundkeepweapon(bool survived, int reserve, int magazine)
{
    return survived && (reserve > 0 || magazine > 0);
}
struct BuyAccount
{
    int points, grenades;
    BuyAccount() { reset(); }
    void reset() { points = BUY_START_POINTS; grenades = 0; }
    void round() { grenades = 0; }
    void credit(int amount)
    {
        if(amount <= 0) return;
        points = amount >= BUY_MAX_POINTS - points ? BUY_MAX_POINTS : points + amount;
    }
    bool spend(int item)
    {
        int price = buyprice(item);
        if(!price || points < price) return false;
        points -= price;
        return true;
    }
};
#endif
