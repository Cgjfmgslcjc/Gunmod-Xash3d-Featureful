#pragma once

namespace GunmodBot {
enum class BotLanguage : unsigned char { Chinese = 0, English = 1 };
enum class PanicFallAction : unsigned char { None, PanicSpinAndAirSteer, RecoverAfterLanding, ReactToDeath };
enum class PanicFallMessage : unsigned char {
    None,
    WoQu, WoCao, HaoXian, XianRen, ZhenCiJi, HaiHao, JiuMing, A,
    Omg, Wtf, Woah, CloseOne, HolyShit, ThatWasClose,
    WoKao, WanLe, Ao, ShuLe, Bu,
    Fk, Shit, Rip, ImDead, Damn
};
struct PanicFallContext {
    bool enabled, botAlive, grounded, falling, lowerGroundVisible, dropWasMisjudged;
    bool landingConfirmed, deathConfirmed, alreadyReacted, cooldownReady;
    float fallDistance, predictedDamage, currentHealth, fallSpeed, panicChance;
    BotLanguage language;
};
struct PanicFallPlan {
    PanicFallAction action;
    PanicFallMessage message;
    bool rotateView, applyAirSteer, attemptJumpInput, stopPanicInput;
};
PanicFallPlan ChoosePanicFallAction(const PanicFallContext& context, unsigned int eventRandom);
const char* PanicFallMessageText(PanicFallMessage message);
}
