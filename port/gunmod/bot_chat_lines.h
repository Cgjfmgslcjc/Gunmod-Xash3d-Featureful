#pragma once
#include "bot_panic_fall.h"
namespace GunmodBot {
// Half-Life Deathmatch first; only a small subset is team-mode specific.
enum class BotChatCategory : unsigned char {
    Idle, EnemySpotted, Attack, HitConfirm, TookDamage, LowHealth,
    Kill, Death, Revenge, Reload, OutOfAmmo, WeaponPickup,
    HealthPickup, AmmoPickup, Grenade, Teammate, NeedHelp,
    Thanks, Taunt, FallSurvival, Respawn, Count
};
const char* BotChat_SelectLine(BotChatCategory category, BotLanguage language, unsigned int eventRandom);
unsigned int BotChat_LineCount(BotChatCategory category, BotLanguage language);
}