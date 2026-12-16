#pragma once

struct playermove_s;

#define GUNMOD_JUMPKIT_OWNED       (1 << 0)
#define GUNMOD_JUMPKIT_DOUBLE_USED (1 << 1)
#define GUNMOD_JUMPKIT_SLIDING     (1 << 2)
#define GUNMOD_JUMPKIT_WALLRUN     (1 << 3)
#define GUNMOD_JUMPKIT_WALL_LOCKED (1 << 4)
#define GUNMOD_JUMPKIT_WALL_DESCENDING (1 << 5)
#define GUNMOD_JUMPKIT_JUMP_HELD   (1 << 6)

void GunmodJumpKit_PreMove(playermove_s* move);
void GunmodJumpKit_PostMove(playermove_s* move);
