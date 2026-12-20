#include "bot_chat_interaction.h"
#ifndef CLIENT_DLL
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "gunmod_rules.h"
extern int gmsgSayText;
#endif
#include <string.h>
#include "bot_chat_lines.h"

namespace GunmodBot {
namespace {

unsigned int MixInteraction(unsigned int x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

char AsciiLower(char c)
{
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

bool ContainsAsciiInsensitive(const char* text, const char* token)
{
    if (!text || !token || !*token)
        return false;
    for (const char* p = text; *p; ++p)
    {
        const char* a = p;
        const char* b = token;
        while (*a && *b && AsciiLower(*a) == AsciiLower(*b))
        {
            ++a;
            ++b;
        }
        if (!*b)
            return true;
    }
    return false;
}

bool IsAsciiWordChar(char c)
{
    c = AsciiLower(c);
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
}

bool HasWord(const char* text, const char* word)
{
    if (!text || !word || !*word)
        return false;
    const size_t length = strlen(word);
    for (const char* p = text; *p; ++p)
    {
        if (p != text && IsAsciiWordChar(p[-1]))
            continue;
        size_t i = 0;
        while (i < length && p[i] && AsciiLower(p[i]) == AsciiLower(word[i]))
            ++i;
        if (i == length && !IsAsciiWordChar(p[i]))
            return true;
    }
    return false;
}

bool HasGreeting(const char* message)
{
    // Chinese phrases are matched as UTF-8 byte sequences; English tokens
    // use word boundaries so "this" does not accidentally match "hi".
    return strstr(message, "你好") || strstr(message, "您好") ||
        strstr(message, "嗨") || strstr(message, "哈喽") ||
        HasWord(message, "hi") || HasWord(message, "hello") ||
        HasWord(message, "hey") || HasWord(message, "howdy");
}

bool HasInsult(const char* message)
{
    static const char* const chinese[] = {
        "傻逼", "煞笔", "蠢货", "废物", "垃圾", "弱智", "狗东西", "脑残", "菜狗"
    };
    static const char* const english[] = {
        "idiot", "stupid", "moron", "trash", "noob", "dumb", "loser",
        "fuck", "shit", "asshole", "bastard"
    };
    for (unsigned int i = 0; i < sizeof(chinese) / sizeof(chinese[0]); ++i)
        if (strstr(message, chinese[i]))
            return true;
    for (unsigned int i = 0; i < sizeof(english) / sizeof(english[0]); ++i)
        if (HasWord(message, english[i]))
            return true;
    return false;
}

bool ExplicitlyTargetsBot(const char* message, const char* botName)
{
    if (botName && botName[0] && ContainsAsciiInsensitive(message, botName))
        return true;
    return HasWord(message, "bot") || strstr(message, "机器人") != 0 ||
        strstr(message, "bot") != 0;
}

static const char* const kGreetingZh[] = {
    "你好！", "嗨！", "哈喽！", "在呢。", "你好啊。", "嘿！"
};
static const char* const kGreetingEn[] = {
    "Hi!", "Hello!", "Hey!", "Hi there!", "Hey, hey!", "Hello there!"
};
static const char* const kInsultZh[] = {
    "说谁呢？", "你先照照镜子。", "嘴挺硬啊。", "急了？", "再说一遍？", "菜还嘴硬。"
};
static const char* const kInsultEn[] = {
    "You talking to me?", "Look who's talking.", "Stay mad.", "That's rich.",
    "Say that again.", "Cry more."
};

}

void BotChat_ResetInteractionState(BotChatInteractionState* state)
{
    if (state)
        memset(state, 0, sizeof(*state));
}

BotChatInteraction BotChat_ClassifyPlayerMessage(const char* message, const char* botName)
{
    if (!message || !message[0])
        return BotChatInteraction::None;

    // Insults are deliberately conservative: generic profanity is ignored
    // unless the player explicitly identifies a bot as the target.
    if (ExplicitlyTargetsBot(message, botName) && HasInsult(message))
        return BotChatInteraction::Insult;
    if (HasGreeting(message))
        return BotChatInteraction::Greeting;
    return BotChatInteraction::None;
}

int BotChat_SelectInteractionResponder(const unsigned char* botSlots,
    unsigned int botCount, unsigned int eventRandom)
{
    if (!botSlots || botCount == 0)
        return -1;
    const unsigned int selected = MixInteraction(eventRandom) % botCount;
    const unsigned int slot = botSlots[selected];
    return slot < MAX_BOT_CHAT_CLIENTS ? static_cast<int>(slot) : -1;
}

bool BotChat_TryClaimInteraction(BotChatInteractionState* state,
    unsigned int senderSlot, unsigned int responderSlot,
    unsigned int eventToken, float now, unsigned int eventRandom,
    bool senderIsBot)
{
    if (!state || senderIsBot || senderSlot >= MAX_BOT_CHAT_CLIENTS ||
        responderSlot >= MAX_BOT_CHAT_CLIENTS || eventToken == 0)
        return false;

    if (state->lastEventToken[senderSlot] == eventToken)
        return false;
    state->lastEventToken[senderSlot] = eventToken;
    if (now < state->nextGlobalReplyTime ||
        now < state->nextSenderReplyTime[senderSlot] ||
        now < state->nextBotReplyTime[responderSlot])
        return false;

    // About 65% of eligible messages receive a reply. The decision is made
    // once per chat event, never per frame.
    if (MixInteraction(eventRandom) % 100u >= 65u)
        return false;

    state->nextGlobalReplyTime = now + 4.0f;
    state->nextSenderReplyTime[senderSlot] = now + 12.0f;
    state->nextBotReplyTime[responderSlot] = now + 24.0f;
    return true;
}

const char* BotChat_SelectInteractionLine(BotChatInteraction interaction,
    BotLanguage language, unsigned int eventRandom)
{
    const unsigned int r = MixInteraction(eventRandom);
    if (interaction == BotChatInteraction::Greeting)
    {
        if (language == BotLanguage::English)
            return kGreetingEn[r % (sizeof(kGreetingEn) / sizeof(kGreetingEn[0]))];
        if (r % 10u < 2u)
            return kGreetingEn[(r >> 4) % (sizeof(kGreetingEn) / sizeof(kGreetingEn[0]))];
        return kGreetingZh[(r >> 4) % (sizeof(kGreetingZh) / sizeof(kGreetingZh[0]))];
    }
    if (interaction == BotChatInteraction::Insult)
    {
        if (language == BotLanguage::English)
            return kInsultEn[r % (sizeof(kInsultEn) / sizeof(kInsultEn[0]))];
        if (r % 10u < 2u)
            return kInsultEn[(r >> 4) % (sizeof(kInsultEn) / sizeof(kInsultEn[0]))];
        return kInsultZh[(r >> 4) % (sizeof(kInsultZh) / sizeof(kInsultZh[0]))];
    }
    return "";
}

}


namespace GunmodBot {
#ifndef CLIENT_DLL
void GunmodBotChat_OnPlayerMessage(edict_t* sender, const char* message, int teamOnly)
{
    if (!sender || !message || !message[0] || !gpGlobals)
        return;
    if (sender->v.flags & FL_FAKECLIENT)
        return;

    CBasePlayer* senderPlayer = (CBasePlayer*)CBasePlayer::Instance(&sender->v);
    if (!senderPlayer)
        return;

    static BotChatInteractionState state = {};
    static unsigned int eventSerial = 0;
    static float lastGameTime = -1.0f;
    if (lastGameTime >= 0.0f && gpGlobals->time < lastGameTime)
        BotChat_ResetInteractionState(&state);
    lastGameTime = gpGlobals->time;

    const int senderIndex = ENTINDEX(sender) - 1;
    if (senderIndex < 0 || senderIndex >= MAX_BOT_CHAT_CLIENTS)
        return;

    struct Candidate
    {
        CBasePlayer* player;
        unsigned char slot;
        BotChatInteraction interaction;
    };
    Candidate candidates[MAX_BOT_CHAT_CLIENTS];
    unsigned int candidateCount = 0;

    CBaseEntity* entity = nullptr;
    while ((entity = UTIL_FindEntityByClassname(entity, "player")) != nullptr &&
        candidateCount < MAX_BOT_CHAT_CLIENTS)
    {
        CBasePlayer* bot = (CBasePlayer*)CBasePlayer::Instance(entity->pev);
        if (!bot || !bot->pev || !(bot->pev->flags & FL_FAKECLIENT))
            continue;

        if (teamOnly && g_pGameRules &&
            g_pGameRules->PlayerRelationship(bot, senderPlayer) != GR_TEAMMATE)
            continue;

        const char* botName = bot->pev->netname ? STRING(bot->pev->netname) : "";
        const BotChatInteraction interaction = BotChat_ClassifyPlayerMessage(message, botName);
        if (interaction == BotChatInteraction::None)
            continue;

        const int slot = ENTINDEX(bot->edict()) - 1;
        if (slot < 0 || slot >= MAX_BOT_CHAT_CLIENTS)
            continue;

        candidates[candidateCount].player = bot;
        candidates[candidateCount].slot = static_cast<unsigned char>(slot);
        candidates[candidateCount].interaction = interaction;
        ++candidateCount;
    }

    if (candidateCount == 0)
        return;

    ++eventSerial;
    if (eventSerial == 0)
        ++eventSerial;

    unsigned int eventRandom = eventSerial * 2654435761u;
    eventRandom ^= static_cast<unsigned int>(senderIndex + 1) * 2246822519u;
    for (const char* p = message; *p; ++p)
        eventRandom = (eventRandom ^ static_cast<unsigned char>(*p)) * 16777619u;

    unsigned char slots[MAX_BOT_CHAT_CLIENTS];
    for (unsigned int i = 0; i < candidateCount; ++i)
        slots[i] = candidates[i].slot;

    const int responderSlot = BotChat_SelectInteractionResponder(slots, candidateCount, eventRandom);
    if (responderSlot < 0)
        return;

    Candidate* responder = nullptr;
    for (unsigned int i = 0; i < candidateCount; ++i)
    {
        if (candidates[i].slot == responderSlot)
        {
            responder = &candidates[i];
            break;
        }
    }
    if (!responder)
        return;

    const unsigned int eventToken = eventSerial ^ (static_cast<unsigned int>(senderIndex + 1) << 24);
    if (!BotChat_TryClaimInteraction(&state, static_cast<unsigned int>(senderIndex),
        static_cast<unsigned int>(responderSlot), eventToken ? eventToken : 1u,
        gpGlobals->time, eventRandom, false))
        return;

    const BotLanguage language = GunmodBotLanguageMode() == 1 ?
        BotLanguage::English : BotLanguage::Chinese;
    const char* reply = BotChat_SelectInteractionLine(responder->interaction, language, eventRandom >> 3);
    if (!reply || !reply[0])
        return;

    char text[192];
    safe_snprintf(text, sizeof(text), "%c%s: %s\\n", 2,
        STRING(responder->player->pev->netname), reply);

    CBaseEntity* recipientEntity = nullptr;
    while ((recipientEntity = UTIL_FindEntityByClassname(recipientEntity, "player")) != nullptr)
    {
        CBasePlayer* recipient = (CBasePlayer*)CBasePlayer::Instance(recipientEntity->pev);
        if (!recipient || !recipient->pev || !recipient->IsNetClient())
            continue;
        if (teamOnly && g_pGameRules &&
            g_pGameRules->PlayerRelationship(recipient, responder->player) != GR_TEAMMATE)
            continue;

        MESSAGE_BEGIN(MSG_ONE, gmsgSayText, nullptr, recipient->pev);
            WRITE_BYTE(ENTINDEX(responder->player->edict()));
            WRITE_STRING(text);
        MESSAGE_END();
    }

    g_engfuncs.pfnServerPrint(text);
}
#endif


}
