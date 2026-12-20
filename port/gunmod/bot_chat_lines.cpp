#include "bot_chat_lines.h"
namespace GunmodBot {
namespace {
unsigned int MixChat(unsigned int x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
static const char* const zh0[] = {"嗯……","这地方真安静。","我看看周围。","先观察一下。","有什么动静吗？","别急，慢慢来。","我在这里。","继续前进。"};
static const char* const en0[] = {"Hmm...","Quiet around here.","Checking the area.","Let's stay alert.","Anything moving?","No rush.","I'm here.","Moving on."};
static const char* const zh1[] = {"来了？","收到，出发吧。","准备好了。","跟上队伍。","我在这边。","一起行动。","见到你了。","走吧。"};
static const char* const en1[] = {"Hey.","Copy, let's move.","Ready.","Stay with the team.","I'm over here.","Moving together.","Good to see you.","Let's go."};
static const char* const zh2[] = {"发现敌人！","前面有人！","目标出现了。","小心，敌人在附近。","看到一个目标。","准备交火。","那边有动静！","敌人在那个方向。"};
static const char* const en2[] = {"Enemy spotted!","Contact ahead!","Target acquired.","Careful, hostiles nearby.","Got a target.","Prepare to engage.","Movement over there!","Enemy in that direction."};
static const char* const zh3[] = {"开火！","压制那个位置！","别让他跑了！","换个角度攻击。","继续压制！","我来吸引火力。","注意侧翼！","保持距离！"};
static const char* const en3[] = {"Open fire!","Suppress that position!","Don't let them get away!","Flanking from another angle.","Keep the pressure on!","I'll draw their fire.","Watch the flank!","Keep your distance!"};
static const char* const zh4[] = {"打中了！","目标中弹。","命中确认。","漂亮，继续！","这下应该有效。","击中目标！","有了！","再来一下。"};
static const char* const en4[] = {"Hit!","Target hit.","Confirmed hit.","Nice, keep it up!","That should hurt.","Got them!","There we go!","One more."};
static const char* const zh5[] = {"我中弹了！","嘶……挨了一下。","有人打我！","需要掩护！","我受伤了。","火力太猛了！","找掩体！","该死，打中了我。"};
static const char* const en5[] = {"I'm hit!","Ugh... took a hit.","Taking fire!","Need cover!","I'm wounded.","That's heavy fire!","Finding cover!","Damn, they got me."};
static const char* const zh6[] = {"我快撑不住了！","状态不太妙。","需要找地方躲一下。","血量见底了。","先撤到安全位置。","我需要喘口气。","别让我再挨一下。","情况危险！"};
static const char* const en6[] = {"I'm barely holding on!","Not looking good.","Need somewhere safe.","I'm critical.","Falling back to safety.","I need a breather.","One more hit and I'm done.","This is bad!"};
static const char* const zh7[] = {"解决一个！","目标清除。","搞定了。","威胁已排除。","漂亮！","倒下了！","少了一个敌人。","清理完成。"};
static const char* const en7[] = {"One down!","Target eliminated.","Got them.","Threat neutralized.","Nice!","They're down!","One less hostile.","Clear."};
static const char* const zh8[] = {"我倒下了……","呃啊！","撑不住了……","交给你们了。","我没了。","小心，他们还在！","这次失手了。","啊——"};
static const char* const en8[] = {"I'm down...","Argh!","I couldn't hold on...","It's up to you now.","I'm out.","Careful, they're still there!","That went badly.","Agh—"};
static const char* const zh9[] = {"换弹中！","弹匣空了，等一下。","装填中，掩护我。","正在换弹。","给我几秒钟。","弹药补充中。","暂时没子弹了！","换好就继续。"};
static const char* const en9[] = {"Reloading!","Empty mag, hold on.","Cover me, reloading.","Changing magazine.","Give me a second.","Topping up.","I'm dry!","Back in a moment."};
static const char* const zh10[] = {"小心手雷！","投掷物来了！","离开那个位置！","爆炸物，快躲开！","扔过去了！","注意爆炸范围。","别站在那儿！","清空那个角落！"};
static const char* const en10[] = {"Grenade!","Incoming explosive!","Get out of there!","Explosive, take cover!","送过去了！","Watch the blast radius.","Don't stand there!","Clear that corner!"};
static const char* const zh11[] = {"我来帮你。","收到你的信号。","我掩护你。","跟我来。","别落单。","注意队友位置。","一起推进。","我在你后面。"};
static const char* const en11[] = {"I'll help you.","Got your signal.","I've got your back.","Follow me.","Don't get separated.","Watch your teammate.","Push together.","I'm right behind you."};
static const char* const zh12[] = {"再找找看。","目标应该就在附近。","检查一下这个区域。","这里没有，换个方向。","继续搜索。","看看角落里有没有东西。","我去前面看看。","还没找到。"};
static const char* const en12[] = {"Keep looking.","The target should be nearby.","Check this area.","Nothing here, try another way.","Continue searching.","Check the corners.","I'll scout ahead.","Not found yet."};
static const char* const zh13[] = {"这条路走得通。","从这里绕过去。","我找到路了。","前面似乎能通过。","换条路线。","沿着墙边走。","先确认前方。","往那个方向移动。"};
static const char* const en13[] = {"This way is clear.","Let's go around.","Found a route.","Looks passable ahead.","Taking another route.","Stay close to the wall.","Check ahead first.","Moving that way."};
static const char* const zh14[] = {"我卡住了！","等一下，我被挡住了。","这地方过不去。","换个方向试试。","该死，卡在这里了。","我得退回去。","路线不对。","重新找路。"};
static const char* const en14[] = {"I'm stuck!","Hold on, I'm blocked.","Can't get through here.","Trying another direction.","Damn, I'm stuck.","Backing up.","Wrong route.","Recalculating."};
static const char* const zh15[] = {"跳过去！","漂亮的落点。","这下过去了。","再来一次跳跃。","抓住边缘了！","差一点就掉下去了。","动作还算顺利。","继续跑！"};
static const char* const en15[] = {"Jump it!","Nice landing.","Made it across.","One more jump.","Caught the edge!","That was close to a fall.","That went smoothly.","Keep moving!"};
static const char* const zh16[] = {"我去！","好险！","吓死我了。","差点就没了。","还好落地了。","这也太高了！","稳住，稳住。","总算活下来了。"};
static const char* const en16[] = {"Whoa!","That was close!","Scared me.","Almost got wrecked.","Glad I landed.","That's way too high!","Easy, easy.","Still alive."};
static const char* const zh17[] = {"目标完成。","继续执行任务。","这里已经处理好了。","下一个目标在哪？","别忘了任务目标。","守住这个位置。","我们快完成了。","任务还没结束。"};
static const char* const en17[] = {"Objective complete.","Continue the mission.","This area is handled.","Where's the next objective?","Keep the objective in mind.","Hold this position.","Almost done.","The mission isn't over."};
static const char* const zh18[] = {"赢了！","干得漂亮，大家！","这次配合不错。","总算结束了。","漂亮的胜利。","任务完成！","我们做到了。","打得不错。"};
static const char* const en18[] = {"We won!","Great work, everyone!","Good teamwork.","Finally over.","Beautiful victory.","Mission complete!","We did it.","Well played."};
static const char* const zh19[] = {"这局输了……","下次再来。","没能守住。","我们尽力了。","撤退失败。","情况失控了。","这次不太走运。","结束了……"};
static const char* const en19[] = {"We lost...","We'll get them next time.","Couldn't hold it.","We tried.","Retreat failed.","Things got out of hand.","Unlucky this time.","It's over..."};
struct Set { const char* const* zh; unsigned int zn; const char* const* enLines; unsigned int enCount; };
static const Set sets[] = {
{zh0,8,en0,8},
{zh1,8,en1,8},
{zh2,8,en2,8},
{zh3,8,en3,8},
{zh4,8,en4,8},
{zh5,8,en5,8},
{zh6,8,en6,8},
{zh7,8,en7,8},
{zh8,8,en8,8},
{zh9,8,en9,8},
{zh10,8,en10,8},
{zh11,8,en11,8},
{zh12,8,en12,8},
{zh13,8,en13,8},
{zh14,8,en14,8},
{zh15,8,en15,8},
{zh16,8,en16,8},
{zh17,8,en17,8},
{zh18,8,en18,8},
{zh19,8,en19,8}
};
}
unsigned int BotChat_LineCount(BotChatCategory category, BotLanguage language) {
 unsigned int i=static_cast<unsigned int>(category); if(i>=sizeof(sets)/sizeof(sets[0])) return 0;
 return language==BotLanguage::English ? sets[i].enCount : sets[i].zn+sets[i].enCount;
}
const char* BotChat_SelectLine(BotChatCategory category, BotLanguage language, unsigned int eventRandom) {
 unsigned int i=static_cast<unsigned int>(category); if(i>=sizeof(sets)/sizeof(sets[0])) return "";
 const Set& s=sets[i]; unsigned int r=MixChat(eventRandom);
 if(language==BotLanguage::English) return s.enLines[r%s.enCount];
 if(r%10u<2u) return s.enLines[(r>>4)%s.enCount];
 return s.zh[(r>>4)%s.zn];
}
}