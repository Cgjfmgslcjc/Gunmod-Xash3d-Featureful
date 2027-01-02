// Grid-aligned, server-authoritative build blocks.
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "weapons.h"
#include "player.h"
#include "gunmod_weapon_ids.h"

#include <cmath>

namespace
{
constexpr float BUILDBLOCK_SIZE = 38.0f;
constexpr float BUILDBLOCK_HALF = BUILDBLOCK_SIZE * 0.5f;
constexpr float BUILDBLOCK_REACH = 160.0f;
constexpr int BUILDBLOCK_MAX_PER_MAP = 96;

// Existing Gunmod/Xash error cube: a real 3D StudioMDL model with fixed
// world-space faces, unlike a camera-facing sprite. Replace this asset later
// with the final build-block model/texture.
constexpr const char* BUILDBLOCK_MODEL = "models/xash/error.mdl";
constexpr float BUILDBLOCK_MODEL_SCALE = 1.1875f; // 32-unit model -> 38-unit block.

int g_buildBlockCount = 0;

float SnapGrid(float value)
{
    return std::floor(value / BUILDBLOCK_SIZE + 0.5f) * BUILDBLOCK_SIZE;
}

class CBuildBlock final : public CBaseEntity
{
public:
    void Precache() override
    {
        PRECACHE_MODEL(BUILDBLOCK_MODEL);
    }

    void Spawn() override
    {
        Precache();
        SET_MODEL(ENT(pev), BUILDBLOCK_MODEL);
        pev->movetype = MOVETYPE_NONE;
        pev->solid = SOLID_BBOX;
        pev->scale = BUILDBLOCK_MODEL_SCALE;
        UTIL_SetSize(pev, Vector(-BUILDBLOCK_HALF, -BUILDBLOCK_HALF, -BUILDBLOCK_HALF),
            Vector(BUILDBLOCK_HALF, BUILDBLOCK_HALF, BUILDBLOCK_HALF));
        UTIL_SetOrigin(pev, pev->origin);
        ++g_buildBlockCount;
    }

    int ObjectCaps() override { return FCAP_DONT_SAVE; }

    void UpdateOnRemove() override
    {
        if (g_buildBlockCount > 0)
            --g_buildBlockCount;
        CBaseEntity::UpdateOnRemove();
    }
};

LINK_ENTITY_TO_CLASS(buildblock, CBuildBlock);

class CBuildBlockWeapon final : public CConfigurableWeapon
{
public:
    int WeaponId() const override { return WEAPON_BUILDBLOCK; }
    bool IsEnabledInMod() override { return true; }
    bool UseDecrement() override { return false; }
    bool GetItemInfo(ItemInfo* info) override
    {
        if (!info) return false;
        info->iSlot = 5;
        info->iPosition = 6;
        return true;
    }
    WeaponParameters GetDefaultParameters() const override
    {
        WeaponParameters params;
        params.maxClip = WEAPON_NOCLIP;
        params.viewModel = "models/v_gauss.mdl";
        params.playerModel = "models/p_gauss.mdl";
        params.worldModel = "models/w_gauss.mdl";
        params.playerAnimExt = "gauss";
        params.priority = 45;
        params.secondaryFireType = SecondaryFireType::ALTERNATIVE_FIRE;
        return params;
    }
    void PrecacheDefaultModelSounds() override
    {
        PRECACHE_GENERIC("sprites/weapon_buildblock.txt");
        PRECACHE_MODEL(BUILDBLOCK_MODEL);
    }
    void PrimaryAttack() override
    {
        if (!m_pPlayer || g_buildBlockCount >= BUILDBLOCK_MAX_PER_MAP)
        {
            m_flNextPrimaryAttack = gpGlobals->time + 0.25f;
            return;
        }
        UTIL_MakeVectors(m_pPlayer->pev->v_angle + m_pPlayer->pev->punchangle);
        const Vector start = m_pPlayer->GetGunPosition();
        TraceResult trace;
        UTIL_TraceLine(start, start + gpGlobals->v_forward * BUILDBLOCK_REACH,
            dont_ignore_monsters, m_pPlayer->edict(), &trace);
        if (trace.flFraction >= 1.0f || trace.fAllSolid || trace.fStartSolid)
        {
            m_flNextPrimaryAttack = gpGlobals->time + 0.2f;
            return;
        }

        const Vector normal = trace.vecPlaneNormal;
        Vector target = trace.vecEndPos + normal * (BUILDBLOCK_HALF + 0.5f);
        target.x = SnapGrid(target.x);
        target.y = SnapGrid(target.y);
        target.z = SnapGrid(target.z);

        CBuildBlock* block = GetClassPtr(static_cast<CBuildBlock*>(nullptr));
        if (block)
        {
            block->pev->classname = MAKE_STRING("buildblock");
            block->pev->origin = target;
            block->Spawn();
        }
        m_pPlayer->SetAnimation(PLAYER_ATTACK1);
        m_flNextPrimaryAttack = gpGlobals->time + 0.25f;
        m_flNextSecondaryAttack = gpGlobals->time + 0.25f;
    }
    void SecondaryAttack() override
    {
        if (!m_pPlayer)
            return;
        UTIL_MakeVectors(m_pPlayer->pev->v_angle + m_pPlayer->pev->punchangle);
        const Vector start = m_pPlayer->GetGunPosition();
        TraceResult trace;
        UTIL_TraceLine(start, start + gpGlobals->v_forward * BUILDBLOCK_REACH,
            dont_ignore_monsters, m_pPlayer->edict(), &trace);
        if (trace.pHit && !FNullEnt(trace.pHit) &&
            FClassnameIs(&trace.pHit->v, "buildblock"))
        {
            CBaseEntity* block = CBaseEntity::Instance(trace.pHit);
            if (block)
                UTIL_Remove(block);
        }
        m_flNextPrimaryAttack = gpGlobals->time + 0.25f;
        m_flNextSecondaryAttack = gpGlobals->time + 0.25f;
    }
};

LINK_WEAPON_TO_CLASS(weapon_buildblock, CBuildBlockWeapon);
} // namespace
