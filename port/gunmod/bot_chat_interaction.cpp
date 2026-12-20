#include "bot_chat_interaction.h"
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
    if (now < state->nextGlobalReplyTime ||
        now < state->nextSenderReplyTime[senderSlot] ||
        now < state->nextBotReplyTime[responderSlot])
        return false;

    // About 65% of eligible messages receive a reply. The decision is made
    // once per chat event, never per frame.
    if (MixInteraction(eventRandom) % 100u >= 65u)
        return false;

    state->lastEventToken[senderSlot] = eventToken;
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
