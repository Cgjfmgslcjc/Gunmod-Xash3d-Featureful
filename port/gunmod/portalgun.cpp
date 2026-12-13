// Server-authoritative Portal Gun implementation for the Gunmod extension.
// Portals are map-local entities. The weapon owns one blue and one orange portal.
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "weapons.h"
#include "player.h"
#include "gunmod_weapon_ids.h"

#include <cmath>

namespace
{
constexpr float PORTAL_PROJECTILE_SPEED = 1200.0f;
constexpr float PORTAL_HALF_WIDTH = 32.0f;
constexpr float PORTAL_HALF_HEIGHT = 48.0f;
constexpr float PORTAL_EXIT_OFFSET = 40.0f;
constexpr float PORTAL_THINK_INTERVAL = 0.01f;
constexpr int PORTAL_MAX_CLIENTS = 32;

float Dot(const Vector& a, const Vector& b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

Vector Normalize(const Vector& v)
{
    const float length = std::sqrt(Dot(v, v));
    return length > 0.0001f ? v / length : Vector(0, 0, 1);
}

Vector Cross(const Vector& a, const Vector& b)
{
    return Vector(a.y * b.z - a.z * b.y,
                  a.z * b.x - a.x * b.z,
                  a.x * b.y - a.y * b.x);
}

void BuildPortalBasis(const Vector& normal, Vector& right, Vector& up)
{
    const Vector worldUp(0, 0, 1);
    right = Cross(worldUp, normal);
    if (Dot(right, right) < 0.01f)
        right = Cross(Vector(1, 0, 0), normal);
    right = Normalize(right);
    up = Normalize(Cross(normal, right));
}

class CPortalGun;
class CPortalSurface;

class CPortalSurface final : public CBaseEntity
{
public:
    static CPortalSurface* Create(CPortalGun* weapon, CBasePlayer* owner,
        const Vector& origin, const Vector& normal, int color);

    void Spawn() override;
    void Precache() override;
    int ObjectCaps() override { return FCAP_DONT_SAVE; }
    void EXPORT PortalThink();
    void EXPORT ProjectileTouch(CBaseEntity* other);

    void SetPartner(CPortalSurface* partner) { m_hPartner = partner; }
    bool IsPlaced() const { return m_bPlaced; }

private:
    bool TryTeleport(CBasePlayer* player, int clientIndex, float currentDistance);
    void PlaceOnSurface(const TraceResult& trace);
    EHANDLE m_hWeapon;
    EHANDLE m_hPartner;
    Vector m_vecNormal;
    Vector m_vecRight;
    Vector m_vecUp;
    float m_flPreviousDistance[PORTAL_MAX_CLIENTS + 1]{};
    float m_flTeleportCooldown[PORTAL_MAX_CLIENTS + 1]{};
    bool m_bInitialized[PORTAL_MAX_CLIENTS + 1]{};
    int m_iColor{0}; // 0 = blue, 1 = orange
    bool m_bPlaced{false};
    float m_flExpireTime{0.0f};
    friend class CPortalGun;
};

class CPortalGun final : public CConfigurableWeapon
{
public:
    int WeaponId() const override { return WEAPON_PORTALGUN; }
    bool IsEnabledInMod() override { return true; }
    bool UseDecrement() override { return false; }
    bool GetItemInfo(ItemInfo* info) override;
    WeaponParameters GetDefaultParameters() const override;
    void PrecacheDefaultModelSounds() override;
    void PrimaryAttack() override;
    void SecondaryAttack() override;
    void WeaponIdle() override;
    int Save(CSave& save) override;
    int Restore(CRestore& restore) override;
    int ObjectCaps() override { return FCAP_ACROSS_TRANSITION; }

    void ReplacePortal(int color, CPortalSurface* portal);
    CPortalSurface* GetPortal(int color) const
    {
        return color == 0 ? static_cast<CPortalSurface*>(m_hBluePortal.GetEntity())
                          : static_cast<CPortalSurface*>(m_hOrangePortal.GetEntity());
    }
    void RemovePortal(int color);

private:
    void FirePortal(int color);
    EHANDLE m_hBluePortal;
    EHANDLE m_hOrangePortal;
    static TYPEDESCRIPTION m_SaveData[];
};

TYPEDESCRIPTION CPortalGun::m_SaveData[] =
{
    DEFINE_FIELD(CPortalGun, m_hBluePortal, FIELD_EHANDLE),
    DEFINE_FIELD(CPortalGun, m_hOrangePortal, FIELD_EHANDLE),
};

LINK_ENTITY_TO_CLASS(portal_surface, CPortalSurface);
LINK_WEAPON_TO_CLASS(weapon_portalgun, CPortalGun);

CPortalSurface* CPortalSurface::Create(CPortalGun* weapon, CBasePlayer* owner,
    const Vector& origin, const Vector& normal, int color)
{
    if (!weapon || !owner)
        return nullptr;

    CPortalSurface* portal = GetClassPtr(static_cast<CPortalSurface*>(nullptr));
    if (!portal)
        return nullptr;

    portal->pev->classname = MAKE_STRING("portal_surface");
    portal->pev->owner = owner->edict();
    portal->m_hWeapon = weapon;
    portal->m_iColor = color;
    portal->pev->origin = origin;
    portal->m_vecNormal = Normalize(normal);
    BuildPortalBasis(portal->m_vecNormal, portal->m_vecRight, portal->m_vecUp);
    portal->Spawn();
    portal->m_bPlaced = true;

    CPortalSurface* partner = weapon->GetPortal(1 - color);
    if (partner && partner->IsPlaced())
    {
        portal->SetPartner(partner);
        partner->SetPartner(portal);
    }
    return portal;
}

void CPortalSurface::Precache()
{
    PRECACHE_MODEL("sprites/tele1.spr");
    PRECACHE_SOUND("weapons/xbow_hit1.wav");
}

void CPortalSurface::Spawn()
{
    Precache();
    SET_MODEL(ENT(pev), "sprites/tele1.spr");
    pev->movetype = MOVETYPE_NONE;
    pev->solid = SOLID_NOT;
    pev->rendermode = kRenderTransAdd;
    pev->renderamt = 255.0f;
    pev->rendercolor = m_iColor == 0 ? Vector(55, 145, 255) : Vector(255, 135, 35);
    pev->scale = 0.65f;
    pev->framerate = 10.0f;
    pev->frame = 0.0f;
    m_flExpireTime = gpGlobals->time + 8.0f;
    pev->angles = UTIL_VecToAngles(m_vecNormal);
    pev->avelocity = Vector(0, 0, 0);
    UTIL_SetOrigin(pev, pev->origin);
    UTIL_SetSize(pev, Vector(-2, -2, -2), Vector(2, 2, 2));
    SetThink(&CPortalSurface::PortalThink);
    pev->nextthink = gpGlobals->time + PORTAL_THINK_INTERVAL;
}

void CPortalSurface::PlaceOnSurface(const TraceResult& trace)
{
    m_vecNormal = Normalize(trace.vecPlaneNormal);
    BuildPortalBasis(m_vecNormal, m_vecRight, m_vecUp);
    pev->origin = trace.vecEndPos + m_vecNormal * 1.5f;
    pev->angles = UTIL_VecToAngles(m_vecNormal);
    pev->movetype = MOVETYPE_NONE;
    pev->solid = SOLID_NOT;
    pev->velocity = g_vecZero;
    pev->avelocity = g_vecZero;
    UTIL_SetOrigin(pev, pev->origin);
    m_bPlaced = true;

    CPortalGun* weapon = static_cast<CPortalGun*>(m_hWeapon.GetEntity());
    CPortalSurface* partner = weapon ? weapon->GetPortal(1 - m_iColor) : nullptr;
    if (partner && partner != this && partner->IsPlaced())
    {
        SetPartner(partner);
        partner->SetPartner(this);
    }
    EMIT_SOUND_DYN(ENT(pev), CHAN_ITEM, "weapons/xbow_hit1.wav",
        0.7f, ATTN_NORM, 0, PITCH_NORM);
    SetThink(&CPortalSurface::PortalThink);
    pev->nextthink = gpGlobals->time + PORTAL_THINK_INTERVAL;
}

void CPortalSurface::ProjectileTouch(CBaseEntity* other)
{
    if (m_bPlaced || !other || !other->pev)
        return;
    if (other->IsPlayer() || other->MyMonsterPointer())
        return;

    const TraceResult trace = UTIL_GetGlobalTrace();
    if (trace.flFraction >= 1.0f || Dot(trace.vecPlaneNormal, trace.vecPlaneNormal) < 0.5f)
    {
        UTIL_Remove(this);
        return;
    }

    // Only brush geometry is a valid mounting surface; portals must not stick
    // to movable props, players, monsters or other projectiles.
    if (other->pev->solid != SOLID_BSP)
    {
        UTIL_Remove(this);
        return;
    }

    PlaceOnSurface(trace);
}

bool CPortalSurface::TryTeleport(CBasePlayer* player, int clientIndex, float currentDistance)
{
    CPortalSurface* partner = static_cast<CPortalSurface*>(m_hPartner.GetEntity());
    if (!player || !partner || !partner->m_bPlaced || clientIndex < 1 ||
        clientIndex > PORTAL_MAX_CLIENTS)
        return false;

    const float previous = m_flPreviousDistance[clientIndex];
    m_flPreviousDistance[clientIndex] = currentDistance;
    if (!m_bInitialized[clientIndex])
    {
        m_bInitialized[clientIndex] = true;
        return false;
    }

    if (m_flTeleportCooldown[clientIndex] > gpGlobals->time ||
        partner->m_flTeleportCooldown[clientIndex] > gpGlobals->time ||
        previous <= 0.0f || currentDistance > 0.0f)
        return false;

    const Vector velocity = player->pev->velocity;
    if (Dot(velocity, m_vecNormal) >= -1.0f)
        return false;

    const float denominator = previous - currentDistance;
    if (denominator <= 0.001f)
        return false;

    const float fraction = previous / denominator;
    const Vector playerCenter = player->pev->origin + Vector(0, 0, 36);
    const Vector crossing = playerCenter - m_vecNormal * currentDistance;
    const Vector relative = crossing - pev->origin;
    const float horizontal = Dot(relative, m_vecRight);
    const float vertical = Dot(relative, m_vecUp);
    const float ellipse =
        (horizontal * horizontal) / (PORTAL_HALF_WIDTH * PORTAL_HALF_WIDTH) +
        (vertical * vertical) / (PORTAL_HALF_HEIGHT * PORTAL_HALF_HEIGHT);
    if (ellipse > 1.0f)
        return false;

    const float vx = Dot(velocity, m_vecRight);
    const float vy = Dot(velocity, m_vecUp);
    const float vn = Dot(velocity, m_vecNormal);
    Vector exitVelocity = partner->m_vecRight * vx +
                          partner->m_vecUp * vy -
                          partner->m_vecNormal * vn;

    const Vector exitPosition = partner->pev->origin +
        partner->m_vecRight * horizontal +
        partner->m_vecUp * vertical +
        partner->m_vecNormal * PORTAL_EXIT_OFFSET;
    player->pev->velocity = exitVelocity;
    UTIL_SetOrigin(player->pev, exitPosition - Vector(0, 0, 36));

    UTIL_MakeVectors(player->pev->v_angle);
    const Vector viewForward = gpGlobals->v_forward;
    const Vector exitForward =
        partner->m_vecRight * Dot(viewForward, m_vecRight) +
        partner->m_vecUp * Dot(viewForward, m_vecUp) -
        partner->m_vecNormal * Dot(viewForward, m_vecNormal);
    player->pev->v_angle = UTIL_VecToAngles(Normalize(exitForward));
    player->pev->angles = player->pev->v_angle;
    player->pev->fixangle = 1;

    m_flTeleportCooldown[clientIndex] = gpGlobals->time + 0.25f;
    partner->m_flTeleportCooldown[clientIndex] = gpGlobals->time + 0.25f;
    partner->m_flPreviousDistance[clientIndex] = PORTAL_EXIT_OFFSET;
    partner->m_bInitialized[clientIndex] = true;
    EMIT_SOUND_DYN(ENT(player->pev), CHAN_ITEM, "weapons/xbow_hit1.wav",
        0.8f, ATTN_NORM, 0, PITCH_NORM);
    return true;
}

void CPortalSurface::PortalThink()
{
    if (!m_bPlaced)
    {
        if (gpGlobals->time >= m_flExpireTime)
        {
            UTIL_Remove(this);
            return;
        }
        pev->nextthink = gpGlobals->time + PORTAL_THINK_INTERVAL;
        return;
    }

    const int maxClients = Q_min(gpGlobals->maxClients, PORTAL_MAX_CLIENTS);
    for (int i = 1; i <= maxClients; ++i)
    {
        CBasePlayer* player = UTIL_PlayerByIndex(i);
        if (!player || !player->IsFullyAlive() || player->IsObserver())
            continue;

        const Vector center = player->pev->origin + Vector(0, 0, 36);
        const float distance = Dot(center - pev->origin, m_vecNormal);
        if (!TryTeleport(player, i, distance))
            m_flPreviousDistance[i] = distance;
    }

    pev->nextthink = gpGlobals->time + PORTAL_THINK_INTERVAL;
}

bool CPortalGun::GetItemInfo(ItemInfo* info)
{
    if (!info)
        return false;
    info->iSlot = 4;
    info->iPosition = 5;
    return true;
}

WeaponParameters CPortalGun::GetDefaultParameters() const
{
    WeaponParameters params;
    params.maxClip = WEAPON_NOCLIP;
    params.viewModel = "models/v_gauss.mdl";
    params.playerModel = "models/p_gauss.mdl";
    params.worldModel = "models/w_gauss.mdl";
    params.playerAnimExt = "gauss";
    params.priority = 30;
    params.secondaryFireType = SecondaryFireType::ALTERNATIVE_FIRE;
    return params;
}

void CPortalGun::PrecacheDefaultModelSounds()
{
    PRECACHE_MODEL("sprites/tele1.spr");
    PRECACHE_SOUND("weapons/xbow_hit1.wav");
    PRECACHE_SOUND("weapons/xbow_fire1.wav");
    PRECACHE_GENERIC("sprites/weapon_portalgun.txt");
}

void CPortalGun::RemovePortal(int color)
{
    EHANDLE& handle = color == 0 ? m_hBluePortal : m_hOrangePortal;
    CBaseEntity* oldPortal = handle.GetEntity();
    if (oldPortal)
        UTIL_Remove(oldPortal);
    handle = nullptr;
}

void CPortalGun::ReplacePortal(int color, CPortalSurface* portal)
{
    if (color == 0)
        m_hBluePortal = portal;
    else
        m_hOrangePortal = portal;
}

void CPortalGun::FirePortal(int color)
{
    if (!m_pPlayer)
        return;

    RemovePortal(color);
    UTIL_MakeVectors(m_pPlayer->pev->v_angle + m_pPlayer->pev->punchangle);
    const Vector direction = gpGlobals->v_forward;
    const Vector source = m_pPlayer->GetGunPosition();

    CPortalSurface* projectile = GetClassPtr(static_cast<CPortalSurface*>(nullptr));
    if (!projectile)
        return;

    projectile->pev->classname = MAKE_STRING("portal_surface");
    projectile->pev->owner = m_pPlayer->edict();
    projectile->m_hWeapon = this;
    projectile->m_iColor = color;
    projectile->m_bPlaced = false;
    projectile->pev->origin = source;
    projectile->pev->angles = UTIL_VecToAngles(direction);
    projectile->pev->movetype = MOVETYPE_FLY;
    projectile->pev->solid = SOLID_BBOX;
    projectile->pev->gravity = 0.0f;
    projectile->pev->velocity = direction * PORTAL_PROJECTILE_SPEED;
    projectile->Spawn();
    projectile->m_bPlaced = false;
    projectile->pev->movetype = MOVETYPE_FLY;
    projectile->pev->solid = SOLID_BBOX;
    projectile->pev->velocity = direction * PORTAL_PROJECTILE_SPEED;
    UTIL_SetSize(projectile->pev, Vector(-2, -2, -2), Vector(2, 2, 2));
    projectile->SetTouch(&CPortalSurface::ProjectileTouch);
    ReplacePortal(color, projectile);

    EMIT_SOUND_DYN(ENT(pev), CHAN_WEAPON, "weapons/xbow_fire1.wav", 0.8f, ATTN_NORM, 0, PITCH_NORM);
    m_pPlayer->SetAnimation(PLAYER_ATTACK1);
    m_flNextPrimaryAttack = gpGlobals->time + 0.35f;
    m_flNextSecondaryAttack = gpGlobals->time + 0.35f;
    m_flTimeWeaponIdle = gpGlobals->time + 0.6f;
}

void CPortalGun::PrimaryAttack()
{
    FirePortal(0);
}

void CPortalGun::SecondaryAttack()
{
    FirePortal(1);
}

void CPortalGun::WeaponIdle()
{
    if (m_flTimeWeaponIdle > gpGlobals->time)
        return;
    ResetEmptySound();
    SendIdleAnimation();
    m_flTimeWeaponIdle = gpGlobals->time + 3.0f;
}

int CPortalGun::Save(CSave& save)
{
    if (!CConfigurableWeapon::Save(save))
        return 0;
    return save.WriteFields("CPortalGun", this, m_SaveData, ARRAYSIZE(m_SaveData));
}

int CPortalGun::Restore(CRestore& restore)
{
    if (!CConfigurableWeapon::Restore(restore))
        return 0;
    if (!restore.ReadFields("CPortalGun", this, m_SaveData, ARRAYSIZE(m_SaveData)))
        return 0;
    // Portals are map-local; never retain stale handles across a map change.
    m_hBluePortal = nullptr;
    m_hOrangePortal = nullptr;
    m_flNextPrimaryAttack = UTIL_WeaponTimeBase();
    m_flNextSecondaryAttack = UTIL_WeaponTimeBase();
    m_flTimeWeaponIdle = UTIL_WeaponTimeBase();
    return 1;
}
} // namespace

void GunmodPortalGun_OnMapTransition()
{
    for (int index = gpGlobals->maxClients + 1; index < gpGlobals->maxEntities; ++index)
    {
        edict_t* edict = g_engfuncs.pfnPEntityOfEntIndex(index);
        if (!edict || edict->free || !edict->v.classname)
            continue;
        if (FClassnameIs(&edict->v, "portal_surface"))
            edict->v.flags |= FL_KILLME;
    }
}
