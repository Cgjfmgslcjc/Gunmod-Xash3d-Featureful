#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "monsters.h"
#include "weapons.h"
#include "player.h"
#include "gamerules.h"
#include "skill.h"
#include "gunmod_weapon_ids.h"
#include "gateofbabylon.h"

#include <cmath>
#include <cstring>

namespace
{
constexpr int MAX_GATE_SPAWNERS = 7;
constexpr float GATE_BOLT_AIR_SPEED = 2700.0f;
constexpr float GATE_BOLT_WATER_SPEED = 2000.0f;
constexpr float GATE_BOLT_DAMAGE_DIVISOR = 3.5f;

enum GateWeaponAnimation
{
    GATE_IDLE = 0,
    GATE_DRAW,
    GATE_HOLSTER,
    GATE_ATTACK1_HIT,
    GATE_ATTACK1_MISS,
    GATE_ATTACK2_MISS,
    GATE_ATTACK2_HIT,
    GATE_ATTACK3_MISS,
    GATE_ATTACK3_HIT
};

class CGateOfBabylon;

class CGateOfBabylonBolt final : public CBaseEntity
{
public:
    static CGateOfBabylonBolt* Create(CBasePlayer* owner, const Vector& origin,
        const Vector& direction, float speed);

    void Spawn() override;
    void Precache() override;
    int Save(CSave& save) override;
    int Restore(CRestore& restore) override;

    void EXPORT BubbleThink();
    void EXPORT BoltTouch(CBaseEntity* other);
    void EXPORT RemoveThink();
    float TouchGravGun(CBaseEntity* attacker, int stage);

private:
    void CreateTrail();

    int m_iTrail{0};
    float m_flExpireTime{0.0f};
    static TYPEDESCRIPTION m_SaveData[];
};

class CGateOfBabylonSpawner final : public CBaseEntity
{
public:
    static CGateOfBabylonSpawner* Create(CGateOfBabylon* weapon, int number);

    void Spawn() override;
    void Precache() override;
    int Save(CSave& save) override;
    int Restore(CRestore& restore) override;

    void EXPORT FollowPlayerThink();
    bool FireBolt(bool ignoreCooldown = false);
    bool IsReady() const { return gpGlobals->time >= m_flNextBoltTime; }
    bool IsOwnedBy(CBasePlayer* player);
    Vector GetLaunchOrigin();

private:
    void UpdatePosition();
    void Animate();
    bool FindAimPoint(Vector& direction);

    EHANDLE m_hWeapon;
    Vector m_vecOffset;
    float m_flNextBoltTime{0.0f};
    float m_flLastTimeAnim{0.0f};
    int m_iNumber{0};
    int m_iMaxFrames{0};
    static TYPEDESCRIPTION m_SaveData[];

    friend class CGateOfBabylon;
};

class CGateOfBabylon final : public CConfigurableWeapon
{
public:
    void Spawn() override;
    void PrecacheDefaultModelSounds() override;
    int WeaponId() const override { return WEAPON_GATEOFBABYLON; }
    bool IsEnabledInMod() override { return true; }
    bool UseDecrement() override { return false; }
    bool GetItemInfo(ItemInfo* info) override;
    WeaponParameters GetDefaultParameters() const override;
    bool AddToPlayer(CBasePlayer* player) override;
    bool Deploy() override;
    void Holster() override;
    void PrimaryAttack() override;
    void SecondaryAttack() override;
    void WeaponIdle() override;
    int ObjectCaps() override { return FCAP_ACROSS_TRANSITION; }

    int Save(CSave& save) override;
    int Restore(CRestore& restore) override;

    bool IntersectsOtherSpawner(const CGateOfBabylonSpawner* spawner);
    void ResetAfterMapTransition()
    {
        // Called from Restore, after the weapon's saved portal count and
        // handles have been read. Portal entities are map-local and cannot be
        // trusted across a level transition, so remember how many to rebuild.
        m_iPendingSpawnerCount = Q_max(0, Q_min(m_iSpawnerCount, MAX_GATE_SPAWNERS));
        RemoveAllSpawners();
        m_flNextPrimaryAttack = UTIL_WeaponTimeBase();
        m_flNextSecondaryAttack = UTIL_WeaponTimeBase();
        m_flTimeWeaponIdle = UTIL_WeaponTimeBase();
    }
    CBasePlayer* GetOwnerPlayer() const { return m_pPlayer; }
    void OnPlayerRestore(CBasePlayer* player)
    {
        if (!player)
            return;
        m_pPlayer = player;
        EnsureRestoredSpawners();
        m_flNextPrimaryAttack = UTIL_WeaponTimeBase();
        m_flNextSecondaryAttack = UTIL_WeaponTimeBase();
        m_flTimeWeaponIdle = UTIL_WeaponTimeBase();
    }
    bool IsActiveForPlayer() const;
    int GetSpawnerCountForBot()
    {
        EnsureRestoredSpawners();
        CompactSpawnerList();
        return m_iSpawnerCount;
    }

private:
    void RemoveAllSpawners();
    void CompactSpawnerList();
    bool AddSpawner();
    void EnsureRestoredSpawners();

    int m_iSpawnerCount{0};
    int m_iPendingSpawnerCount{0};
    EHANDLE m_hSpawners[MAX_GATE_SPAWNERS];
    static TYPEDESCRIPTION m_SaveData[];

    friend class CGateOfBabylonSpawner;
};

bool CGateOfBabylonSpawner::IsOwnedBy(CBasePlayer* player)
{
    CGateOfBabylon* weapon = m_hWeapon.Entity<CGateOfBabylon>();
    return weapon && weapon->GetOwnerPlayer() == player;
}

Vector CGateOfBabylonSpawner::GetLaunchOrigin()
{
    CGateOfBabylon* weapon = m_hWeapon.Entity<CGateOfBabylon>();
    CBasePlayer* player = weapon ? weapon->GetOwnerPlayer() : nullptr;
    if (player && player->pev) {
        UTIL_MakeVectors(player->pev->v_angle);
        return pev->origin + gpGlobals->v_up * 2.0f;
    }
    return pev->origin + Vector(0.0f, 0.0f, 2.0f);
}

TYPEDESCRIPTION CGateOfBabylonBolt::m_SaveData[] =
{
    DEFINE_FIELD(CGateOfBabylonBolt, m_flExpireTime, FIELD_TIME),
};

TYPEDESCRIPTION CGateOfBabylonSpawner::m_SaveData[] =
{
    DEFINE_FIELD(CGateOfBabylonSpawner, m_hWeapon, FIELD_EHANDLE),
    DEFINE_FIELD(CGateOfBabylonSpawner, m_vecOffset, FIELD_VECTOR),
    DEFINE_FIELD(CGateOfBabylonSpawner, m_flNextBoltTime, FIELD_TIME),
    DEFINE_FIELD(CGateOfBabylonSpawner, m_flLastTimeAnim, FIELD_TIME),
    DEFINE_FIELD(CGateOfBabylonSpawner, m_iNumber, FIELD_INTEGER),
    DEFINE_FIELD(CGateOfBabylonSpawner, m_iMaxFrames, FIELD_INTEGER),
};

TYPEDESCRIPTION CGateOfBabylon::m_SaveData[] =
{
    DEFINE_FIELD(CGateOfBabylon, m_iSpawnerCount, FIELD_INTEGER),
    DEFINE_ARRAY(CGateOfBabylon, m_hSpawners, FIELD_EHANDLE, MAX_GATE_SPAWNERS),
};

LINK_ENTITY_TO_CLASS(gateofbabylon_bolt, CGateOfBabylonBolt);
LINK_ENTITY_TO_CLASS(gateofbabylon_spawner, CGateOfBabylonSpawner);
LINK_WEAPON_TO_CLASS(weapon_gateofbabylon, CGateOfBabylon);

CGateOfBabylonBolt* CGateOfBabylonBolt::Create(CBasePlayer* owner,
    const Vector& origin, const Vector& direction, float speed)
{
    if (!owner || !owner->pev)
        return nullptr;

    CGateOfBabylonBolt* bolt = GetClassPtr(static_cast<CGateOfBabylonBolt*>(nullptr));
    if (!bolt)
        return nullptr;

    bolt->pev->classname = MAKE_STRING("gateofbabylon_bolt");
    bolt->pev->owner = owner->edict();
    bolt->pev->origin = origin;
    bolt->pev->angles = UTIL_VecToAngles(-direction);
    bolt->pev->angles.z = RANDOM_FLOAT(0.0f, 360.0f);
    bolt->Spawn();
    bolt->pev->velocity = direction * speed;
    bolt->pev->speed = speed;
    bolt->pev->avelocity.z = 10.0f;
    bolt->CreateTrail();
    return bolt;
}

void CGateOfBabylonBolt::Spawn()
{
    Precache();
    pev->movetype = MOVETYPE_FLY;
    pev->solid = SOLID_BBOX;
    pev->gravity = 0.5f;
    pev->renderamt = 255.0f;
    pev->rendermode = kRenderTransColor;
    SET_MODEL(ENT(pev), "models/w_crowbar.mdl");
    UTIL_SetOrigin(pev, pev->origin);
    UTIL_SetSize(pev, g_vecZero, g_vecZero);
    SetTouch(&CGateOfBabylonBolt::BoltTouch);
    SetThink(&CGateOfBabylonBolt::BubbleThink);
    m_flExpireTime = gpGlobals->time + 20.0f;
    pev->nextthink = gpGlobals->time + 0.1f;
}

void CGateOfBabylonBolt::Precache()
{
    PRECACHE_MODEL("models/w_crowbar.mdl");
    PRECACHE_SOUND("weapons/xbow_hitbod1.wav");
    PRECACHE_SOUND("weapons/xbow_hitbod2.wav");
    PRECACHE_SOUND("weapons/xbow_fly1.wav");
    PRECACHE_SOUND("weapons/xbow_hit1.wav");
    PRECACHE_SOUND("weapons/xbow_hit2.wav");
    PRECACHE_SOUND("fvox/beep.wav");
    m_iTrail = PRECACHE_MODEL("sprites/lgtning.spr");
}

int CGateOfBabylonBolt::Save(CSave& save)
{
    if (!CBaseEntity::Save(save))
        return 0;
    return save.WriteFields("CGateOfBabylonBolt", this, m_SaveData, ARRAYSIZE(m_SaveData));
}

int CGateOfBabylonBolt::Restore(CRestore& restore)
{
    if (!CBaseEntity::Restore(restore))
        return 0;
    return restore.ReadFields("CGateOfBabylonBolt", this, m_SaveData, ARRAYSIZE(m_SaveData));
}

void CGateOfBabylonBolt::CreateTrail()
{
    MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
    WRITE_BYTE(TE_BEAMFOLLOW);
    WRITE_SHORT(entindex());
    WRITE_SHORT(m_iTrail);
    WRITE_BYTE(10);
    WRITE_BYTE(5);
    WRITE_BYTE(255);
    WRITE_BYTE(166);
    WRITE_BYTE(20);
    WRITE_BYTE(255);
    MESSAGE_END();
}

void CGateOfBabylonBolt::BubbleThink()
{
    if (gpGlobals->time >= m_flExpireTime)
    {
        SetTouch(nullptr);
        SetThink(&CGateOfBabylonBolt::RemoveThink);
        pev->nextthink = gpGlobals->time + 0.1f;
        return;
    }

    if (pev->waterlevel > 0)
        UTIL_BubbleTrail(pev->origin - pev->velocity * 0.1f, pev->origin, 1);

    pev->nextthink = gpGlobals->time + 0.1f;
}

void CGateOfBabylonBolt::RemoveThink()
{
    pev->renderamt -= 2.0f;
    if (pev->renderamt <= 0.0f)
    {
        UTIL_Remove(this);
        return;
    }
    pev->nextthink = gpGlobals->time + 0.1f;
}

void CGateOfBabylonBolt::BoltTouch(CBaseEntity* other)
{
    if (!other || !other->pev || FBitSet(pev->flags, FL_KILLME))
        return;

    if (other->edict() == pev->owner)
        return;

    if (FClassnameIs(other->pev, "gateofbabylon_bolt") &&
        other->pev->owner == pev->owner)
        return;

    SetTouch(nullptr);
    SetThink(nullptr);

    if (other->pev->takedamage != DAMAGE_NO)
    {
        entvars_t* ownerVars = pev->owner ? VARS(pev->owner) : pev;
        TraceResult trace = UTIL_GetGlobalTrace();
        const char* skillName = other->IsPlayer()
            ? "plr_xbow_bolt_client" : "plr_xbow_bolt_monster";
        DamageInfo damageInfo(GetSkillValue(skillName) / GATE_BOLT_DAMAGE_DIVISOR, DMG_BULLET);
        damageInfo.SetGibPolicy(GIB_ALWAYS);
        ClearMultiDamage();
        other->ApplyTraceAttack(pev, ownerVars, damageInfo, pev->velocity.Normalize(), &trace);
        ApplyMultiDamage(pev, ownerVars);
        pev->velocity = g_vecZero;
        pev->avelocity = g_vecZero;
        EMIT_SOUND_DYN(ENT(pev), CHAN_BODY,
            other->IsPlayer() ? "weapons/xbow_hitbod1.wav" : "weapons/xbow_hitbod2.wav",
            1.0f, ATTN_NORM, 0, RANDOM_LONG(98, 105));

        // In multiplayer, leave the stopped bolt as a valid Gravity Gun
        // target. In single-player the original weapon consumes it on impact.
        if (g_pGameRules && !g_pGameRules->IsMultiplayer())
        {
            pev->solid = SOLID_NOT;
            SetThink(&CGateOfBabylonBolt::RemoveThink);
            pev->nextthink = gpGlobals->time + 0.5f;
        }
        else
        {
            pev->solid = SOLID_BBOX;
            SetThink(nullptr);
            pev->nextthink = 0.0f;
        }
        return;
    }

    EMIT_SOUND_DYN(ENT(pev), CHAN_BODY, "weapons/xbow_hit1.wav",
        RANDOM_FLOAT(0.95f, 1.0f), ATTN_NORM, 0, RANDOM_LONG(98, 105));

    if (FClassnameIs(other->pev, "worldspawn"))
    {
        const Vector direction = pev->velocity.Normalize();
        UTIL_SetOrigin(pev, pev->origin - direction * RANDOM_FLOAT(10.0f, 15.0f));
        pev->angles = UTIL_VecToAngles(-direction);
        pev->solid = SOLID_NOT;
        pev->movetype = MOVETYPE_FLY;
        pev->velocity = g_vecZero;
        pev->avelocity.z = 0.0f;
        SetThink(&CGateOfBabylonBolt::RemoveThink);
        pev->nextthink = gpGlobals->time + 10.0f;
        if (UTIL_PointContents(pev->origin) != CONTENTS_WATER)
            UTIL_Sparks(pev->origin);
        return;
    }

    pev->solid = SOLID_NOT;
    pev->velocity = g_vecZero;
    SetThink(&CGateOfBabylonBolt::RemoveThink);
    pev->nextthink = gpGlobals->time + 0.5f;
    if (UTIL_PointContents(pev->origin) != CONTENTS_WATER)
        UTIL_Sparks(pev->origin);
}

float CGateOfBabylonBolt::TouchGravGun(CBaseEntity* attacker, int stage)
{
    if (!attacker || !attacker->pev)
        return 0.0f;

    // Stage 2 is the Gravity Gun's hold/attraction phase. Only stage 3
    // releases the bolt; the Gravity Gun applies the actual launch velocity
    // immediately after this callback returns its push speed.
    if (stage == 3)
    {
        UTIL_MakeVectors(attacker->pev->v_angle + attacker->pev->punchangle);
        const Vector direction = gpGlobals->v_forward;
        pev->owner = attacker->edict();
        pev->movetype = MOVETYPE_FLY;
        pev->solid = SOLID_BBOX;
        pev->renderamt = 255.0f;
        pev->speed = GATE_BOLT_AIR_SPEED;
        pev->angles = UTIL_VecToAngles(-direction);
        pev->avelocity.z = 10.0f;
        m_flExpireTime = gpGlobals->time + 60.0f;
        UTIL_SetSize(pev, g_vecZero, g_vecZero);
        SetTouch(&CGateOfBabylonBolt::BoltTouch);
        SetThink(&CGateOfBabylonBolt::BubbleThink);
        pev->nextthink = gpGlobals->time + 0.1f;
    }
    return 2000.0f;
}

CGateOfBabylonSpawner* CGateOfBabylonSpawner::Create(CGateOfBabylon* weapon, int number)
{
    if (!weapon || !weapon->GetOwnerPlayer())
        return nullptr;

    CGateOfBabylonSpawner* spawner =
        GetClassPtr(static_cast<CGateOfBabylonSpawner*>(nullptr));
    if (!spawner)
        return nullptr;

    spawner->pev->classname = MAKE_STRING("gateofbabylon_spawner");
    spawner->m_hWeapon = weapon;
    spawner->m_iNumber = number;

    int attempts = 0;
    do
    {
        spawner->m_vecOffset.x = RANDOM_FLOAT(18.0f, 52.0f) * (number & 1 ? 1.0f : -1.0f);
        spawner->m_vecOffset.y = RANDOM_FLOAT(20.0f, 64.0f);
    }
    while (weapon->IntersectsOtherSpawner(spawner) && ++attempts < 12);

    spawner->Spawn();
    spawner->SetThink(&CGateOfBabylonSpawner::FollowPlayerThink);
    spawner->pev->nextthink = gpGlobals->time + 0.01f;
    return spawner;
}

void CGateOfBabylonSpawner::Spawn()
{
    Precache();
    SET_MODEL(ENT(pev), "sprites/tele1.spr");
    m_iMaxFrames = MODEL_FRAMES(pev->modelindex) - 1;
    pev->movetype = MOVETYPE_NOCLIP;
    pev->solid = SOLID_NOT;
    pev->scale = RANDOM_FLOAT(0.25f, 0.4f);
    pev->rendermode = kRenderTransAdd;
    pev->renderamt = 255.0f;
    pev->framerate = 10.0f;
    pev->frame = 0.0f;
    m_flNextBoltTime = gpGlobals->time + RANDOM_FLOAT(0.5f, 1.0f);
    m_flLastTimeAnim = gpGlobals->time;
    UTIL_SetSize(pev, g_vecZero, g_vecZero);
    SetTouch(nullptr);
}

void CGateOfBabylonSpawner::Precache()
{
    PRECACHE_MODEL("sprites/tele1.spr");
}

int CGateOfBabylonSpawner::Save(CSave& save)
{
    if (!CBaseEntity::Save(save))
        return 0;
    return save.WriteFields("CGateOfBabylonSpawner", this, m_SaveData, ARRAYSIZE(m_SaveData));
}

int CGateOfBabylonSpawner::Restore(CRestore& restore)
{
    if (!CBaseEntity::Restore(restore))
        return 0;
    return restore.ReadFields("CGateOfBabylonSpawner", this, m_SaveData, ARRAYSIZE(m_SaveData));
}

void CGateOfBabylonSpawner::UpdatePosition()
{
    CGateOfBabylon* weapon = m_hWeapon.Entity<CGateOfBabylon>();
    CBasePlayer* player = weapon ? weapon->GetOwnerPlayer() : nullptr;
    if (!player || !player->pev)
        return;

    UTIL_MakeVectors(player->pev->angles);
    const Vector origin = player->pev->origin +
        gpGlobals->v_right * m_vecOffset.x +
        gpGlobals->v_up * m_vecOffset.y;
    UTIL_SetOrigin(pev, origin);

    Vector angles = player->pev->angles;
    angles.x = 0.0f;
    pev->angles = angles;
}

void CGateOfBabylonSpawner::Animate()
{
    if (m_iMaxFrames <= 0)
        return;

    pev->frame += pev->framerate * (gpGlobals->time - m_flLastTimeAnim);
    if (pev->frame > m_iMaxFrames)
        pev->frame = std::fmod(pev->frame, static_cast<float>(m_iMaxFrames));
    m_flLastTimeAnim = gpGlobals->time;
}

static float GateAimDistanceSquared(const Vector& a, const Vector& b)
{
    const Vector delta = a - b;
    return delta.x * delta.x + delta.y * delta.y + delta.z * delta.z;
}

static CGateOfBabylonSpawner* FindBotAimSpawner(CBasePlayer* player)
{
    if (!player || !player->pev)
        return nullptr;

    const Vector eye = player->GetGunPosition();
    CGateOfBabylonSpawner* best = nullptr;
    float bestDistance = 1.0e30f;
    CBaseEntity* entity = nullptr;
    while ((entity = UTIL_FindEntityByClassname(entity, "gateofbabylon_spawner")) != nullptr)
    {
        CGateOfBabylonSpawner* spawner =
            (CGateOfBabylonSpawner*)CBaseEntity::Instance(entity->pev);
        if (!spawner || !spawner->IsOwnedBy(player) || !spawner->pev ||
            FBitSet(spawner->pev->effects, EF_NODRAW))
            continue;

        const float distance = GateAimDistanceSquared(spawner->GetLaunchOrigin(), eye);
        if (distance < bestDistance)
        {
            bestDistance = distance;
            best = spawner;
        }
    }
    return best;
}

bool CGateOfBabylonSpawner::FindAimPoint(Vector& direction)
{
    CGateOfBabylon* weapon = m_hWeapon.Entity<CGateOfBabylon>();
    CBasePlayer* player = weapon ? weapon->GetOwnerPlayer() : nullptr;
    if (!player || !player->pev)
        return false;

    UTIL_MakeVectors(player->pev->v_angle);
    const Vector gunPosition = player->GetGunPosition();
    const Vector source = pev->origin + gpGlobals->v_up * 2.0f;
    const Vector end = gunPosition + gpGlobals->v_forward * 8192.0f;
    TraceResult trace;
    // Trace from the portal, not the player's eyes: a wall between a portal
    // and the aimed-at point must block that portal's shot.
    UTIL_TraceLine(source, end, dont_ignore_monsters, ignore_glass,
        player->edict(), &trace);

    if (trace.fStartSolid || trace.flFraction >= 1.0f)
        return false;

    direction = (trace.vecEndPos - source).Normalize();
    // Super bots use the exact portal-to-trace direction calculated by the
    // server-side aiming helper. Keep the original randomized spread for
    // human players.
    if (!(player->pev->flags & FL_FAKECLIENT))
    {
        direction += gpGlobals->v_right * RANDOM_FLOAT(0.0f, 0.02f);
        direction -= gpGlobals->v_up * RANDOM_FLOAT(0.0f, 0.02f);
        direction = direction.Normalize();
    }
    return true;
}

bool CGateOfBabylonSpawner::FireBolt(bool ignoreCooldown)
{
    if (!ignoreCooldown && gpGlobals->time < m_flNextBoltTime)
        return false;

    CGateOfBabylon* weapon = m_hWeapon.Entity<CGateOfBabylon>();
    CBasePlayer* player = weapon ? weapon->GetOwnerPlayer() : nullptr;
    if (!player || !player->pev || !weapon->IsActiveForPlayer())
        return false;

    m_flNextBoltTime = gpGlobals->time + RANDOM_FLOAT(0.5f, 1.0f);

    Vector direction;
    if (!FindAimPoint(direction))
        return false;

    const Vector source = pev->origin + Vector(0.0f, 0.0f, 2.0f);
    const bool underwater = player->pev->waterlevel == 3;
    const float speed = underwater ? GATE_BOLT_WATER_SPEED : GATE_BOLT_AIR_SPEED;
    return CGateOfBabylonBolt::Create(player, source, direction, speed) != nullptr;
}

void CGateOfBabylonSpawner::FollowPlayerThink()
{
    pev->nextthink = gpGlobals->time + 0.01f;

    CGateOfBabylon* weapon = m_hWeapon.Entity<CGateOfBabylon>();
    CBasePlayer* player = weapon ? weapon->GetOwnerPlayer() : nullptr;
    if (!weapon || !player || !player->pev || player->pev->deadflag != DEAD_NO ||
        FBitSet(weapon->pev->flags, FL_KILLME))
    {
        UTIL_Remove(this);
        return;
    }

    if (!weapon->IsActiveForPlayer())
    {
        pev->effects |= EF_NODRAW;
        return;
    }

    pev->effects &= ~EF_NODRAW;
    UpdatePosition();
    Animate();
    // Portals are passive until the player explicitly presses primary fire.
}

void CGateOfBabylon::Spawn()
{
    pev->classname = MAKE_STRING("weapon_gateofbabylon");
    for (int i = 0; i < MAX_GATE_SPAWNERS; ++i)
        m_hSpawners[i] = nullptr;
    m_iSpawnerCount = 0;
    m_iPendingSpawnerCount = 0;
    CConfigurableWeapon::Spawn();
}

void CGateOfBabylon::PrecacheDefaultModelSounds()
{
    PRECACHE_MODEL("models/w_crowbar.mdl");
    PRECACHE_MODEL("models/v_crowbar.mdl");
    PRECACHE_MODEL("models/p_crowbar.mdl");
    PRECACHE_SOUND("weapons/xbow_fire1.wav");
    PRECACHE_SOUND("weapons/xbow_reload1.wav");
    PRECACHE_GENERIC("sprites/weapon_gateofbabylon.txt");
    UTIL_PrecacheOther("gateofbabylon_bolt");
    UTIL_PrecacheOther("gateofbabylon_spawner");
}

bool CGateOfBabylon::GetItemInfo(ItemInfo* info)
{
    if (!info)
        return false;
    info->iSlot = 0;
    info->iPosition = 3;
    return true;
}

WeaponParameters CGateOfBabylon::GetDefaultParameters() const
{
    WeaponParameters params;
    params.maxClip = WEAPON_NOCLIP;
    params.viewModel = "models/v_crowbar.mdl";
    params.playerModel = "models/p_crowbar.mdl";
    params.worldModel = "models/w_crowbar.mdl";
    params.playerAnimExt = "crowbar";
    params.priority = 5;
    params.deploy.animIndex = GATE_DRAW;
    params.holster.animIndex = GATE_HOLSTER;
    params.idleAnims.main = WeaponParameters::IdleAnimArray{
        WeaponParameters::IdleAnim{GATE_IDLE, 1.0f, 1.0f}
    };
    params.secondaryFireType = SecondaryFireType::ALTERNATIVE_FIRE;
    return params;
}

bool CGateOfBabylon::AddToPlayer(CBasePlayer* player)
{
    return AddToPlayerDefault(player);
}

bool CGateOfBabylon::Deploy()
{
    const bool deployed = CConfigurableWeapon::Deploy();
    if (deployed)
        EnsureRestoredSpawners();
    return deployed;
}

void CGateOfBabylon::Holster()
{
    CConfigurableWeapon::Holster();
}

bool CGateOfBabylon::IsActiveForPlayer() const
{
    return m_pPlayer && m_pPlayer->pev && m_pPlayer->m_pActiveItem &&
        m_pPlayer->m_pActiveItem->WeaponId() == WEAPON_GATEOFBABYLON &&
        m_pPlayer->pev->deadflag == DEAD_NO;
}

void CGateOfBabylon::CompactSpawnerList()
{
    // Rebuild the count from every tracked slot instead of trusting the old
    // count. EHANDLEs can remain non-null while an entity is pending removal,
    // so explicitly discard dead/removed portals before deciding capacity.
    int writeIndex = 0;
    for (int readIndex = 0; readIndex < MAX_GATE_SPAWNERS; ++readIndex)
    {
        CGateOfBabylonSpawner* spawner =
            m_hSpawners[readIndex].Entity<CGateOfBabylonSpawner>();
        if (!spawner || FBitSet(spawner->pev->flags, FL_KILLME) ||
            spawner->m_hWeapon.Entity<CGateOfBabylon>() != this)
            continue;

        if (writeIndex != readIndex)
            m_hSpawners[writeIndex] = spawner;
        ++writeIndex;
    }
    for (int i = writeIndex; i < MAX_GATE_SPAWNERS; ++i)
        m_hSpawners[i] = nullptr;
    m_iSpawnerCount = writeIndex;
}

void CGateOfBabylon::RemoveAllSpawners()
{
    for (int i = 0; i < MAX_GATE_SPAWNERS; ++i)
    {
        CBaseEntity* spawner = m_hSpawners[i];
        if (spawner && !FBitSet(spawner->pev->flags, FL_KILLME))
            UTIL_Remove(spawner);
        m_hSpawners[i] = nullptr;
    }
    m_iSpawnerCount = 0;
}

bool CGateOfBabylon::AddSpawner()
{
    CompactSpawnerList();
    // Seven is the simultaneous portal capacity. Consumed portals free slots
    // that can be filled again without any lifetime creation limit.
    if (m_iSpawnerCount >= MAX_GATE_SPAWNERS || !m_pPlayer)
        return false;

    CGateOfBabylonSpawner* spawner =
        CGateOfBabylonSpawner::Create(this, m_iSpawnerCount);
    if (!spawner)
        return false;

    m_hSpawners[m_iSpawnerCount++] = spawner;
    return true;
}

void CGateOfBabylon::EnsureRestoredSpawners()
{
    if (!m_pPlayer || m_iPendingSpawnerCount <= 0)
        return;

    while (m_iPendingSpawnerCount > 0 && m_iSpawnerCount < MAX_GATE_SPAWNERS)
    {
        if (!AddSpawner())
            return;
        --m_iPendingSpawnerCount;
    }
}

bool CGateOfBabylon::IntersectsOtherSpawner(const CGateOfBabylonSpawner* spawner)
{
    if (!spawner)
        return false;

    for (int i = 0; i < m_iSpawnerCount; ++i)
    {
        const CGateOfBabylonSpawner* other =
            m_hSpawners[i].Entity<CGateOfBabylonSpawner>();
        if (!other || other == spawner)
            continue;

        if (std::fabs(spawner->m_vecOffset.x - other->m_vecOffset.x) < 16.0f)
            return true;
        if (std::fabs(spawner->m_vecOffset.y - other->m_vecOffset.y) < 16.0f)
            return true;
    }
    return false;
}

void CGateOfBabylon::PrimaryAttack()
{
    EnsureRestoredSpawners();
    CompactSpawnerList();
    bool fired = false;

    if (m_iSpawnerCount > 0)
    {
        int start = RANDOM_LONG(0, m_iSpawnerCount - 1);
        const bool botOwner = m_pPlayer && (m_pPlayer->pev->flags & FL_FAKECLIENT);
        // Bots fire only from the exact portal used by their muzzle-aim solver.
        // Do not silently fall back to a different portal if that shot is blocked.
        if (botOwner)
        {
            CGateOfBabylonSpawner* aimSpawner = FindBotAimSpawner(m_pPlayer);
            start = -1;
            for (int i = 0; i < m_iSpawnerCount; ++i)
            {
                if (m_hSpawners[i].Entity<CGateOfBabylonSpawner>() == aimSpawner)
                {
                    start = i;
                    break;
                }
            }
        }
        const int attempts = botOwner ? (start >= 0 ? 1 : 0) : m_iSpawnerCount;
        for (int attempt = 0; attempt < attempts; ++attempt)
        {
            const int index = botOwner ? start : (start + attempt) % m_iSpawnerCount;
            CGateOfBabylonSpawner* spawner =
                m_hSpawners[index].Entity<CGateOfBabylonSpawner>();
            if (spawner && spawner->FireBolt(true))
            {
                // A portal is a one-shot launcher: consume only the portal
                // that successfully emitted this crowbar.
                UTIL_Remove(spawner);
                m_hSpawners[index] = nullptr;
                CompactSpawnerList();
                fired = true;
                break;
            }
        }
    }

    if (fired)
    {
        SendWeaponAnim(RANDOM_LONG(GATE_ATTACK1_HIT, GATE_ATTACK3_HIT));
        if (m_pPlayer)
            m_pPlayer->SetAnimation(PLAYER_ATTACK1);
    }
    else
    {
        PlayEmptySound(false);
    }

    m_flNextPrimaryAttack = gpGlobals->time + 0.1f;
    m_flNextSecondaryAttack = gpGlobals->time + 0.25f;
    m_flTimeWeaponIdle = gpGlobals->time + 1.0f;
}

void CGateOfBabylon::SecondaryAttack()
{
    EnsureRestoredSpawners();
    CompactSpawnerList();
    // Add portals until the seven simultaneous slots are full. Empty slots
    // left by previously fired portals can always be replenished.
    if (m_iSpawnerCount < MAX_GATE_SPAWNERS)
        AddSpawner();

    m_flNextPrimaryAttack = gpGlobals->time + 0.1f;
    m_flNextSecondaryAttack = gpGlobals->time + 1.0f;
    m_flTimeWeaponIdle = gpGlobals->time + 1.0f;
}

void CGateOfBabylon::WeaponIdle()
{
    ResetEmptySound();
    if (m_flTimeWeaponIdle > gpGlobals->time)
        return;
    SendWeaponAnim(GATE_IDLE);
    m_flTimeWeaponIdle = gpGlobals->time + 10.0f;
}

int CGateOfBabylon::Save(CSave& save)
{
    if (!CConfigurableWeapon::Save(save))
        return 0;
    return save.WriteFields("CGateOfBabylon", this, m_SaveData, ARRAYSIZE(m_SaveData));
}

int CGateOfBabylon::Restore(CRestore& restore)
{
    if (!CConfigurableWeapon::Restore(restore))
        return 0;
    const int result = restore.ReadFields("CGateOfBabylon", this, m_SaveData, ARRAYSIZE(m_SaveData));
    if (!result)
        return 0;
    if (m_iSpawnerCount < 0)
        m_iSpawnerCount = 0;
    if (m_iSpawnerCount > MAX_GATE_SPAWNERS)
        m_iSpawnerCount = MAX_GATE_SPAWNERS;
    // W_Precache runs before transition entities are restored. Do the actual
    // portal cleanup here, then lazily recreate the same number on Deploy or
    // the first attack after the player/weapon references are fully restored.
    ResetAfterMapTransition();
    return result;
}
} // namespace

int GunmodGateOfBabylon_GetBotSpawnerCount(CBasePlayer* player)
{
    if (!player)
        return 0;
    for (int i = 0; i < MAX_WEAPONS; ++i)
    {
        CBasePlayerWeapon* weapon = player->m_rgpPlayerWeapons[i];
        if (weapon && FClassnameIs(weapon->pev, "weapon_gateofbabylon"))
            return static_cast<CGateOfBabylon*>(weapon)->GetSpawnerCountForBot();
    }
    return 0;
}

bool GunmodGateOfBabylon_GetBotAimAngles(CBasePlayer* player,
    const Vector& target, Vector& angles)
{
    CGateOfBabylonSpawner* spawner = FindBotAimSpawner(player);
    if (!spawner || !spawner->pev)
        return false;

    // FindAimPoint traces from the portal muzzle to a point exactly 8192
    // units along the player's view ray. Make that endpoint collinear with
    // the portal-to-target vector; simply aiming the crosshair at the target
    // would produce a different projectile direction because the muzzle is
    // offset from the player's eyes.
    const Vector source = spawner->GetLaunchOrigin();
    const Vector gunPosition = player->GetGunPosition();
    const Vector portalDirection = (target - source).Normalize();
    if (portalDirection.Length() < 0.001f)
        return false;

    const Vector offset = target - gunPosition;
    const float projection = offset.x * portalDirection.x +
        offset.y * portalDirection.y + offset.z * portalDirection.z;
    const float offsetLengthSquared = offset.x * offset.x +
        offset.y * offset.y + offset.z * offset.z;
    const float discriminant = projection * projection +
        8192.0f * 8192.0f - offsetLengthSquared;
    if (discriminant < 0.0f)
        return false;

    const float distanceBeyondTarget = -projection + std::sqrt(discriminant);
    const Vector traceEndpoint = target + portalDirection * distanceBeyondTarget;
    const Vector viewDirection = (traceEndpoint - gunPosition).Normalize();
    if (viewDirection.Length() < 0.001f)
        return false;

    g_engfuncs.pfnVecToAngles(&viewDirection.x, &angles.x);
    angles.x = -angles.x;
    angles.z = 0.0f;
    return true;
}

void GunmodGateOfBabylon_OnMapTransition()
{
    if (!gpGlobals)
        return;

    for (int index = 1; index < gpGlobals->maxEntities; ++index)
    {
        edict_t* edict = g_engfuncs.pfnPEntityOfEntIndex(index);
        if (!edict || edict->free || !edict->v.classname ||
            strcmp(STRING(edict->v.classname), "weapon_gateofbabylon") != 0)
            continue;

        CBaseEntity* entity = CBaseEntity::Instance(edict);
        if (entity)
            static_cast<CGateOfBabylon*>(entity)->ResetAfterMapTransition();
    }
}

float GunmodGateBoltTouchGravGun(CBaseEntity* target, CBaseEntity* attacker, int stage)
{
    if (!target || !target->pev || !FClassnameIs(target->pev, "gateofbabylon_bolt"))
        return 0.0f;
    return static_cast<CGateOfBabylonBolt*>(target)->TouchGravGun(attacker, stage);
}


void GunmodGateOfBabylon_OnPlayerRestore(CBasePlayer* player)
{
    if (!player)
        return;
    for (int i = 0; i < MAX_WEAPONS; ++i)
    {
        CBasePlayerWeapon* weapon = player->m_rgpPlayerWeapons[i];
        if (weapon && FClassnameIs(weapon->pev, "weapon_gateofbabylon"))
        {
            static_cast<CGateOfBabylon*>(weapon)->OnPlayerRestore(player);
            return;
        }
    }
}
