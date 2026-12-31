#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "bot_singleplayer.h"

#include <cmath>

class CGunmodServerBotPlayer : public CBasePlayer {
public:
    bool IsNetClient() override { return false; }
    bool IsPlayer() override { return false; }
    int DefaultClassify() override { return CLASS_PLAYER_ALLY; }
    int Classify() override { return CLASS_PLAYER_ALLY; }
    void UpdateClientData() override {}

    TakeDamageResult TakeDamage(entvars_t* inflictor, entvars_t* attacker,
        const DamageInfo& damageInfo) override {
        return CBaseMonster::TakeDamage(inflictor, attacker, damageInfo);
    }

    KilledResult Killed(entvars_t* inflictor, entvars_t* attacker,
        int gib) override {
        // A single-player NPC owns at most one weapon. Drop it before the
        // monster death lifecycle changes the active-item state.
        CBasePlayerWeapon* carried = m_pActiveItem;
        if (!carried) {
            for (int i = 0; i < MAX_WEAPONS; ++i) {
                if (m_rgpPlayerWeapons[i]) {
                    carried = m_rgpPlayerWeapons[i];
                    break;
                }
            }
        }
        if (carried)
            carried->Drop();

        // NPC death is final: never enter the multiplayer player respawn path.
        return CBaseMonster::Killed(inflictor, attacker, gib);
    }
};
LINK_ENTITY_TO_CLASS(gunmod_bot, CGunmodServerBotPlayer)

namespace GunmodBot {

void RunSinglePlayerNpcBotFrame(edict_t* bot, CBasePlayer* player,
    const Vector& viewAngles, float forwardMove, float sideMove,
    unsigned short buttons, unsigned char moveMsec) {
    if (!bot || !player)
        return;

    const unsigned short attackMask = IN_ATTACK | IN_ATTACK2;
    const bool attackPressed = (buttons & attackMask) != 0 &&
        (bot->v.button & attackMask) == 0;

    bot->v.v_angle = viewAngles;
    bot->v.angles.x = 0.0f;
    bot->v.angles.y = viewAngles.y;
    bot->v.angles.z = 0.0f;
    bot->v.button = buttons;
    player->PreThink();

    const float yaw = viewAngles.y * 0.017453292519943295f;
    const float forwardX = std::cos(yaw);
    const float forwardY = std::sin(yaw);
    const float targetX = forwardX * forwardMove - forwardY * sideMove;
    const float targetY = forwardY * forwardMove + forwardX * sideMove;
    const float dt = static_cast<float>(moveMsec) * 0.001f;
    const float maxDelta = 900.0f * dt;
    const float dx = targetX - bot->v.velocity.x;
    const float dy = targetY - bot->v.velocity.y;
    const float delta = std::sqrt(dx * dx + dy * dy);
    if (delta > maxDelta && delta > 0.001f) {
        bot->v.velocity.x += dx * (maxDelta / delta);
        bot->v.velocity.y += dy * (maxDelta / delta);
    } else {
        bot->v.velocity.x = targetX;
        bot->v.velocity.y = targetY;
    }

    if ((buttons & IN_JUMP) && (bot->v.flags & FL_ONGROUND) &&
        !(bot->v.flags & FL_DUCKING)) {
        bot->v.velocity.z = 270.0f;
        bot->v.flags &= ~FL_ONGROUND;
    }

    // Player PostThink advances weapon logic, but the NPC animation is
    // explicitly driven here so it does not depend on a client prediction
    // or network-player update callback.
    player->PostThink();
    if (attackPressed)
        player->SetAnimation(PLAYER_ATTACK1);
    else if (std::fabs(forwardMove) > 1.0f || std::fabs(sideMove) > 1.0f)
        player->SetAnimation(PLAYER_WALK);
    else
        player->SetAnimation(PLAYER_IDLE);
}

} // namespace GunmodBot
