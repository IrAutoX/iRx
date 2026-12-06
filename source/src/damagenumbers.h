#ifndef DAMAGE_NUMBERS_H
#define DAMAGE_NUMBERS_H

struct playerent;

void damage_numbers_add(playerent *pl, int damage, bool headshot = false);
void damage_numbers_render();

#endif