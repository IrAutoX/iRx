#ifndef I_RX_KILLFEED_H
#define I_RX_KILLFEED_H
void killfeed_add(const char *killer, const char *victim, int weapon, bool headshot,
                  int killerteam, int victimteam, bool suicide, bool local);
void killfeed_render();
void killfeed_clear();
void killfeed_cleanup();
#endif
