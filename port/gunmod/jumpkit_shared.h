#pragma once

struct playermove_s;

#define GUNMOD_JUMPKIT_OWNED       (1 << 0)
#define GUNMOD_JUMPKIT_DOUBLE_USED (1 << 1)
#define GUNMOD_JUMPKIT_SLIDING     (1 << 2)
#define GUNMOD_JUMPKIT_WALLRUN     (1 << 3)
#define GUNMOD_JUMPKIT_JUMP_RELEASED (1 << 4)
#define GUNMOD_JUMPKIT_RECHARGE_PENDING (1 << 5)

void GunmodJumpKit_PreMove(playermove_s* move);
void GunmodJumpKit_PostMove(playermove_s* move);
