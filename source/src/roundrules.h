#ifndef IRX_ROUNDRULES_H
#define IRX_ROUNDRULES_H

enum { ROUND_WAIT, ROUND_LIVE, ROUND_BREAK };
enum { ROUND_DURATION = 115000, ROUND_DELAY = 5000, ROUND_SPAWN_GRACE = 5000 };

// Authoritative team elimination rules; all times use the server game clock.
struct TeamRound
{
    int phase, wins[2], deadline, winner;

    TeamRound() { reset(); }
    void reset() { phase = ROUND_WAIT; wins[0] = wins[1] = 0; deadline = 0; winner = -1; }
    int remaining(int now) const { return deadline > now ? deadline - now : 0; }
    bool canStart(int now, int limit, int a, int b) const
    {
        return a > 0 && b > 0 && now < limit &&
            (phase == ROUND_WAIT || (phase == ROUND_BREAK && now >= deadline));
    }
    void begin(int now, int limit)
    {
        phase = ROUND_LIVE;
        deadline = limit - now < ROUND_DURATION ? limit : now + ROUND_DURATION;
        winner = -1;
    }
    void wait() { phase = ROUND_WAIT; deadline = 0; winner = -1; }
    bool resolve(int now, int a, int b)
    {
        if(phase != ROUND_LIVE || (a > 0 && b > 0 && now < deadline)) return false;
        winner = a == b ? -1 : (a > b ? 0 : 1);
        if(winner >= 0) ++wins[winner];
        phase = ROUND_BREAK;
        deadline = now + ROUND_DELAY;
        return true;
    }
};
#endif
