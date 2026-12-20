#pragma once
#include "bot_panic_fall.h"
namespace GunmodBot {
enum class BotChatCategory : unsigned char { Idle, Greeting, EnemySpotted, Combat, HitConfirm, TookDamage, LowHealth, Kill, Death, Reload, Grenade, Teammate, Search, Navigation, Stuck, JumpParkour, FallSurvival, Objective, Victory, Defeat, Count };
const char* BotChat_SelectLine(BotChatCategory category, BotLanguage language, unsigned int eventRandom);
unsigned int BotChat_LineCount(BotChatCategory category, BotLanguage language);
}