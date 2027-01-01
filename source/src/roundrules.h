#ifndef IRX_ROUNDRULES_H
#define IRX_ROUNDRULES_H

enum { ROUND_WAIT, ROUND_LIVE, ROUND_BREAK, ROUND_START };
enum { ROUND_DURATION = 115000, ROUND_DELAY = 5000, ROUND_SPAWN_GRACE = 5000, ROUND_PREPARE = 3000 };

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
            (phase == ROUND_WAIT || phase == ROUND_BREAK) && now >= deadline;
    }
    void begin(int now)
    {
        phase = ROUND_START;
        deadline = now + ROUND_SPAWN_GRACE;
        winner = -1;
    }
    bool ready(int now, int pending, int a, int b) const
    {
        return phase == ROUND_START && a > 0 && b > 0 &&
            now >= deadline - ROUND_SPAWN_GRACE + ROUND_PREPARE && (!pending || now >= deadline);
    }
    void fight(int now)
    {
        phase = ROUND_LIVE;
        deadline = now + ROUND_DURATION;
    }
    void wait(int retry = 0) { phase = ROUND_WAIT; deadline = retry; winner = -1; }
    bool canFinishMatch(int now, int limit) const
    {
        return now >= limit && (phase == ROUND_WAIT || (phase == ROUND_BREAK && now >= deadline));
    }
    bool finish(int now,int result)
    {
        if(phase!=ROUND_LIVE || result < -1 || result > 1) return false;
        winner=result;
        if(winner>=0) ++wins[winner];
        phase=ROUND_BREAK; deadline=now+ROUND_DELAY;
        return true;
    }
    bool resolve(int now, int a, int b)
    {
        if(phase != ROUND_LIVE || (a > 0 && b > 0)) return false;
        winner = a == b ? -1 : (a > b ? 0 : 1);
        if(winner >= 0) ++wins[winner];
        phase = ROUND_BREAK;
        deadline = now + ROUND_DELAY;
        return true;
    }
};
#endif

