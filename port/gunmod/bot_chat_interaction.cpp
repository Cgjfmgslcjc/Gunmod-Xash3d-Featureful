#include "bot_chat_interaction.h"
#ifndef CLIENT_DLL
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "gamerules.h"
#include "gunmod_rules.h"
extern int gmsgSayText;
namespace GunmodBot {
bool GunmodBot_IsBotEntity(edict_t* entity);
int GunmodBot_GetBotSlot(edict_t* entity);
}
#endif
#include <string.h>
#include <cstring>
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

bool EqualsAsciiInsensitive(const char* a, const char* b)
{
    if (!a || !b)
        return false;
    while (*a && *b && AsciiLower(*a) == AsciiLower(*b))
    {
        ++a;
        ++b;
    }
    return *a == *b;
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
        strstr(message, "早上好") || strstr(message, "晚上好") ||
        strstr(message, "各位好") || strstr(message, "在吗") ||
        HasWord(message, "hi") || HasWord(message, "hello") ||
        HasWord(message, "hey") || HasWord(message, "howdy") ||
        HasWord(message, "yo") || HasWord(message, "sup") ||
        HasWord(message, "morning");
}

bool HasThanks(const char* message)
{
    static const char* const chinese[] = {
        "谢谢", "感谢", "多谢", "谢了", "辛苦了", "好人", "谢啦"
    };
    for (unsigned int i = 0; i < sizeof(chinese) / sizeof(chinese[0]); ++i)
        if (strstr(message, chinese[i]))
            return true;
    return HasWord(message, "thanks") || HasWord(message, "thank") ||
        HasWord(message, "thx") || HasWord(message, "ty");
}

bool HasFarewell(const char* message)
{
    static const char* const chinese[] = {
        "再见", "拜拜", "下次见", "我先走", "溜了", "撤了", "下了"
    };
    for (unsigned int i = 0; i < sizeof(chinese) / sizeof(chinese[0]); ++i)
        if (strstr(message, chinese[i]))
            return true;
    return HasWord(message, "bye") || HasWord(message, "goodbye") ||
        HasWord(message, "cya") || HasWord(message, "later");
}

bool HasMeme(const char* message)
{
    static const char* const phrases[] = {
        "绷不住", "蚌埠住", "典", "赢麻了", "寄了", "我超", "牢大",
        "坏了", "急了", "乐", "蚌", "逆天", "节目效果", "小丑竟是",
        "我不好说", "这合理吗", "尊嘟假嘟", "退钱", "你干嘛", "红温"
    };
    for (unsigned int i = 0; i < sizeof(phrases) / sizeof(phrases[0]); ++i)
        if (strstr(message, phrases[i]))
            return true;
    return HasWord(message, "bruh") || HasWord(message, "sus") ||
        HasWord(message, "based") || HasWord(message, "cope") ||
        HasWord(message, "skill issue") || HasWord(message, "let him cook");
}

bool HasPraise(const char* message)
{
    static const char* const chinese[] = {
        "牛逼", "牛批", "厉害", "漂亮", "干得好", "666", "可以啊", "神了"
    };
    for (unsigned int i = 0; i < sizeof(chinese) / sizeof(chinese[0]); ++i)
        if (strstr(message, chinese[i]))
            return true;
    return HasWord(message, "nice") || HasWord(message, "great") ||
        HasWord(message, "good shot") || HasWord(message, "well played") ||
        HasWord(message, "wp");
}

bool HasQuestion(const char* message)
{
    static const char* const chinese[] = {
        "吗", "怎么", "为什么", "谁", "哪里", "在哪", "什么", "干嘛", "咋", "有没有", "有人吗"
    };
    if (strchr(message, '?') || strstr(message, "？"))
        return true;
    for (unsigned int i = 0; i < sizeof(chinese) / sizeof(chinese[0]); ++i)
        if (strstr(message, chinese[i]))
            return true;
    return HasWord(message, "who") || HasWord(message, "what") ||
        HasWord(message, "where") || HasWord(message, "why") ||
        HasWord(message, "how") || HasWord(message, "anyone");
}

bool HasInsult(const char* message)
{
    static const char* const chinese[] = {
        "傻逼", "煞笔", "蠢货", "废物", "垃圾", "弱智", "狗东西", "脑残", "菜狗", "菜逼", "小丑", "废柴", "弱鸡", "脑瘫", "狗屎"
    };
    static const char* const english[] = {
        "idiot", "stupid", "moron", "trash", "noob", "dumb", "loser", "clown",
        "garbage", "useless", "bitch", "fuck", "shit", "asshole", "bastard", "sucks", "pathetic"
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
    return HasWord(message, "bot") || strstr(message, "机器人") != 0;
}

static const char* const kGreetingZh[] = {
    "你好！", "嗨！", "哈喽！", "在呢。", "你好啊。", "嘿！",
    "来啦？欢迎欢迎。", "来了就别潜水了。", "哟，活人进服了。", "欢迎，祝你别秒躺。",
    "兄弟来得正好。", "开整！", "欢迎来到黑山竞技场。", "来了来了，坐。",
    "哟，新的受害者……我是说队友来了。", "尊嘟假嘟？真有人进服了？",
    "大的要来了？先欢迎一下。", "欢迎，先找把趁手的家伙。",
    "好家伙，终于来人了。", "来都来了，打一把再走。",
    "这位就是新来的？幸会幸会。", "欢迎加入本局节目效果。",
    "你好，服务器刚刚还挺安静的。", "活人出现了，气氛组集合！"
};
static const char* const kGreetingEn[] = {
    "Hi!", "Hello!", "Hey!", "Hi there!", "Hey, hey!", "Hello there!",
    "Welcome aboard!", "A fresh face!", "Let's get this started!", "Good to see you!",
    "Welcome to Black Mesa.", "Hey, have fun!", "What's up?", "Ready to frag?",
    "Look who finally made it.", "The lobby has a pulse again.",
    "Welcome in. Try not to explode.", "Fresh teammate detected.",
    "Big things are coming. Probably.", "Good timing. We were getting bored."
};
static const char* const kInsultZh[] = {
    "说谁呢？", "你先照照镜子。", "嘴挺硬啊。", "急了？", "再说一遍？", "菜还嘴硬。",
    "绷不住了，开始了是吧？", "典，太典了。", "建议直接入典。", "6，真有你的。",
    "你这枪法我不好评价。", "哥打的不是嘴仗，是寂寞。", "别急，先把枪拿稳。",
    "这就破防了？", "你搁这儿搁这儿呢？", "我不好说，真的我不好说。",
    "这位更是重量级。", "先别急，听我把弹匣打空。",
    "你这属于反向高手。", "我不理解，但我大受震撼。",
    "有一说一，你这话挺有节目效果。", "你先别急，急也没用。",
    "这波属于经典复刻。", "建议先冷静一下再开麦。"
};
static const char* const kInsultEn[] = {
    "You talking to me?", "Look who's talking.", "Stay mad.", "That's rich.",
    "Say that again.", "Cry more.", "Classic.", "Cope harder.",
    "Skill issue.", "Nice argument.", "You done?", "Stay salty.",
    "That's a bold claim.", "Try aiming first.",
    "Big words for someone out of ammo.",
    "I have no idea what you just said.",
    "That sounded better in your head.",
    "Let's see you do better.",
    "Take a breath. Then miss again.",
    "You're making this lobby interesting."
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
    if (HasThanks(message))
        return BotChatInteraction::Thanks;
    if (HasFarewell(message))
        return BotChatInteraction::Farewell;
    if (HasPraise(message))
        return BotChatInteraction::Praise;
    if (HasMeme(message))
        return BotChatInteraction::Meme;
    if (HasQuestion(message))
        return BotChatInteraction::Question;
    return BotChatInteraction::None;
}

int BotChat_SelectInteractionResponder(const unsigned char* botSlots,
    unsigned int botCount, unsigned int eventRandom)
{
    if (!botSlots || botCount == 0 || botCount > MAX_BOT_CHAT_CLIENTS)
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

    // Deduplicate per responding bot: every bot may welcome the same player.
    if (state->lastEventToken[responderSlot] == eventToken ||
        now < state->nextBotReplyTime[responderSlot])
        return false;
    if (MixInteraction(eventRandom) % 100u >= 95u)
        return false;

    state->lastEventToken[responderSlot] = eventToken;
    state->nextBotReplyTime[responderSlot] = now + 8.0f;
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
    if (interaction == BotChatInteraction::Thanks)
    {
        static const char* const zh[] = {
            "客气啥，队友之间应该的。",
            "小事，先把这局打好。",
            "不用谢，记得帮我看着后面。",
            "收到你的好人卡了。",
            "别客气，下次换你救我。",
            "这点事，不足挂齿。",
            "队友互助，应该的。",
            "谢意我收下了，补给记得分我点。"
        };
        static const char* const en[] = {
            "No problem, teammate.",
            "Anytime. Let's win this.",
            "You got it.",
            "Don't mention it.",
            "I've got your back.",
            "Happy to help.",
            "Teamwork makes it work.",
            "You owe me one. Just kidding."
        };
        return language == BotLanguage::English
            ? en[r % (sizeof(en) / sizeof(en[0]))]
            : zh[r % (sizeof(zh) / sizeof(zh[0]))];
    }
    if (interaction == BotChatInteraction::Question)
    {
        static const char* const zh[] = {
            "你先说具体点，我这边信号不太好。",
            "我也在研究，等我先活过这一轮。",
            "这个问题超出我的弹药储备范围了。",
            "不知道，但我觉得可以先开一枪。",
            "有没有懂哥？我先蹲一个答案。",
            "你问我我问谁？我只是个Bot。",
            "先别急，答案可能就在下个拐角。",
            "这问题有点深，我先浅浅地活着。"
        };
        static const char* const en[] = {
            "Could you be more specific?",
            "I'm working on it. Staying alive first.",
            "That's beyond my ammo capacity.",
            "No clue, but we can try shooting it.",
            "Anyone got an answer?",
            "I'm just a bot. Give me a second.",
            "Maybe the answer is around the next corner.",
            "Good question. Terrible timing."
        };
        return language == BotLanguage::English
            ? en[r % (sizeof(en) / sizeof(en[0]))]
            : zh[r % (sizeof(zh) / sizeof(zh[0]))];
    }
    if (interaction == BotChatInteraction::Farewell)
    {
        static const char* const zh[] = {
            "拜拜，下次别忘了回来。",
            "先撤了？路上小心，别被绊雷送走。",
            "下次见，服务器里给你留个位置。",
            "走好，我继续替你看着黑山基地。",
            "溜了溜了？那我也摸会儿鱼。",
            "回见，记得带上弹药。",
            "再见，祝你下把开局捡到好枪。",
            "先走一步，回头再战。"
        };
        static const char* const en[] = {
            "See you next round.",
            "Take care out there.",
            "Catch you later.",
            "We'll save you a spot.",
            "Don't forget your ammo next time.",
            "Later, teammate.",
            "Stay safe. Black Mesa is weird.",
            "Until next time."
        };
        return language == BotLanguage::English
            ? en[r % (sizeof(en) / sizeof(en[0]))]
            : zh[r % (sizeof(zh) / sizeof(zh[0]))];
    }
    if (interaction == BotChatInteraction::Meme)
    {
        static const char* const zh[] = {
            "绷，原来你也懂这个。", "典中典，我先记下了。", "这波节目效果拉满。",
            "你先别急，让梗再飞一会儿。", "我不好说，但我大受震撼。",
            "这合理吗？这很合理。", "蚌埠住了，谁教你这么说的。",
            "逆天发言，建议收入服务器名场面。", "坏了，气氛开始不对劲了。",
            "你这梗有点东西，我接住了。", "乐，真的乐。", "这把属于是赢麻了。"
        };
        static const char* const en[] = {
            "Bruh. That one got me.", "Certified classic.", "That's a whole mood.",
            "I understood that reference.", "The lobby has officially lost it.",
            "Okay, that was actually good.", "Not gonna lie, that's hilarious.",
            "This belongs in the highlight reel."
        };
        return language == BotLanguage::English
            ? en[r % (sizeof(en) / sizeof(en[0]))]
            : zh[r % (sizeof(zh) / sizeof(zh[0]))];
    }
    if (interaction == BotChatInteraction::Praise)
    {
        static const char* const zh[] = {
            "这波确实有点东西。",
            "稳住，别让夸奖冲昏了头。",
            "你也不赖，继续保持。",
            "好好好，这把算你C。",
            "别夸了，我要开始飘了。",
            "基操，勿六。",
            "这配合可以，建议再来一局。",
            "你这波操作我愿称之为合理。"
        };
        static const char* const en[] = {
            "That was clean. Nice work.",
            "You did well too.",
            "Let's keep that energy.",
            "Just doing my job.",
            "Careful, I'll get a big head.",
            "Good teamwork.",
            "We take those.",
            "That was pretty solid."
        };
        return language == BotLanguage::English
            ? en[r % (sizeof(en) / sizeof(en[0]))]
            : zh[r % (sizeof(zh) / sizeof(zh[0]))];
    }
    if (interaction == BotChatInteraction::Conversation)
    {
        static const char* const zh[] = {
            "嗯，我听着呢。你接着说。",
            "然后呢？我想听听后面怎么回事。",
            "这个我倒是有点兴趣，展开讲讲。",
            "我明白你的意思了，还有别的细节吗？",
            "确实，你这么一说还挺有道理。",
            "哈哈，继续，我没跟丢话题。",
            "所以你是想说这个？",
            "我在听，别突然停啊。",
            "这事儿还得看后面怎么发展。",
            "你这个说法有点意思。"
        };
        static const char* const en[] = {
            "I'm listening. Go on.",
            "What happened next?",
            "That's interesting. Tell me a little more.",
            "I get what you mean. Anything else?",
            "Fair point. I hadn't thought of it that way.",
            "Go on, I'm following.",
            "So that's what you're getting at?",
            "I'm listening. Don't leave me hanging.",
            "Let's see where this goes.",
            "That's an interesting way to put it."
        };
        return language == BotLanguage::English
            ? en[r % (sizeof(en) / sizeof(en[0]))]
            : zh[r % (sizeof(zh) / sizeof(zh[0]))];
    }
    if (interaction == BotChatInteraction::KnownPlayer)
    {
        static const char* const zh[] = {
            "Cgjfmgslcjc？你也在这啊。",
            "本人来了？那我可得认真点了。",
            "欸，Cgjfmgslcjc来了！这把听你的。",
            "老板上线了？我先把枪拿稳。",
            "终于见到本人了，今天打哪张图？",
            "Cgjfmgslcjc，看到我没？我可是Cbot模块的机器人。",
            "这局有熟人，别让我丢脸啊。",
            "你来了，那我就不摸鱼了。"
        };
        static const char* const en[] = {
            "Cgjfmgslcjc? You're here!",
            "The creator is in the server. I'll behave.",
            "Hey, Cgjfmgslcjc! Let's make this a good round.",
            "Boss is online. Better lock in.",
            "Cgjfmgslcjc, one of the Cbot module bots reporting in!",
            "A familiar name. No pressure, right?",
            "You're here? I'll stop slacking off.",
            "Welcome back. Watch this."
        };
        return language == BotLanguage::English
            ? en[r % (sizeof(en) / sizeof(en[0]))]
            : zh[r % (sizeof(zh) / sizeof(zh[0]))];
    }
    return "";
}

}


namespace GunmodBot {
#ifndef CLIENT_DLL
extern bool GunmodBot_ApplyChatCommand(edict_t* sender, const char* message);
namespace {
static BotChatInteractionState g_interactionState = {};
static unsigned int g_interactionEventSerial = 0;
static float g_interactionLastGameTime = -1.0f;

// Server-owned CBot entities use their own classname rather than "player".
// Merge both classname searches by edict index so all dialogue systems see
// FakeClient bots and NPC-slot bots through the same iteration path.
static CBaseEntity* FindNextBotEntity(CBaseEntity* after)
{
    // Keep the original multiplayer dialogue scan unchanged. Only the
    // single-player NPC companion needs the additional gunmod_bot classname.
    if (!g_pGameRules || g_pGameRules->IsMultiplayer())
        return UTIL_FindEntityByClassname(after, "player");

    CBaseEntity* playerEntity = UTIL_FindEntityByClassname(after, "player");
    CBaseEntity* serverBotEntity = UTIL_FindEntityByClassname(after, "gunmod_bot");
    if (!playerEntity)
        return serverBotEntity;
    if (!serverBotEntity)
        return playerEntity;
    return playerEntity->entindex() < serverBotEntity->entindex()
        ? playerEntity : serverBotEntity;
}
}
void GunmodBotChat_OnPlayerMessage(edict_t* sender, const char* message, int teamOnly)
{
    if (!sender || !message || !message[0] || !gpGlobals)
        return;
    if (GunmodBot_IsBotEntity(sender))
        return;

    CBasePlayer* senderPlayer = (CBasePlayer*)CBasePlayer::Instance(&sender->v);
    if (!senderPlayer)
        return;
    if (GunmodBot_ApplyChatCommand(sender, message))
        return;
    const char* senderName = senderPlayer->pev && senderPlayer->pev->netname
        ? STRING(senderPlayer->pev->netname) : "";
    const bool isCgjfmgslcjc = EqualsAsciiInsensitive(senderName, "Cgjfmgslcjc");

    if (g_interactionLastGameTime >= 0.0f &&
        gpGlobals->time < g_interactionLastGameTime)
        BotChat_ResetInteractionState(&g_interactionState);
    g_interactionLastGameTime = gpGlobals->time;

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

    // If a specific bot name is mentioned, direct the interaction to that
    // instance instead of allowing another bot to answer in its place.
    bool namedBotTarget = false;
    CBaseEntity* scan = nullptr;
    while ((scan = FindNextBotEntity(scan)) != nullptr)
    {
        CBasePlayer* candidate = (CBasePlayer*)CBasePlayer::Instance(scan->pev);
        if (!candidate || !candidate->pev ||
            !GunmodBot_IsBotEntity(candidate->edict()))
            continue;
        const char* name = candidate->pev->netname ? STRING(candidate->pev->netname) : "";
        if (name[0] && ContainsAsciiInsensitive(message, name))
        {
            namedBotTarget = true;
            break;
        }
    }

    CBaseEntity* entity = nullptr;
    while ((entity = FindNextBotEntity(entity)) != nullptr &&
        candidateCount < MAX_BOT_CHAT_CLIENTS)
    {
        CBasePlayer* bot = (CBasePlayer*)CBasePlayer::Instance(entity->pev);
        if (!bot || !bot->pev ||
            !GunmodBot_IsBotEntity(bot->edict()))
            continue;

        if (teamOnly && g_pGameRules &&
            g_pGameRules->PlayerRelationship(bot, senderPlayer) != GR_TEAMMATE)
            continue;

        const char* botName = bot->pev->netname ? STRING(bot->pev->netname) : "";
        if (namedBotTarget && !ContainsAsciiInsensitive(message, botName))
            continue;

        // Cbot is the name of this Bot module, not an individual bot.
        // Every bot instance managed by the module can recognize the owner.
        const BotChatInteraction classified = BotChat_ClassifyPlayerMessage(message, botName);
        // Classify the message first. Recognizing the creator must never
        // replace the message's actual intent with a name-detection greeting.
        // Unclassified creator messages get a conversational follow-up instead.
        const BotChatInteraction interaction = isCgjfmgslcjc &&
            classified == BotChatInteraction::None
                ? BotChatInteraction::Conversation : classified;
        if (interaction == BotChatInteraction::None)
            continue;

        const int slot = GunmodBot_GetBotSlot(bot->edict());
        if (slot < 0 || slot >= MAX_BOT_CHAT_CLIENTS)
            continue;

        candidates[candidateCount].player = bot;
        candidates[candidateCount].slot = static_cast<unsigned char>(slot);
        candidates[candidateCount].interaction = interaction;
        ++candidateCount;
    }

    if (candidateCount == 0)
        return;

    ++g_interactionEventSerial;
    if (g_interactionEventSerial == 0)
        ++g_interactionEventSerial;

    unsigned int eventRandom = g_interactionEventSerial * 2654435761u;
    eventRandom ^= static_cast<unsigned int>(senderIndex + 1) * 2246822519u;
    for (const char* p = message; *p; ++p)
        eventRandom = (eventRandom ^ static_cast<unsigned char>(*p)) * 16777619u;

    const unsigned int eventToken = g_interactionEventSerial ^ (static_cast<unsigned int>(senderIndex + 1) << 24);
    const BotLanguage language = GunmodBotLanguageMode() == 1 ?
        BotLanguage::English : BotLanguage::Chinese;

    // Join greetings are broadcast to almost the entire bot roster.
    if (candidates[0].interaction == BotChatInteraction::Greeting)
    {
        for (unsigned int i = 0; i < candidateCount; ++i)
        {
            Candidate& bot = candidates[i];
            const unsigned int botRandom = MixInteraction(eventRandom ^ (bot.slot * 0x9e3779b9u));
            if (!BotChat_TryClaimInteraction(&g_interactionState, static_cast<unsigned int>(senderIndex),
                bot.slot, eventToken ? eventToken : 1u, gpGlobals->time, botRandom, false))
                continue;
            const char* reply = BotChat_SelectInteractionLine(BotChatInteraction::Greeting, language, botRandom >> 3);
            if (reply && reply[0])
                GunmodBotChat_QueueReply(bot.player->edict(), reply,
                    gpGlobals->time + 0.25f + static_cast<float>(botRandom % 2600u) / 1000.0f, teamOnly);
        }
        return;
    }

    // A targeted insult gets one answer, never a chorus.
    unsigned char slots[MAX_BOT_CHAT_CLIENTS];
    for (unsigned int i = 0; i < candidateCount; ++i)
        slots[i] = candidates[i].slot;
    const int responderSlot = BotChat_SelectInteractionResponder(slots, candidateCount, eventRandom);
    if (responderSlot < 0)
        return;
    for (unsigned int i = 0; i < candidateCount; ++i)
    {
        Candidate& bot = candidates[i];
        if (bot.slot != responderSlot)
            continue;
        if (!BotChat_TryClaimInteraction(&g_interactionState, static_cast<unsigned int>(senderIndex),
            bot.slot, eventToken ? eventToken : 1u, gpGlobals->time, eventRandom, false))
            return;
        const char* reply = BotChat_SelectInteractionLine(bot.interaction, language, eventRandom >> 3);
        if (reply && reply[0])
            GunmodBotChat_QueueReply(bot.player->edict(), reply, gpGlobals->time + 0.5f, teamOnly);
        return;
    }
}

void GunmodBotChat_OnPlayerJoin(edict_t* joined)
{
    if (!joined || joined->free || !gpGlobals ||
        GunmodBot_IsBotEntity(joined))
        return;

    CBasePlayer* joinedPlayer = (CBasePlayer*)CBasePlayer::Instance(&joined->v);
    if (!joinedPlayer || !joinedPlayer->pev)
        return;

    const int senderIndex = ENTINDEX(joined) - 1;
    if (senderIndex < 0 || senderIndex >= MAX_BOT_CHAT_CLIENTS)
        return;

    if (g_interactionLastGameTime >= 0.0f &&
        gpGlobals->time < g_interactionLastGameTime)
        BotChat_ResetInteractionState(&g_interactionState);
    g_interactionLastGameTime = gpGlobals->time;

    ++g_interactionEventSerial;
    if (g_interactionEventSerial == 0)
        ++g_interactionEventSerial;

    const char* playerName = joinedPlayer->pev->netname
        ? STRING(joinedPlayer->pev->netname) : "";
    const BotChatInteraction interaction =
        EqualsAsciiInsensitive(playerName, "Cgjfmgslcjc")
            ? BotChatInteraction::KnownPlayer
            : BotChatInteraction::Greeting;
    const BotLanguage language = GunmodBotLanguageMode() == 1
        ? BotLanguage::English : BotLanguage::Chinese;
    const unsigned int eventToken = g_interactionEventSerial ^
        (static_cast<unsigned int>(senderIndex + 1) << 24);

    CBaseEntity* entity = nullptr;
    while ((entity = FindNextBotEntity(entity)) != nullptr)
    {
        CBasePlayer* bot = (CBasePlayer*)CBasePlayer::Instance(entity->pev);
        if (!bot || !bot->pev ||
            !GunmodBot_IsBotEntity(bot->edict()))
            continue;

        const int slot = GunmodBot_GetBotSlot(bot->edict());
        if (slot < 0 || slot >= MAX_BOT_CHAT_CLIENTS)
            continue;

        const unsigned int botRandom = MixInteraction(
            g_interactionEventSerial * 2654435761u ^
            static_cast<unsigned int>(senderIndex + 1) * 2246822519u ^
            static_cast<unsigned int>(slot + 1) * 3266489917u);
        if (!BotChat_TryClaimInteraction(&g_interactionState,
            static_cast<unsigned int>(senderIndex), static_cast<unsigned int>(slot),
            eventToken ? eventToken : 1u, gpGlobals->time, botRandom, false))
            continue;

        const char* reply = BotChat_SelectInteractionLine(interaction, language, botRandom >> 3);
        if (reply && reply[0])
            GunmodBotChat_QueueReply(bot->edict(), reply,
                gpGlobals->time + 0.25f +
                static_cast<float>(botRandom % 1800u) / 1000.0f, 0);
    }
}
#endif



#ifndef CLIENT_DLL
namespace {
struct PendingBotChat
{
    edict_t* speaker;
    float due;
    char line[128];
    int teamOnly;
};
static PendingBotChat g_pendingBotChat[32] = {};
static unsigned int g_pendingBotChatCount = 0;
static float g_nextBotChatFlush = 0.0f;
static float g_nextBotToBotChat = 0.0f;
static float g_lastBotChatTime = -1.0f;
static edict_t* g_botChatReplySpeaker = nullptr;
static float g_botChatReplyTime = 0.0f;
static char g_botChatReplyLine[128] = {};

static unsigned int BotChatRuntimeRandom()
{
    static unsigned int serial = 0x4f1bbcdcu;
    ++serial;
    return MixInteraction(serial ^ static_cast<unsigned int>(gpGlobals->time * 1000.0f));
}

static void BotChat_SendLine(edict_t* speakerEdict, const char* line, int teamOnly)
{
    if (!speakerEdict || speakerEdict->free || !line || !line[0] ||
        !GunmodBot_IsBotEntity(speakerEdict))
        return;
    CBasePlayer* speaker = (CBasePlayer*)CBasePlayer::Instance(&speakerEdict->v);
    if (!speaker || !speaker->pev)
        return;

    char text[192];
    if (speakerEdict->v.flags & FL_FAKECLIENT) {
        safe_snprintf(text, sizeof(text), "%c%s: %s\n", 2,
            STRING(speaker->pev->netname), line);
    } else {
        // Sender index 0 avoids client player-info lookups for a server Bot.
        safe_snprintf(text, sizeof(text), "%s: %s\n",
            STRING(speaker->pev->netname), line);
    }
    CBaseEntity* entity = nullptr;
    while ((entity = UTIL_FindEntityByClassname(entity, "player")) != nullptr)
    {
        CBasePlayer* recipient = (CBasePlayer*)CBasePlayer::Instance(entity->pev);
        // Listen-server hosts are real recipients even though IsNetClient()
        // is false for the local host. Skip only other fake clients.
        if (!recipient || !recipient->pev ||
            (recipient->pev->flags & FL_FAKECLIENT) ||
            ENTINDEX(recipient->edict()) < 1 ||
            ENTINDEX(recipient->edict()) > gpGlobals->maxClients)
            continue;
        if (teamOnly && g_pGameRules &&
            g_pGameRules->PlayerRelationship(recipient, speaker) != GR_TEAMMATE)
            continue;
        MESSAGE_BEGIN(MSG_ONE, gmsgSayText, nullptr, recipient->pev);
            WRITE_BYTE((speakerEdict->v.flags & FL_FAKECLIENT)
                ? ENTINDEX(speakerEdict) : 0);
            WRITE_STRING(text);
        MESSAGE_END();
    }
    g_engfuncs.pfnServerPrint(text);
}
}
void GunmodBotChat_QueueReply(edict_t* speaker, const char* line, float due, int teamOnly)
{
    if (!speaker || speaker->free || !line || !line[0] ||
        !GunmodBot_IsBotEntity(speaker) || g_pendingBotChatCount >= 32)
        return;
    PendingBotChat& item = g_pendingBotChat[g_pendingBotChatCount++];
    item.speaker = speaker;
    item.due = due;
    item.teamOnly = teamOnly;
    strncpy(item.line, line, sizeof(item.line) - 1);
    item.line[sizeof(item.line) - 1] = 0;
}

void GunmodBotChat_Think()
{
    if (!gpGlobals)
        return;
    const float now = gpGlobals->time;
    if (g_lastBotChatTime >= 0.0f && now < g_lastBotChatTime)
    {
        g_pendingBotChatCount = 0;
        g_nextBotChatFlush = 0.0f;
        g_nextBotToBotChat = now + 20.0f;
        g_botChatReplySpeaker = nullptr;
        g_botChatReplyLine[0] = 0;
    }
    g_lastBotChatTime = now;
    if (g_nextBotToBotChat == 0.0f)
        g_nextBotToBotChat = now + 25.0f;

    if (now >= g_nextBotChatFlush && g_pendingBotChatCount > 0)
    {
        unsigned int selected = g_pendingBotChatCount;
        float earliest = 1.0e30f;
        for (unsigned int i = 0; i < g_pendingBotChatCount; ++i)
        {
            if (g_pendingBotChat[i].due <= now && g_pendingBotChat[i].due < earliest)
            {
                selected = i;
                earliest = g_pendingBotChat[i].due;
            }
        }
        if (selected < g_pendingBotChatCount)
        {
            BotChat_SendLine(g_pendingBotChat[selected].speaker, g_pendingBotChat[selected].line, g_pendingBotChat[selected].teamOnly);
            for (unsigned int i = selected + 1; i < g_pendingBotChatCount; ++i)
                g_pendingBotChat[i - 1] = g_pendingBotChat[i];
            --g_pendingBotChatCount;
            g_nextBotChatFlush = now + 0.42f;
        }
    }

    if (g_botChatReplySpeaker && now >= g_botChatReplyTime)
    {
        GunmodBotChat_QueueReply(g_botChatReplySpeaker, g_botChatReplyLine, now, 0);
        g_botChatReplySpeaker = nullptr;
        g_botChatReplyLine[0] = 0;
    }
    if (now < g_nextBotToBotChat || g_pendingBotChatCount != 0 || g_botChatReplySpeaker)
        return;

    edict_t* bots[32];
    unsigned int count = 0;
    CBaseEntity* entity = nullptr;
    while ((entity = FindNextBotEntity(entity)) != nullptr && count < 32)
        if (entity->pev && GunmodBot_IsBotEntity(entity->edict()))
            bots[count++] = entity->edict();

    const unsigned int random = BotChatRuntimeRandom();
    g_nextBotToBotChat = now + 45.0f + static_cast<float>(random % 75000u) / 1000.0f;
    if (count < 2)
        return;

    const unsigned int first = random % count;
    const unsigned int second = (first + 1u + ((random >> 8) % (count - 1u))) % count;
    const BotLanguage language = GunmodBotLanguageMode() == 1 ?
        BotLanguage::English : BotLanguage::Chinese;
    static const char* const zhOpen[] = {
        "这局怎么全是高手？",
        "我刚才那枪帅不帅？",
        "哥打的不是枪，是寂寞。",
        "你看见刚才那个人怎么没的吗？",
        "这波属于是优势在我。",
        "我超，黑山基地！",
        "你搁这儿练枪呢？",
        "典中典，刚复活就没了。",
        "别急，我在加载实力。",
        "有一说一，这地图真不小。",
        "这枪法，建议直接入典。",
        "我先润了，回头再说。",
        "我这波属于战略性撤退。",
        "我没输，我只是暂时退出战场。",
        "兄弟，你的鼠标是不是反着拿的？",
        "我刚刚那波操作能上集锦。",
        "哥的枪法只发挥了百分之零点一。",
        "这波我在大气层。",
        "对面肯定开挂，不然解释不通。",
        "我不是菜，我只是还没热身。",
        "这地图我熟，虽然第一次来。",
        "别看我死得快，我复活也快。",
        "你看起来很像一个职业哥。",
        "这不是失误，这是战术性空枪。",
        "康神开播了！",
        "真的假的？",
        "我去，真开播了！",
        "你们不要再说我胖了！",
        "我真比以前瘦了！",
        "我真的受不了了嘞！",
        "要炸就炸暴力点！",
        "这不是外挂？",
        "我中立的啊。",
        "Nice！Let's go——！",
        "李建国是谁呀？",
        "王建国是谁呀？",
        "张建国是谁呀？",
        "灭建国是谁呀？",
        "扎啤吧？",
        "还有富哥？",
        "！？富富？！",
        "！？强强？！",
        "！？弱弱？！",
        "我的刀盾。",
        "你们太坏了，我不和你们玩了。",
        "我要告老师！",
        "这下玩大了。",
        "你们先别急，我有一个问题。",
        "我刚才是不是说了什么？",
        "有没有一种可能，事情没那么简单？",
        "不是，怎么又是我？",
        "等一下，这合理吗？",
        "我宣布，这把有说法。",
        "我刚进来，发生什么了？",
        "谁能解释一下现在的情况？",
        "这谁顶得住啊？",
        "我本来不想笑的。",
        "这也能接上？",
        "你先说，我听着。",
        "哥几个，出来说句话。",
        "有人在吗？我测试一下……",
        "刚才那一下谁看见了？",
        "我有个大胆的想法。",
        "别问，问就是意外。",
        "这波属于是预料之外。",
        "我感觉事情开始不对劲了。",
        "先让我缓一缓。",
        "我宣布暂停五秒。",
        "刚才那位再说一遍？",
        "你这句话信息量有点大。",
        "我好像听懂了，又好像没有。",
        "今天的节目效果有了。",
        "不是吧，还能这样？",
        "我先声明，我什么都没干。",
        "不不不，这无疑是可怕的！",
        "这分明是好事啊！",
        "你这个扎口！",
        "你无疑是十八码的！",
        "六六六，你这个艾斯贼！",
        "看来只能靠七位分别一下了！"
    };
    static const char* const zhReply[] = {
        "你先把人打中再说。",
        "绷不住了。",
        "急了急了。",
        "你也没好到哪去。",
        "别尬黑，我刚才是手滑。",
        "6，还是你会玩。",
        "典！太典了！",
        "你这属于是五十步笑百步。",
        "懂了，下一把你C。",
        "别说了，黑山要塌了。",
        "真的假的？",
        "我去，真开播了！",
        "你们不要再说我胖了！",
        "我真比以前瘦了！",
        "我真的受不了了嘞！",
        "收到，暴力了啊！",
        "你说的这个我不太能理解。",
        "你先解释一下建国是谁。",
        "还有富哥？",
        "！？富富？！",
        "！？强强？！",
        "！？弱弱？！",
        "不是哥们，你认真的吗？",
        "你先别急着下结论。",
        "这就开始了？",
        "我还没反应过来呢。",
        "你怎么知道的？",
        "我不理解，但我大受震撼。",
        "这合理吗？这不合理吧？",
        "别急，先让我笑一会儿。",
        "你把话说清楚。",
        "细说，展开讲讲。",
        "有没有懂哥解释一下？",
        "我宣布你赢了，行了吧。",
        "你先把刚才的话收回去。",
        "这波我站旁边。",
        "我只是个路过的。",
        "怎么突然就变成这样了？",
        "你们是不是串通好了？",
        "我刚才就不该接话。",
        "我现在退出还来得及吗？",
        "这下玩大了。",
        "我要告老师！",
        "你们太坏了，我不和你们玩了。",
        "这话可不兴乱说啊。",
        "我听见了，但我不承认。",
        "你这理解能力有待提高。",
        "好好好，都让你说完了。",
        "我先沉默一会儿。",
        "这已经不是枪法的问题了。",
        "你刚才是不是故意的？",
        "我感觉你在针对我。",
        "你先证明一下。",
        "这波属于是反向操作。",
        "我刚刚是不是错过了什么？",
        "这谁能想到啊？",
        "不是，怎么还能这样？",
        "我真的绷不住了。",
        "我先说一句：离谱。",
        "这也太离谱了吧？",
        "你这个老牧师的！",
        "扎口无疑是最肥美的！",
        "不不不，我无疑是兴奋的！",
        "你这个艾斯贼！",
        "十八码的，真是可怕！",
        "这无疑是好事啊！"
    };
    static const char* const enOpen[] = {
        "This lobby is full of pros.", "Was that shot clean or what?",
        "I play for the sheer loneliness.", "Did you see that guy disappear?",
        "Skill issue? Not mine.", "Black Mesa moment.", "Just warming up.",
        "That was a tactical retreat.", "I didn't lose, I logged out temporarily.",
        "Is your mouse upside down?", "That play belongs in a montage.",
        "My aim was at one percent power.", "I'm playing in another dimension.",
        "They're definitely cheating. No other explanation.", "I'm not bad, just warming up.",
        "I know this map. First time here.", "I die fast, but respawn faster.",
        "You look like a pro gamer.", "That wasn't a miss, it was strategy."
    };
    static const char* const enReply[] = {
        "Try hitting something first.", "I'm dead serious.", "Cope harder.",
        "That was definitely lag.", "Sure, buddy.", "Classic.", "Nice try.", "Don't hype yourself up.",
        "Professional gamer, huh?", "You said that last respawn.",
        "Maybe hit the wall first.", "Is that your highlight reel?",
        "That was a tactical miss.", "You call that a strategy?",
        "Not the flex you think it is.", "I saw that wall collision.",
        "Five-star confidence, zero-star aim.", "Let's win one first.",
        "You're in the stratosphere; I'm underground.", "I have no comment.",
        "Good speech. Stop talking now.", "Sure, I'll believe that.",
        "Your confidence is impressive.", "Was that lag or was that you?"
    };
    const char* opening = language == BotLanguage::English ?
        enOpen[random % (sizeof(enOpen) / sizeof(enOpen[0]))] :
        zhOpen[random % (sizeof(zhOpen) / sizeof(zhOpen[0]))];
    const char* answer = language == BotLanguage::English ?
        enReply[(random >> 12) % (sizeof(enReply) / sizeof(enReply[0]))] :
        zhReply[(random >> 12) % (sizeof(zhReply) / sizeof(zhReply[0]))];
    // Occasionally play a recognizable multi-bot meme as a timed sequence.
    // The original two-line banter remains the default path.
    if (language == BotLanguage::Chinese && (random % 100u) < 22u)
    {
        const float gap = 1.65f;
        const unsigned int third = (second + 1u) % count;
        const unsigned int fourth = (third + 1u) % count;
        if ((random % 3u) == 0u)
        {
            // KSKBL: CXY discovers KangKang is live, then the familiar denial.
            GunmodBotChat_QueueReply(bots[first], "康神开播了！", now + 0.2f, 0);
            GunmodBotChat_QueueReply(bots[second], "真的假的？", now + 0.2f + gap, 0);
            GunmodBotChat_QueueReply(bots[second], "我去，真开播了！", now + 0.2f + gap * 2.0f, 0);
            GunmodBotChat_QueueReply(bots[third], "你们不要再说我胖了！", now + 0.2f + gap * 3.0f, 0);
            GunmodBotChat_QueueReply(bots[third], "我真比以前瘦了！", now + 0.2f + gap * 4.0f, 0);
            GunmodBotChat_QueueReply(bots[third], "你们再这么说，我真受不了了嘞！", now + 0.2f + gap * 5.0f, 0);
        }
        else if ((random % 3u) == 1u)
        {
            // CXY's paired explosive-callout line.
            GunmodBotChat_QueueReply(bots[first], "要炸就炸暴力点！", now + 0.2f, 0);
            GunmodBotChat_QueueReply(bots[second], "收到，暴力了啊！", now + 0.2f + gap, 0);
            GunmodBotChat_QueueReply(bots[third], "这不是外挂？", now + 0.2f + gap * 2.0f, 0);
        }
        else
        {
            // Build the "XX建国" gag from a real human player's current nickname.
            // This keeps the name variable instead of hard-coding 李/王/张建国.
            CBasePlayer* targetPlayer = nullptr;
            unsigned int humanCount = 0;
            CBaseEntity* targetEntity = nullptr;
            while ((targetEntity = UTIL_FindEntityByClassname(targetEntity, "player")) != nullptr)
            {
                CBasePlayer* candidate = (CBasePlayer*)CBasePlayer::Instance(targetEntity->pev);
                if (!candidate || !candidate->pev || (candidate->pev->flags & FL_FAKECLIENT) ||
                    !candidate->IsNetClient())
                    continue;
                ++humanCount;
                if ((BotChatRuntimeRandom() % humanCount) == 0u)
                    targetPlayer = candidate;
            }

            char dynamicNameLine[128];
            char dynamicNameFollowup[128];
            const char* targetName = targetPlayer && targetPlayer->pev->netname ?
                STRING(targetPlayer->pev->netname) : "这位玩家";
            safe_snprintf(dynamicNameLine, sizeof(dynamicNameLine), "%s建国是谁呀？", targetName);
            safe_snprintf(dynamicNameFollowup, sizeof(dynamicNameFollowup), "那%s建国又是谁呀？", targetName);
            GunmodBotChat_QueueReply(bots[first], dynamicNameLine, now + 0.2f, 0);
            GunmodBotChat_QueueReply(bots[second], dynamicNameFollowup, now + 0.2f + gap, 0);
            GunmodBotChat_QueueReply(bots[third], "你们太坏了，我不和你们玩了！", now + 0.2f + gap * 2.0f, 0);
            GunmodBotChat_QueueReply(bots[fourth], "这下玩大了。", now + 0.2f + gap * 3.0f, 0);
            GunmodBotChat_QueueReply(bots[first], "我要告老师！", now + 0.2f + gap * 4.0f, 0);
        }
        return;
    }
    GunmodBotChat_QueueReply(bots[first], opening, now + 0.2f, 0);
    g_botChatReplySpeaker = bots[second];
    strncpy(g_botChatReplyLine, answer, sizeof(g_botChatReplyLine) - 1);
    g_botChatReplyLine[sizeof(g_botChatReplyLine) - 1] = 0;
    g_botChatReplyTime = now + 2.5f + static_cast<float>((random >> 20) % 2500u) / 1000.0f;
}
#endif

}
