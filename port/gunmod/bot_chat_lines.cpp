#include "bot_chat_lines.h"
namespace GunmodBot {
namespace {
unsigned int MixChat(unsigned int x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
static const char* const zh0[] = {"嗯。","看看。","走了。","在这。","继续。","……"};
static const char* const en0[] = {"Hmm.","Look around.","Moving.","I'm here.","Go on.","..."};
static const char* const zh1[] = {"看到你了。","有人！","来了！","那边！","有敌人！","找到你了。"};
static const char* const en1[] = {"There you are.","Contact!","Here we go!","Over there!","Enemy!","Found you."};
static const char* const zh2[] = {"吃我一枪！","接招！","去死吧！","开火！","别跑！","尝尝这个！"};
static const char* const en2[] = {"Take this!","Have some!","Die!","Fire!","Don't run!","Eat this!"};
static const char* const zh3[] = {"打中了！","漂亮！","命中！","中了。","再来！","有了！"};
static const char* const en3[] = {"Hit!","Nice!","Got you!","Tagged.","Again!","There!"};
static const char* const zh4[] = {"我中枪了！","疼！","可恶！","被打了！","偷袭？","还击！"};
static const char* const en4[] = {"I'm hit!","Ouch!","Damn!","Taking fire!","Cheap shot?","Firing back!"};
static const char* const zh5[] = {"撑不住了！","要没了！","快死了！","糟了！","危险！","撤一下！"};
static const char* const en5[] = {"I'm low!","Almost dead!","Nearly done!","Uh-oh!","Danger!","Backing off!"};
static const char* const zh6[] = {"干掉一个！","解决了！","漂亮！","拿下！","倒了！","下一个！"};
static const char* const en6[] = {"One down!","Got one!","Nice!","Eliminated!","Down!","Next!"};
static const char* const zh7[] = {"啊！","我死了！","可恶！","下次再来！","被干掉了！","呃……"};
static const char* const en7[] = {"Argh!","I'm dead!","Damn!","Next time!","Got fragged!","Ugh..."};
static const char* const zh8[] = {"报仇了！","还给你！","扯平了！","记住我了吧？","轮到我了！","抓到你了！"};
static const char* const en8[] = {"Payback!","Right back at you!","Even now!","Remember me?","My turn!","Got you back!"};
static const char* const zh9[] = {"换弹！","装填中！","等一下！","换个弹匣。","掩护我！","马上好！"};
static const char* const en9[] = {"Reloading!","Cover me!","One sec!","Changing mag!","Watch me!","Almost ready!"};
static const char* const zh10[] = {"没子弹了！","打空了！","弹药耗尽！","得找子弹。","空仓！","糟，没弹了！"};
static const char* const en10[] = {"Out of ammo!","I'm dry!","Empty!","Need ammo.","No rounds!","Damn, empty!"};
static const char* const zh11[] = {"新家伙！","换把枪！","拿到了！","这把不错。","武器到手！","试试这个。"};
static const char* const en11[] = {"New weapon!","Switching up!","Got it!","Nice gun.","Armed!","Let's try this."};
static const char* const zh12[] = {"补点血！","好多了！","回血了！","正需要这个。","续上了！","舒服。"};
static const char* const en12[] = {"Health!","Much better!","Healed up!","Needed that.","Back in shape!","Nice."};
static const char* const zh13[] = {"弹药到手！","正好缺这个。","补充弹药！","子弹来了！","有补给了。","够用了。"};
static const char* const en13[] = {"Ammo!","Just what I needed.","Resupplied!","More rounds!","Got supplies.","That's enough."};
static const char* const zh14[] = {"手雷！","躲开！","尝尝这个！","扔过去了！","小心爆炸！","轰！"};
static const char* const en14[] = {"Grenade!","Move!","Have this!","Incoming!","Watch the blast!","Boom!"};
static const char* const zh15[] = {"队友！","跟上！","我来了！","干得好！","掩护一下！","别打自己人！"};
static const char* const en15[] = {"Teammate!","Follow me!","Coming!","Good job!","Cover me!","Watch your fire!"};
static const char* const zh16[] = {"救一下！","帮帮我！","需要支援！","来个人！","掩护我！","我有麻烦！"};
static const char* const en16[] = {"Help!","Need backup!","Support!","Anyone?","Cover me!","I'm in trouble!"};
static const char* const zh17[] = {"谢了！","多谢！","好队友！","收到！","漂亮配合！","干得好！"};
static const char* const en17[] = {"Thanks!","Cheers!","Good teammate!","Got it!","Nice teamwork!","Good job!"};
static const char* const zh18[] = {"菜！","就这？","哈哈！","太慢了！","再练练吧。","来啊！"};
static const char* const en18[] = {"Too easy!","That's it?","Haha!","Too slow!","Try again.","Come on!"};
static const char* const zh19[] = {"好险！","差点！","稳住！","活下来了！","吓一跳！","还好。"};
static const char* const en19[] = {"Close one!","So close!","Whoa!","Still alive!","That scared me!","Phew."};
static const char* const zh20[] = {"又来了！","复活了！","继续打！","我回来了！","再战！","准备好了！"};
static const char* const en20[] = {"Back again!","Respawned!","Let's fight!","I'm back!","Round two!","Ready!"};
struct Set { const char* const* zh; unsigned int zn; const char* const* en; unsigned int enCount; };
static const Set sets[] = {
{zh0,6,en0,6},
{zh1,6,en1,6},
{zh2,6,en2,6},
{zh3,6,en3,6},
{zh4,6,en4,6},
{zh5,6,en5,6},
{zh6,6,en6,6},
{zh7,6,en7,6},
{zh8,6,en8,6},
{zh9,6,en9,6},
{zh10,6,en10,6},
{zh11,6,en11,6},
{zh12,6,en12,6},
{zh13,6,en13,6},
{zh14,6,en14,6},
{zh15,6,en15,6},
{zh16,6,en16,6},
{zh17,6,en17,6},
{zh18,6,en18,6},
{zh19,6,en19,6},
{zh20,6,en20,6}
};
}
unsigned int BotChat_LineCount(BotChatCategory category, BotLanguage language) {
 unsigned int i=static_cast<unsigned int>(category); if(i>=sizeof(sets)/sizeof(sets[0])) return 0;
 return language==BotLanguage::English ? sets[i].enCount : sets[i].zn+sets[i].enCount;
}
const char* BotChat_SelectLine(BotChatCategory category, BotLanguage language, unsigned int eventRandom) {
 unsigned int i=static_cast<unsigned int>(category); if(i>=sizeof(sets)/sizeof(sets[0])) return "";
 const Set& s=sets[i]; unsigned int r=MixChat(eventRandom);
 if(language==BotLanguage::English) return s.en[r%s.enCount];
 if(r%10u<2u) return s.en[(r>>4)%s.enCount];
 return s.zh[(r>>4)%s.zn];
}
}