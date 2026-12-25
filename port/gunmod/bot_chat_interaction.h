#pragma once
#include "bot_panic_fall.h"

struct edict_s;

namespace GunmodBot {

enum class BotChatInteraction : unsigned char {
    None,
    Greeting,
    Insult,
    KnownPlayer,
    Conversation,
    Thanks,
    Question,
    Farewell,
    Praise,
    Meme
};

enum {
    MAX_BOT_CHAT_CLIENTS = 32
};

struct BotChatInteractionState {
    float nextGlobalReplyTime;
    float nextBotReplyTime[MAX_BOT_CHAT_CLIENTS];
    float nextSenderReplyTime[MAX_BOT_CHAT_CLIENTS];
    unsigned int lastEventToken[MAX_BOT_CHAT_CLIENTS];
};

void BotChat_ResetInteractionState(BotChatInteractionState* state);

// Greetings, thanks, questions, farewells and praise may be generic.
// Insults require an explicit bot name, the word "bot", or "机器人".
BotChatInteraction BotChat_ClassifyPlayerMessage(const char* message, const char* botName);

// Select exactly one candidate before calling the reply gate.
int BotChat_SelectInteractionResponder(const unsigned char* botSlots,
    unsigned int botCount, unsigned int eventRandom);

// The server scheduler drains delayed greetings and runs occasional two-bot exchanges.
void GunmodBotChat_QueueReply(::edict_s* speaker, const char* line, float due, int teamOnly);
void GunmodBotChat_Think();
void GunmodBotChat_OnPlayerMessage(::edict_s* sender, const char* message, int teamOnly);
void GunmodBotChat_OnPlayerJoin(::edict_s* player);

bool BotChat_TryClaimInteraction(BotChatInteractionState* state,
    unsigned int senderSlot, unsigned int responderSlot,
    unsigned int eventToken, float now, unsigned int eventRandom,
    bool senderIsBot);

const char* BotChat_SelectInteractionLine(BotChatInteraction interaction,
    BotLanguage language, unsigned int eventRandom);

}
