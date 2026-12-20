#include "bot_panic_fall.h"
#include <cmath>

namespace GunmodBot {
namespace {
unsigned int Mix(unsigned int x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15;
    x *= 0x846ca68bu; x ^= x >> 16; return x;
}
PanicFallMessage PickSurvivalMessage(BotLanguage language, unsigned int r) {
    static const PanicFallMessage zh[] = {PanicFallMessage::WoQu, PanicFallMessage::WoCao, PanicFallMessage::HaoXian, PanicFallMessage::XianRen, PanicFallMessage::ZhenCiJi, PanicFallMessage::HaiHao, PanicFallMessage::JiuMing, PanicFallMessage::A};
    static const PanicFallMessage en[] = {PanicFallMessage::Omg, PanicFallMessage::Wtf, PanicFallMessage::Woah, PanicFallMessage::CloseOne, PanicFallMessage::HolyShit, PanicFallMessage::ThatWasClose};
    if (language == BotLanguage::English) return en[r % 6u];
    return (r % 10u < 2u) ? en[(r >> 4) % 6u] : zh[(r >> 4) % 8u];
}
PanicFallMessage PickDeathMessage(BotLanguage language, unsigned int r) {
    static const PanicFallMessage zh[] = {PanicFallMessage::WoKao, PanicFallMessage::WanLe, PanicFallMessage::Ao, PanicFallMessage::ShuLe, PanicFallMessage::Bu};
    static const PanicFallMessage en[] = {PanicFallMessage::Fk, PanicFallMessage::Shit, PanicFallMessage::Rip, PanicFallMessage::ImDead, PanicFallMessage::Damn};
    if (language == BotLanguage::English) return en[r % 5u];
    return (r % 10u < 2u) ? en[(r >> 4) % 5u] : zh[(r >> 4) % 5u];
}
}
const char* PanicFallMessageText(PanicFallMessage m) {
    switch (m) {
    case PanicFallMessage::WoQu: return "我去"; case PanicFallMessage::WoCao: return "我操";
    case PanicFallMessage::HaoXian: return "好险"; case PanicFallMessage::XianRen: return "吓人";
    case PanicFallMessage::ZhenCiJi: return "真刺激"; case PanicFallMessage::HaiHao: return "还好";
    case PanicFallMessage::JiuMing: return "救命"; case PanicFallMessage::A: return "啊？";
    case PanicFallMessage::Omg: return "omg"; case PanicFallMessage::Wtf: return "wtf";
    case PanicFallMessage::Woah: return "woah"; case PanicFallMessage::CloseOne: return "close one";
    case PanicFallMessage::HolyShit: return "holy shit"; case PanicFallMessage::ThatWasClose: return "that was close";
    case PanicFallMessage::WoKao: return "我靠"; case PanicFallMessage::WanLe: return "完了";
    case PanicFallMessage::Ao: return "嗷"; case PanicFallMessage::ShuLe: return "鼠了";
    case PanicFallMessage::Bu: return "不——"; case PanicFallMessage::Fk: return "fk";
    case PanicFallMessage::Shit: return "shit"; case PanicFallMessage::Rip: return "rip";
    case PanicFallMessage::ImDead: return "I'm dead"; case PanicFallMessage::Damn: return "damn";
    default: return "";
    }
}
PanicFallPlan ChoosePanicFallAction(const PanicFallContext& c, unsigned int eventRandom) {
    PanicFallPlan p = {};
    if (!c.enabled || !c.cooldownReady || c.alreadyReacted) return p;
    const unsigned int r = Mix(eventRandom);
    if (c.deathConfirmed) {
        p.action = PanicFallAction::ReactToDeath; p.message = PickDeathMessage(c.language, r);
        p.stopPanicInput = true; return p;
    }
    if (c.landingConfirmed && c.botAlive) {
        p.action = PanicFallAction::RecoverAfterLanding; p.message = PickSurvivalMessage(c.language, r);
        p.stopPanicInput = true; return p;
    }
    if (!c.botAlive || !c.falling || !c.lowerGroundVisible || !c.dropWasMisjudged || c.grounded) return p;
    if (!std::isfinite(c.panicChance))
        return p;
    float chance = c.panicChance;
    if (chance < 0.0f) chance = 0.0f;
    if (chance > 1.0f) chance = 1.0f;
    // Use [0, 1) so zero chance never triggers and full chance always does.
    const float roll = float(r & 0x00ffffffu) / 16777216.0f;
    if (roll >= chance) return p;
    p.action = PanicFallAction::PanicSpinAndAirSteer;
    p.rotateView = true; p.applyAirSteer = true; p.attemptJumpInput = true;
    return p;
}
}
