#include "bot_cliff_behavior.h"

namespace GunmodBot {
CliffPlan ChooseCliffAction(const CliffContext& c,const DropDecision& memory) {
    CliffPlan p={CliffAction::None,false,false,false};
    if (!c.cliffDetected) return p;
    if (c.enemyThreat || c.damagedRecently) {
        p.action=CliffAction::Retreat; p.raiseView=true; p.abort=true; return p;
    }
    if (!c.stableObservationPoint) {
        p.action=CliffAction::Retreat; p.raiseView=true; return p;
    }

    const bool liveLandingSafe=c.landingHullValidated && c.landingHazardFree;
    const bool memorySafe=memory.found &&
        !memory.requiresFreshInspection &&
        memory.outcome==DropOutcome::Safe &&
        memory.confidence>=0.70f &&
        c.geometryMatchesMemory;
    const bool visibleSafe=c.lowerGroundVisible && liveLandingSafe;
    const bool safePrediction=c.predictedDamage>=0.0f &&
        c.currentHealth>c.predictedDamage+20.0f;

    if (!liveLandingSafe || !safePrediction) {
        if (memory.found && memory.outcome==DropOutcome::Unsafe &&
            c.geometryMatchesMemory) {
            p.action=CliffAction::Retreat; p.raiseView=true; return p;
        }
        if (c.lowerGroundVisible || memorySafe) {
            p.action=CliffAction::Retreat; p.raiseView=true; return p;
        }
        p.action=CliffAction::ApproachCrouched;
        return p;
    }

    // A previously completed safe route, or a newly visible and fully
    // validated landing, can bypass the crouch/look-down inspection.
    if (memory.found && memory.outcome==DropOutcome::Cautious &&
        memory.preferredTraversal==DropTraversal::ControlledDrop &&
        visibleSafe && safePrediction) {
        p.action=CliffAction::ControlledDrop;
        return p;
    }

    if (memorySafe || visibleSafe) {
        // A validated live landing is enough to let a skilled bot try KZ once.
        // Successful traversal is then recorded and can be reused from memory.
        if (c.enoughRunup && c.hasAirControlSkill &&
            c.horizontalSpeed>=c.requiredKzSpeed &&
            (memory.mayUseKzChain || visibleSafe)) {
            p.action=CliffAction::KzChainDown;
        } else if (memory.mayUseDirectJump || (visibleSafe && c.enoughRunup)) {
            p.action=CliffAction::JumpDown;
        } else {
            p.action=CliffAction::WalkDown;
        }
        // The adapter releases duck as soon as authoritative movement says
        // the bot has left the ground, not merely when this plan is selected.
        p.releaseCrouch=(p.action==CliffAction::JumpDown ||
                         p.action==CliffAction::KzChainDown);
        return p;
    }

    if (!c.lowerGroundVisible) {
        p.action=c.grounded ? CliffAction::ApproachCrouched
                            : CliffAction::Retreat;
        return p;
    }

    p.action=CliffAction::InspectDownward;
    return p;
}
}