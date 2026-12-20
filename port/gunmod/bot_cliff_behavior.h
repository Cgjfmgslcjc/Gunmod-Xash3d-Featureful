#pragma once
#include "bot_drop_memory.h"

namespace GunmodBot {
enum class CliffAction : unsigned char {
    None, ApproachCrouched, InspectDownward, Retreat,
    WalkDown, ControlledDrop, JumpDown, KzChainDown
};

struct CliffContext {
    bool cliffDetected;
    bool stableObservationPoint;
    bool lowerGroundVisible;
    bool landingHullValidated;
    bool landingHazardFree;
    bool geometryMatchesMemory;
    bool grounded;
    bool enemyThreat;
    bool damagedRecently;
    bool enoughRunup;
    bool hasAirControlSkill;
    float currentHealth;
    float predictedDamage;
    float horizontalSpeed;
    float requiredKzSpeed;
};

struct CliffPlan {
    CliffAction action;
    bool releaseCrouch;
    bool raiseView;
    bool abort;
};

// Pure server-side policy. The game-DLL adapter supplies authoritative traces,
// movement state and threat information; this class never issues engine calls.
CliffPlan ChooseCliffAction(const CliffContext& context,
                            const DropDecision& remembered);
}