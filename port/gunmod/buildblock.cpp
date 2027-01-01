// Grid-aligned, server-authoritative build blocks.
// The deliberately unresolved sprite path is a replaceable visual placeholder.
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "weapons.h"
#include "player.h"
#include "gunmod_weapon_ids.h"

#include <cmath>
#include <cstring>

namespace
{
constexpr float BUILDBLOCK_SIZE = 38.0f;
constexpr float BUILDBLOCK_HALF = BUILDBLOCK_SIZE * 0.5f;
constexpr float BUILDBLOCK_REACH = 160.0f;
constexpr int BUILDBLOCK_MAX_PER_MAP = 96;
constexpr const char* BUILDBLOCK_SPRITE = "sprites/laserbeam.spr";
int g_buildBlockCount = 0;

float SnapGrid(float value)
{
    return std::floor(value / BUILDBLOCK_SIZE + 0.5f) * BUILDBLOCK_SIZE;
}

class CBuildBlockFace final : public CBaseEntity
{
public:
    void Spawn() override
    {
        Precache();
        SET_MODEL(ENT(pev), BUILDBLOCK_SPRITE);
        pev->movetype = MOVETYPE_NONE;
        pev->solid = SOLID_NOT;
        pev->rendermode = kRenderTransColor;
        pev->renderamt = 255.0f;
        pev->scale = 2.375f; // Placeholder sprite is expected to be 16x16.
        UTIL_SetSize(pev, Vector(0, 0, 0), Vector(0, 0, 0));
    }

    void Precache() override
    {
        PRECACHE_MODEL(BUILDBLOCK_SPRITE);
    }
};

LINK_ENTITY_TO_CLASS(buildblock_face, CBuildBlockFace);

class CBuildBlock final : public CBaseEntity
{
public:
    void Spawn() override
    {
        pev->movetype = MOVETYPE_NONE;
        pev->solid = SOLID_BBOX;
        pev->rendermode = kRenderTransAlpha;
        pev->renderamt = 0.0f;
        pev->effects |= EF_NODRAW;
        UTIL_SetSize(pev, Vector(-BUILDBLOCK_HALF, -BUILDBLOCK_HALF, -BUILDBLOCK_HALF),
            Vector(BUILDBLOCK_HALF, BUILDBLOCK_HALF, BUILDBLOCK_HALF));
        UTIL_SetOrigin(pev, pev->origin);
        CreateFaces();
        ++g_buildBlockCount;
    }

    int ObjectCaps() override { return FCAP_DONT_SAVE; }

    void UpdateOnRemove() override
    {
        for (int i = 0; i < 6; ++i)
        {
            CBaseEntity* face = m_hFaces[i].GetEntity();
            if (face)
                UTIL_Remove(face);
            m_hFaces[i] = nullptr;
        }
        if (g_buildBlockCount > 0)
            --g_buildBlockCount;
        CBaseEntity::UpdateOnRemove();
    }

private:
    void CreateFaces()
    {
        // Each face is a separately oriented sprite plane. The placeholder
        // sprite is intentionally replaceable without changing entity code.
        static const Vector offsets[6] = {
            Vector(BUILDBLOCK_HALF, 0, 0), Vector(-BUILDBLOCK_HALF, 0, 0),
            Vector(0, BUILDBLOCK_HALF, 0), Vector(0, -BUILDBLOCK_HALF, 0),
            Vector(0, 0, BUILDBLOCK_HALF), Vector(0, 0, -BUILDBLOCK_HALF)
        };
        static const Vector angles[6] = {
            Vector(0, 90, 0), Vector(0, -90, 0),
            Vector(-90, 0, 0), Vector(90, 0, 0),
            Vector(0, 0, 0), Vector(180, 0, 0)
        };
        for (int i = 0; i < 6; ++i)
        {
            CBuildBlockFace* face = GetClassPtr(static_cast<CBuildBlockFace*>(nullptr));
            if (!face)
                continue;
            face->pev->classname = MAKE_STRING("buildblock_face");
            face->pev->origin = pev->origin + offsets[i];
            face->pev->angles = angles[i];
            face->pev->rendercolor = (i & 1) ? Vector(48, 0, 80) : Vector(190, 0, 255);
            face->Spawn();
            m_hFaces[i] = face;
        }
    }

    EHANDLE m_hFaces[6];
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
        PRECACHE_MODEL(BUILDBLOCK_SPRITE);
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

        Vector normal = trace.vecPlaneNormal;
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
        TraceResult trace;
        UTIL_TraceLine(m_pPlayer->GetGunPosition(),
            m_pPlayer->GetGunPosition() + gpGlobals->v_forward * BUILDBLOCK_REACH,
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
