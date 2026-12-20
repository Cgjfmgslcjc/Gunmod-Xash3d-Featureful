#pragma once

namespace GunmodBot {
enum class PanicFallAction : unsigned char {
    None,
    PanicSpinAndAirSteer,
    RecoverAfterLanding,
    ReactToDeath
};

enum class PanicFallMessage : unsigned char {
    None,
    Omg,
    Wtf,
    Woah,
    WoQu,
    Fk,
    Shit,
    WoKao
};

struct PanicFallContext {
    bool enabled;
    bool botAlive;
    bool grounded;
    bool falling;
    bool lowerGroundVisible;
    bool dropWasMisjudged;
    bool landingConfirmed;
    bool deathConfirmed;
    bool alreadyReacted;
    bool cooldownReady;
    float fallDistance;
    float predictedDamage;
    float currentHealth;
    float fallSpeed;
    float panicChance; // 0..1, sampled once per fall event, not per frame
};

struct PanicFallPlan {
    PanicFallAction action;
    PanicFallMessage message;
    bool rotateView;
    bool applyAirSteer;
    bool attemptJumpInput;
    bool stopPanicInput;
};

// Pure policy. The server adapter owns the actual usercmd and chat dispatch.
// Messages are emitted only after authoritative landing/death confirmation.
PanicFallPlan ChoosePanicFallAction(const PanicFallContext& context,
                                    unsigned int eventRandom);
const char* PanicFallMessageText(PanicFallMessage message);
}