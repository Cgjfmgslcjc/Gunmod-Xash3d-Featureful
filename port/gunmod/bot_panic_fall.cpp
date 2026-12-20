#include "bot_panic_fall.h"

namespace GunmodBot {
namespace {
unsigned int Mix(unsigned int x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}
}

const char* PanicFallMessageText(PanicFallMessage message) {
    switch (message) {
    case PanicFallMessage::Omg: return "omg";
    case PanicFallMessage::Wtf: return "wtf";
    case PanicFallMessage::Woah: return "woah";
    case PanicFallMessage::WoQu: return "我去";
    case PanicFallMessage::Fk: return "fk";
    case PanicFallMessage::Shit: return "shit";
    case PanicFallMessage::WoKao: return "我靠";
    default: return "";
    }
}

PanicFallPlan ChoosePanicFallAction(const PanicFallContext& c,
                                    unsigned int eventRandom) {
    PanicFallPlan p = {};
    p.action = PanicFallAction::None;

    if (!c.enabled || !c.cooldownReady || c.alreadyReacted)
        return p;

    if (c.deathConfirmed) {
        p.action = PanicFallAction::ReactToDeath;
        const unsigned int pick = Mix(eventRandom) % 3u;
        p.message = pick == 0 ? PanicFallMessage::Fk :
                    pick == 1 ? PanicFallMessage::Shit : PanicFallMessage::我靠;
        p.stopPanicInput = true;
        return p;
    }

    if (c.landingConfirmed && c.botAlive) {
        p.action = PanicFallAction::RecoverAfterLanding;
        const unsigned int pick = Mix(eventRandom) % 4u;
        p.message = pick == 0 ? PanicFallMessage::Omg :
                    pick == 1 ? PanicFallMessage::Wtf :
                    pick == 2 ? PanicFallMessage::Woah : PanicFallMessage::我去;
        p.stopPanicInput = true;
        return p;
    }

    // Only trigger on a newly misjudged, genuinely dangerous fall. Do not
    // turn ordinary planned drops or known KZ routes into panic performances.
    if (!c.botAlive || !c.falling || !c.lowerGroundVisible ||
        !c.dropWasMisjudged || c.grounded)
        return p;

    float chance = c.panicChance;
    if (chance < 0.0f) chance = 0.0f;
    if (chance > 1.0f) chance = 1.0f;
    const float roll = float(Mix(eventRandom) & 0x00ffffffu) / 16777215.0f;
    if (roll > chance)
        return p;

    p.action = PanicFallAction::PanicSpinAndAirSteer;
    p.rotateView = true;
    p.applyAirSteer = true;
    // A jump press is only an attempted panic response. The movement adapter
    // must obey engine movement rules and must not assume it cancels falling.
    p.attemptJumpInput = true;
    return p;
}
}