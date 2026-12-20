#include "bot_chat_lines.h"
namespace GunmodBot {
namespace {
unsigned int MixChat(unsigned int x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
static const char* const zh0[] = {"嗯。","看看。","走了。","在这。","继续。","……","就这？","这把有高手？","不是哥们。","绷不住了。","黑山基地今日份节目开始。","哥打的不是游戏，是寂寞。"};
static const char* const en0[] = {"Hmm.","Look around.","Moving.","I'm here.","Go on.","...","Anyone there?","This lobby has talent.","Bro, seriously?","I can't even.","Black Mesa never changes.","I play for the loneliness."};
static const char* const zh1[] = {"看到你了。","有人！","来了！","那边！","有敌人！","找到你了。","我超，有人！","这不巧了吗？","猎物出现了。","有老六！","来都来了。","别躲了，出来玩。"};
static const char* const en1[] = {"There you are.","Contact!","Here we go!","Over there!","Enemy!","Found you.","Oh, we got company!","Look alive!","Found one.","Sneaky little rat.","Come out, come out.","There you are."};
static const char* const zh2[] = {"吃我一枪！","接招！","去死吧！","开火！","别跑！","尝尝这个！","启动！","我直接梭哈！","接化发！","吃我一发！","别跑啊！","这波我必C。"};
static const char* const en2[] = {"Take this!","Have some!","Die!","Fire!","Don't run!","Eat this!","Send it!","Full send!","Have a taste!","Let's gooo!","Don't run now.","I'm built different."};
static const char* const zh3[] = {"打中了！","漂亮！","命中！","中了。","再来！","有了！","中了，舒服。","精准打击（大概）。","这波不亏。","拿捏了。","有效输出！","你掉血了吧？"};
static const char* const en3[] = {"Hit!","Nice!","Got you!","Tagged.","Again!","There!","Clean hit. Mostly.","That's value.","Gotcha.","Calculated.","Damage dealt.","You felt that."};
static const char* const zh4[] = {"我中枪了！","疼！","可恶！","被打了！","偷袭？","还击！","谁偷袭我？","我超！","有挂？","血压上来了。","疼疼疼！","这也能中？"};
static const char* const en4[] = {"I'm hit!","Ouch!","Damn!","Taking fire!","Cheap shot?","Firing back!","Who hit me?","What the hell?","Is that lag?","That actually hurt.","Rude.","How did that hit?"};
static const char* const zh5[] = {"撑不住了！","要没了！","快死了！","糟了！","危险！","撤一下！","寄了。","危！","血条告急。","我要似了。","不妙不妙。","先战略撤退。"};
static const char* const en5[] = {"I'm low!","Almost dead!","Nearly done!","Uh-oh!","Danger!","Backing off!","I'm cooked.","Health critical.","It's so over.","Not looking good.","Need a minute.","Tactical retreat."};
static const char* const zh6[] = {"干掉一个！","解决了！","漂亮！","拿下！","倒了！","下一个！","拿下！","这波优势在我。","下一个是谁？","我真厉害。","轻轻松松。","别问，问就是枪法。"};
static const char* const en6[] = {"One down!","Got one!","Nice!","Eliminated!","Down!","Next!","That's one.","We take those.","Next victim?","Too clean.","Light work.","Call me the carry."};
static const char* const zh7[] = {"啊！","我死了！","可恶！","下次再来！","被干掉了！","呃……","我超，没了。","寄！","人没了。","这波属于意外。","我还会回来的。","对面开了吧？"};
static const char* const en7[] = {"Argh!","I'm dead!","Damn!","Next time!","Got fragged!","Ugh...","I'm gone.","Well, that's awkward.","Respawn time.","A minor setback.","I'll be back.","Must be hacks."};
static const char* const zh8[] = {"报仇了！","还给你！","扯平了！","记住我了吧？","轮到我了！","抓到你了！","君子报仇。","这下扯平了。","记仇小本本。","以牙还牙。","天道好轮回。","舒服了。"};
static const char* const en8[] = {"Payback!","Right back at you!","Even now!","Remember me?","My turn!","Got you back!","Payback delivered.","We're even.","I remember you.","Right back at you.","Karma.","Feels good."};
static const char* const zh9[] = {"换弹！","装填中！","等一下！","换个弹匣。","掩护我！","马上好！","装填中，别急。","暂停一下。","让我喘口气。","子弹在路上。","正在装弹。","装填动画呢。"};
static const char* const en9[] = {"Reloading!","Cover me!","One sec!","Changing mag!","Watch me!","Almost ready!","Reloading, relax.","Time out.","Give me a second.","Bullets incoming.","Loading...","Hold that thought."};
static const char* const zh10[] = {"没子弹了！","打空了！","弹药耗尽！","得找子弹。","空仓！","糟，没弹了！","弹尽粮绝。","没子弹了家人们。","空仓警告。","弹药呢？","谁有子弹？","寄了。"};
static const char* const en10[] = {"Out of ammo!","I'm dry!","Empty!","Need ammo.","No rounds!","Damn, empty!","I'm dry.","No ammo, bruh.","Empty warning.","Where are the bullets?","Need a resupply.","It's so over."};
static const char* const zh11[] = {"新家伙！","换把枪！","拿到了！","这把不错。","武器到手！","试试这个。","新玩具到手。","这把有说法。","换个思路。","火力升级。","这下稳了。","开盒！"};
static const char* const en11[] = {"New weapon!","Switching up!","Got it!","Nice gun.","Armed!","Let's try this.","New toy acquired.","Now we're talking.","Upgrade time.","More dakka.","This should help.","Fresh hardware."};
static const char* const zh12[] = {"补点血！","好多了！","回血了！","正需要这个。","续上了！","舒服。","续命成功。","血条回来了。","医学奇迹。","满血复活。","谢谢老板。","这波回血。"};
static const char* const en12[] = {"Health!","Much better!","Healed up!","Needed that.","Back in shape!","Nice.","Back in business.","Medical miracle.","Health restored.","Full health, baby.","Thanks, universe.","We take those."};
static const char* const zh13[] = {"弹药到手！","正好缺这个。","补充弹药！","子弹来了！","有补给了。","够用了。","弹药续上了。","补给到账。","又能开火了。","这下不缺了。","弹药自由。","续杯！"};
static const char* const en13[] = {"Ammo!","Just what I needed.","Resupplied!","More rounds!","Got supplies.","That's enough.","Ammo secured.","Supply drop, basically.","Back to shooting.","Stocked up.","Ammo freedom.","Refilled."};
static const char* const zh14[] = {"手雷！","躲开！","尝尝这个！","扔过去了！","小心爆炸！","轰！","有请下一位。","看烟花！","给你整个活。","小心地雷。","爆了爆了！","艺术就是爆炸。"};
static const char* const en14[] = {"Grenade!","Move!","Have this!","Incoming!","Watch the blast!","Boom!","Surprise delivery!","Fire in the hole!","Enjoy the fireworks.","Incoming party favor.","Boom time.","Art is explosive."};
static const char* const zh15[] = {"队友！","跟上！","我来了！","干得好！","掩护一下！","别打自己人！","自己人别开枪。","队友你别急。","这波配合。","来都来了。","别误伤。","你先上，我掩护。"};
static const char* const en15[] = {"Teammate!","Follow me!","Coming!","Good job!","Cover me!","Watch your fire!","Friendly, don't shoot!","I've got you.","Nice teamwork.","Don't panic.","Watch your fire.","You go, I'll cover."};
static const char* const zh16[] = {"救一下！","帮帮我！","需要支援！","来个人！","掩护我！","我有麻烦！","救一下啊。","我真顶不住了。","来个人吧。","这波要寄。","速来！","兄弟救我。"};
static const char* const en16[] = {"Help!","Need backup!","Support!","Anyone?","Cover me!","I'm in trouble!","A little help?","I'm not okay.","Anyone got me?","This is going badly.","Need backup.","Save me, please."};
static const char* const zh17[] = {"谢了！","多谢！","好队友！","收到！","漂亮配合！","干得好！","谢了老铁。","好人一生平安。","这波谢谢了。","靠谱！","有你是我的福气。","安排！"};
static const char* const en17[] = {"Thanks!","Cheers!","Good teammate!","Got it!","Nice teamwork!","Good job!","Much appreciated.","You're a real one.","Thanks, mate.","Legend.","Big respect.","Cheers."};
static const char* const zh18[] = {"菜！","就这？","哈哈！","太慢了！","再练练吧。","来啊！","就这？","典中典。","急了？","绷不住了。","建议重开。","你搁这刮痧呢？"};
static const char* const en18[] = {"Too easy!","That's it?","Haha!","Too slow!","Try again.","Come on!","That's it?","Classic.","You mad?","I'm losing it.","Uninstall moment.","Is that a tickle?"};
static const char* const zh19[] = {"好险！","差点！","稳住！","活下来了！","吓一跳！","还好。","我超，活了。","这波属于极限操作。","脚底板都麻了。","差点寄。","命硬。","稳如老狗。"};
static const char* const en19[] = {"Close one!","So close!","Whoa!","Still alive!","That scared me!","Phew.","Still alive!","That was close.","My ankles.","Nearly became a stain.","Built to last.","Calculated landing."};
static const char* const zh20[] = {"又来了！","复活了！","继续打！","我回来了！","再战！","准备好了！","我又双叒叕回来了。","复活甲生效。","第二回合。","这次不一样。","再战三百回合。","重整旗鼓。"};
static const char* const en20[] = {"Back again!","Respawned!","Let's fight!","I'm back!","Round two!","Ready!","Back from the dead.","Round two.","I'm back, baby.","New attempt.","Revenge arc.","Let's run it back."};
struct Set { const char* const* zh; unsigned int zn; const char* const* en; unsigned int enCount; };
static const Set sets[] = {
{zh0,12,en0,12},
{zh1,12,en1,12},
{zh2,12,en2,12},
{zh3,12,en3,12},
{zh4,12,en4,12},
{zh5,12,en5,12},
{zh6,12,en6,12},
{zh7,12,en7,12},
{zh8,12,en8,12},
{zh9,12,en9,12},
{zh10,12,en10,12},
{zh11,12,en11,12},
{zh12,12,en12,12},
{zh13,12,en13,12},
{zh14,12,en14,12},
{zh15,12,en15,12},
{zh16,12,en16,12},
{zh17,12,en17,12},
{zh18,12,en18,12},
{zh19,12,en19,12},
{zh20,12,en20,12}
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