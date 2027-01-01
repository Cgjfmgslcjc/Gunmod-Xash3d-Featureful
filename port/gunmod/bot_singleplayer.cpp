#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "bot_singleplayer.h"

#include <cmath>

class CGunmodServerBotPlayer : public CBasePlayer {
public:
    // A server-owned NPC borrows the player inventory/weapon implementation,
    // but it must never execute the player spawn or per-frame game-rule path.
    void Spawn() override {
        pev->classname = MAKE_STRING("gunmod_bot");
        pev->armorvalue = 0;
        pev->takedamage = DAMAGE_AIM;
        pev->solid = SOLID_SLIDEBOX;
        pev->movetype = MOVETYPE_STEP;
        pev->health = pev->max_health = 100.0f;
        // Match Featureful's CBasePlayer::Spawn proxy-flag initialization,
        // then mark this server-owned entity as a monster-side companion.
        pev->flags &= FL_PROXY;
        pev->flags |= FL_MONSTER;
        pev->air_finished = gpGlobals->time + AIRTIME;
        pev->dmg = 2;
        pev->effects = 0;
        pev->deadflag = DEAD_NO;
        pev->dmg_take = 0;
        pev->dmg_save = 0;
        pev->friction = 1.0f;
        pev->gravity = 1.0f;

        m_bitsHUDDamage = -1;
        m_bitsDamageType = 0;
        m_afPhysicsFlags = 0;
        m_fLongJump = false;
        pev->fov = m_iFOV = 0;
        m_iClientFOV = -1;
        m_ClientSndRoomtype = -1;
        m_flNextDecalTime = 0.0f;
        m_flgeigerDelay = gpGlobals->time + 2.0f;
        m_flTimeStepSound = 0.0f;
        m_iStepLeft = 0;
        SetMyFieldOfView(0.5f);
        m_flNextAttack = UTIL_WeaponTimeBase();
        m_iFlashBattery = 99;
        m_flFlashLightTime = 1.0f;
        m_flFallVelocity = 0.0f;

        if (FBitSet(pev->flags, FL_DUCKING))
            UTIL_SetSize(pev, VEC_DUCK_HULL_MIN, VEC_DUCK_HULL_MAX);
        else
            UTIL_SetSize(pev, VEC_HULL_MIN, VEC_HULL_MAX);
        pev->view_ofs = VEC_VIEW;
        Precache();
        m_HackedGunPos = Vector(0, 32, 0);

        m_pLastItem = nullptr;
        m_fInitHUD = true; // SetMovementMode must never emit MSG_ONE for this NPC.
        m_iClientHideHUD = -1;
        m_fWeapon = false;
        m_pClientActiveItem = nullptr;
        MarkClientValuesForUpdate();

        for (int i = 0; i < MAX_AMMO_TYPES; ++i) {
            m_rgAmmo[i] = 0;
            m_rgAmmoLast[i] = 0;
        }
        m_lastx = m_lasty = 0.0f;
        m_flNextChatTime = gpGlobals->time;
        m_fInXen = false;
        for (int& maxAmmo : m_maxAmmoOverride)
            maxAmmo = 0;

        // Deliberately do not call the base player spawn implementation: it assigns the
        // "player" classname, FL_CLIENT, a player spawn spot/team, SET_VIEW,
        // and GameRules::PlayerSpawn() for the real local player.
    }

    bool IsNetClient() override { return false; }
    // IsPlayer is a gameplay capability used by weapon touch/pickup and
    // several player-item rules. This NPC still has no FL_CLIENT bit and
    // therefore consumes no engine client/player slot.
    bool IsPlayer() override { return true; }
    int DefaultClassify() override { return CLASS_PLAYER_ALLY; }
    int Classify() override { return CLASS_PLAYER_ALLY; }
    void UpdateClientData() override {}

    void PreThink() override {
        // Keep only the input edge bookkeeping needed by ItemPostFrame().
        // CBasePlayer::PreThink() calls GameRules::PlayerThink() and performs
        // player-only movement/HUD work, which is invalid for this NPC.
        const int buttonsChanged = m_afButtonLast ^ pev->button;
        m_afButtonPressed = buttonsChanged & pev->button;
        m_afButtonReleased = buttonsChanged & ~pev->button;

        // Preserve the weapon pre-frame and underwater damage behavior that
        // does not require a client slot or player HUD messages.
        UTIL_MakeVectors(pev->v_angle);
        ItemPreFrame();
        WaterMove();
    }

    void PostThink() override {
        if (IsFullyAlive())
            ItemPostFrame();

        // Preserve the model animation clock without invoking the player
        // PostThink path (powerups, player sounds, fall/player HUD side effects).
        if (IsFullyAlive())
            StudioFrameAdvance();
        m_afButtonLast = pev->button;
    }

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

    // Match the global bot_stop switch without bypassing the NPC's normal
    // damage, gravity, inventory and death lifecycle.
    if (IsAIStopped()) {
        forwardMove = 0.0f;
        sideMove = 0.0f;
        buttons = 0;
        bot->v.velocity.x = 0.0f;
        bot->v.velocity.y = 0.0f;
    }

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

    // Only the NPC override advances inventory weapons. Its animation is
    // driven explicitly here and does not rely on client prediction.
    player->PostThink();
    if (attackPressed)
        player->SetAnimation(PLAYER_ATTACK1);
    else if (std::fabs(forwardMove) > 1.0f || std::fabs(sideMove) > 1.0f)
        player->SetAnimation(PLAYER_WALK);
    else
        player->SetAnimation(PLAYER_IDLE);
}

} // namespace GunmodBot
