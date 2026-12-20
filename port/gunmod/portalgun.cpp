// Server-authoritative Portal Gun implementation for the Gunmod extension.
// Portals are map-local entities. The weapon owns one blue and one orange portal.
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
constexpr float PORTAL_PROJECTILE_SPEED = 1800.0f;
constexpr float PORTAL_HALF_WIDTH = 40.0f;
constexpr float PORTAL_HALF_HEIGHT = 56.0f;
constexpr float PORTAL_EXIT_OFFSET = 48.0f;
// Keep the portal plane and its visual/interaction volume in front of the BSP wall.
// The mounted trigger is a thin slab, not a zero-thickness plane. Two units
// was too narrow for reliable GoldSrc trigger overlap on some surfaces.
constexpr float PORTAL_HALF_DEPTH = 8.0f;
constexpr float PORTAL_PROJECTILE_HALF_SIZE = 3.0f;
constexpr float PORTAL_THINK_INTERVAL = 0.02f;
constexpr int PORTAL_MAX_CLIENTS = 32;
constexpr float PORTAL_BOT_LIFETIME = 25.0f;
unsigned int g_botOrangeTeleportSerial[PORTAL_MAX_CLIENTS + 1] = {};
unsigned int g_portalFireSerial[PORTAL_MAX_CLIENTS + 1][2] = {};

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

void BuildPortalBasis(const Vector& normal, const Vector& shooterForward,
                      Vector& right, Vector& up)
{
    // A genuinely vertical wall always uses world vertical as portal-up.
    // Floor, ceiling and sloped surfaces use the shooter's horizontal yaw,
    // projected onto the mounting plane.
    Vector referenceUp;
    if (std::fabs(normal.z) < 0.10f)
    {
        referenceUp = Vector(0, 0, 1);
    }
    else
    {
        Vector yawForward(shooterForward.x, shooterForward.y, 0.0f);
        if (Dot(yawForward, yawForward) < 0.0001f)
            yawForward = Vector(1, 0, 0);
        yawForward = Normalize(yawForward);

        // A ceiling portal faces the opposite side of its mounting plane.
        // Its rendered orientation is yaw + 180 degrees, so its logical
        // local-up axis must also be reversed. Without this, traversal uses
        // floor-style view coordinates for ceiling portals, swapping the
        // floor-to-floor and floor-to-ceiling view behavior.
        if (normal.z < -0.95f)
            yawForward = -yawForward;

        referenceUp = yawForward - normal * Dot(yawForward, normal);

        // If yaw is almost perpendicular to the plane, use the player's
        // horizontal right direction as a stable fallback.
        if (Dot(referenceUp, referenceUp) < 0.0001f)
        {
            const Vector yawRight(-yawForward.y, yawForward.x, 0.0f);
            referenceUp = yawRight - normal * Dot(yawRight, normal);
        }
    }

    if (Dot(referenceUp, referenceUp) < 0.0001f)
    {
        const Vector fallback = std::fabs(normal.x) < 0.8f
            ? Vector(1, 0, 0) : Vector(0, 1, 0);
        referenceUp = fallback - normal * Dot(fallback, normal);
    }

    up = Normalize(referenceUp);
    right = Normalize(Cross(up, normal));
    up = Normalize(Cross(normal, right));
}

// Check the complete player hull at a proposed exit point. A point-only
// placement can put the origin outside a wall while the player's shoulders
// or feet remain embedded in adjacent BSP geometry.
bool IsPortalExitHullClear(CBasePlayer* player, const Vector& candidateOrigin)
{
    if (!player || !player->pev)
        return false;

    const Vector centerOffset = (player->pev->mins + player->pev->maxs) * 0.5f;
    const Vector center = candidateOrigin + centerOffset;
    const Vector half = (player->pev->maxs - player->pev->mins) * 0.5f;
    const Vector corners[8] = {
        Vector(-half.x, -half.y, -half.z), Vector(half.x, -half.y, -half.z),
        Vector(-half.x, half.y, -half.z), Vector(half.x, half.y, -half.z),
        Vector(-half.x, -half.y, half.z), Vector(half.x, -half.y, half.z),
        Vector(-half.x, half.y, half.z), Vector(half.x, half.y, half.z)
    };

    for (int i = 0; i < 8; ++i)
    {
        TraceResult trace;
        UTIL_TraceLine(center, center + corners[i], dont_ignore_monsters,
            player->edict(), &trace);
        if (trace.fStartSolid || trace.fAllSolid || trace.flFraction < 0.98f)
            return false;
    }
    return true;
}

class CPortalGun;
class CPortalSurface;

class CPortalSurface final : public CBaseEntity
{
public:
    void Spawn() override;
    void Precache() override;
    int ObjectCaps() override { return FCAP_DONT_SAVE; }
    void EXPORT PortalThink();
    void EXPORT ProjectileTouch(CBaseEntity* other);

    void SetPartner(CPortalSurface* partner) { m_hPartner = partner; }
    bool IsPlaced() const { return m_bPlaced; }
    const Vector& GetNormal() const { return m_vecNormal; }
    const Vector& GetRight() const { return m_vecRight; }
    const Vector& GetUp() const { return m_vecUp; }

private:
    bool TryTeleport(CBasePlayer* player, int clientIndex, const Vector& currentCenter, float currentDistance);
    void PlaceOnSurface(const TraceResult& trace);
    EHANDLE m_hWeapon;
    EHANDLE m_hPartner;
    Vector m_vecNormal;
    Vector m_vecShooterForward;
    Vector m_vecRight;
    Vector m_vecUp;
    float m_flPreviousDistance[PORTAL_MAX_CLIENTS + 1]{};
    Vector m_vecPreviousCenter[PORTAL_MAX_CLIENTS + 1]{};
    float m_flTeleportCooldown[PORTAL_MAX_CLIENTS + 1]{};
    bool m_bInitialized[PORTAL_MAX_CLIENTS + 1]{};
    bool m_bTeleportBlocked[PORTAL_MAX_CLIENTS + 1]{};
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
    bool AddToPlayer(CBasePlayer* player) override;
    WeaponParameters GetDefaultParameters() const override;
    void PrecacheDefaultModelSounds() override;
    void PrimaryAttack() override;
    void SecondaryAttack() override;
    void WeaponIdle() override;
    int Save(CSave& save) override;
    int Restore(CRestore& restore) override;
    int ObjectCaps() override { return FCAP_ACROSS_TRANSITION; }

    void ReplacePortal(int color, CPortalSurface* portal);
    CPortalSurface* GetPortal(int color)
    {
        return color == 0 ? m_hBluePortal.Entity<CPortalSurface>()
                          : m_hOrangePortal.Entity<CPortalSurface>();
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
    // In flight the portal is only a small projectile. It expands visually
    // after mounting on a valid BSP surface.
    pev->scale = m_bPlaced ? 0.65f : 0.12f;
    pev->framerate = 10.0f;
    pev->frame = 0.0f;
    const bool botOwned = pev->owner && !pev->owner->free &&
        (pev->owner->v.flags & FL_FAKECLIENT);
    m_flExpireTime = gpGlobals->time + (botOwned ? PORTAL_BOT_LIFETIME : 12.0f);
    pev->angles = UTIL_VecToAngles(m_vecNormal);
    pev->avelocity = Vector(0, 0, 0);
    UTIL_SetOrigin(pev, pev->origin);
    UTIL_SetSize(pev, Vector(-PORTAL_PROJECTILE_HALF_SIZE, -PORTAL_PROJECTILE_HALF_SIZE, -PORTAL_PROJECTILE_HALF_SIZE),
        Vector(PORTAL_PROJECTILE_HALF_SIZE, PORTAL_PROJECTILE_HALF_SIZE, PORTAL_PROJECTILE_HALF_SIZE));
    SetThink(&CPortalSurface::PortalThink);
    pev->nextthink = gpGlobals->time + PORTAL_THINK_INTERVAL;
}

void CPortalSurface::PlaceOnSurface(const TraceResult& trace)
{
    m_vecNormal = Normalize(trace.vecPlaneNormal);

    // Orient the portal normal toward the side from which the gun fired.
    // Do not use pev->velocity here: Xash3D may already have clipped or
    // cleared a projectile's velocity by the time Touch is dispatched.
    // The stored launch direction is stable and unambiguously distinguishes
    // a floor hit (shot downward) from a ceiling hit (shot upward).
    if (Dot(m_vecNormal, m_vecShooterForward) > 0.0f)
        m_vecNormal = -m_vecNormal;

    BuildPortalBasis(m_vecNormal, m_vecShooterForward, m_vecRight, m_vecUp);
    // Keep the complete thin portal slab just in front of the contacted face.
    pev->origin = trace.vecEndPos + m_vecNormal * (PORTAL_HALF_DEPTH + 0.5f);

    // Match the entity's rendered orientation to the same basis used by
    // portal traversal. On a floor, local up follows shooter yaw; on a
    // ceiling the front face is reversed, so entity yaw is yaw + 180.
    Vector portalAngles = UTIL_VecToAngles(m_vecNormal);
    if (m_vecNormal.z > 0.95f || m_vecNormal.z < -0.95f)
    {
        float shooterYaw = UTIL_VecToAngles(Vector(
            m_vecShooterForward.x, m_vecShooterForward.y, 0.0f)).y;
        portalAngles.y = m_vecNormal.z > 0.0f
            ? shooterYaw : shooterYaw + 180.0f;
        portalAngles.z = 0.0f;
    }
    else if (std::fabs(m_vecNormal.z) >= 0.10f)
    {
        UTIL_MakeVectors(portalAngles);
        const Vector baseUp = gpGlobals->v_up;
        const float cosine = Dot(baseUp, m_vecUp);
        const float sine = Dot(Cross(m_vecUp, baseUp), m_vecNormal);
        portalAngles.z = std::atan2(sine, cosine) * 57.2957795f;
    }
    pev->angles = portalAngles;
    pev->movetype = MOVETYPE_NONE;
    pev->solid = SOLID_TRIGGER;
    pev->velocity = g_vecZero;
    pev->avelocity = g_vecZero;
    UTIL_SetOrigin(pev, pev->origin);
    // GoldSrc entity bounds are axis-aligned. Compute the world-space AABB
    // of the oriented portal rectangle, keeping only a very thin depth along
    // the wall normal instead of the old large cube.
    Vector bounds(
        std::fabs(m_vecRight.x) * PORTAL_HALF_WIDTH + std::fabs(m_vecUp.x) * PORTAL_HALF_HEIGHT + std::fabs(m_vecNormal.x) * PORTAL_HALF_DEPTH,
        std::fabs(m_vecRight.y) * PORTAL_HALF_WIDTH + std::fabs(m_vecUp.y) * PORTAL_HALF_HEIGHT + std::fabs(m_vecNormal.y) * PORTAL_HALF_DEPTH,
        std::fabs(m_vecRight.z) * PORTAL_HALF_WIDTH + std::fabs(m_vecUp.z) * PORTAL_HALF_HEIGHT + std::fabs(m_vecNormal.z) * PORTAL_HALF_DEPTH);
    // Preserve a useful minimum thickness on every world axis. This avoids
    // degenerate trigger bounds for portals mounted on near-axis-aligned faces.
    bounds.x = Q_max(bounds.x, 8.0f);
    bounds.y = Q_max(bounds.y, 8.0f);
    bounds.z = Q_max(bounds.z, 8.0f);
    UTIL_SetSize(pev, -bounds, bounds);
    pev->scale = 0.65f;
    SetTouch(&CPortalSurface::ProjectileTouch);
    m_bPlaced = true;

    CPortalGun* weapon = m_hWeapon.Entity<CPortalGun>();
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

bool CPortalSurface::TryTeleport(CBasePlayer* player, int clientIndex, const Vector& currentCenter, float currentDistance)
{
    CPortalSurface* partner = m_hPartner.Entity<CPortalSurface>();
    if (!player || !partner || !partner->m_bPlaced || clientIndex < 1 ||
        clientIndex > PORTAL_MAX_CLIENTS)
        return false;

    const float previous = m_flPreviousDistance[clientIndex];
    const Vector previousCenter = m_vecPreviousCenter[clientIndex];
    m_flPreviousDistance[clientIndex] = currentDistance;
    m_vecPreviousCenter[clientIndex] = currentCenter;
    if (!m_bInitialized[clientIndex])
    {
        m_bInitialized[clientIndex] = true;
        return false;
    }

    const Vector hullCenterOffset =
        (player->pev->mins + player->pev->maxs) * 0.5f;
    const Vector hullHalfSize =
        (player->pev->maxs - player->pev->mins) * 0.5f;
    const auto supportRadius = [&hullHalfSize](const Vector& axis) -> float
    {
        return std::fabs(axis.x) * hullHalfSize.x +
               std::fabs(axis.y) * hullHalfSize.y +
               std::fabs(axis.z) * hullHalfSize.z;
    };

    // The portal is mounted on a solid BSP wall, so the player's origin
    // cannot cross its plane. Treat the expanded portal volume as an entry
    // zone and teleport when the player is pressing/looking into it. This
    // also works when the player was already standing close to the wall
    // before the second portal was placed.
    const float entryRadius = supportRadius(m_vecNormal);
    if (m_bTeleportBlocked[clientIndex])
    {
        // A short cooldown alone is insufficient when the player is still
        // overlapping the exit portal. Require a clear step away from its
        // plane before this portal can accept another entry.
        // The exit placement already puts the player's hull just beyond
        // the portal plane. Requiring another 48 units of clearance can leave
        // the block latched forever in tight rooms or against nearby geometry.
        // A small hull-clearance margin is enough; the shared cooldown and
        // outward exit velocity prevent immediate portal ping-pong.
        if (currentDistance <= entryRadius + 8.0f)
            return false;
        m_bTeleportBlocked[clientIndex] = false;
    }

    if (m_flTeleportCooldown[clientIndex] > gpGlobals->time ||
        partner->m_flTeleportCooldown[clientIndex] > gpGlobals->time)
        return false;

    if (currentDistance > entryRadius + 4.0f)
        return false;

    UTIL_MakeVectors(player->pev->v_angle);
    const bool movedIntoPortal =
        Dot(currentCenter - previousCenter, m_vecNormal) < -0.001f;
    const bool velocityIntoPortal =
        Dot(player->pev->velocity, m_vecNormal) < -1.0f;
    const bool pressingIntoPortal =
        (player->pev->button & IN_FORWARD) &&
        Dot(gpGlobals->v_forward, m_vecNormal) < -0.2f;
    if (!movedIntoPortal && !velocityIntoPortal && !pressingIntoPortal)
        return false;

    const Vector relative = currentCenter - pev->origin;
    const float horizontal = Dot(relative, m_vecRight);
    const float vertical = Dot(relative, m_vecUp);
    const float clearHalfWidth = PORTAL_HALF_WIDTH - supportRadius(m_vecRight);
    const float clearHalfHeight = PORTAL_HALF_HEIGHT - supportRadius(m_vecUp);
    if (clearHalfWidth <= 0.0f || clearHalfHeight <= 0.0f)
        return false;
    const float ellipse =
        (horizontal * horizontal) / (clearHalfWidth * clearHalfWidth) +
        (vertical * vertical) / (clearHalfHeight * clearHalfHeight);
    if (ellipse > 1.0f)
        return false;

    const Vector velocity = player->pev->velocity;
    const float vx = Dot(velocity, m_vecRight);
    const float vy = Dot(velocity, m_vecUp);
    const float vn = Dot(velocity, m_vecNormal);
    Vector exitVelocity = partner->m_vecRight * vx +
                          partner->m_vecUp * vy -
                          partner->m_vecNormal * vn;

    const float exitRadius = supportRadius(partner->m_vecNormal);
    const Vector exitPlanePosition = partner->pev->origin +
        partner->m_vecRight * horizontal +
        partner->m_vecUp * vertical;
    const float minimumExitOffset = Q_max(PORTAL_EXIT_OFFSET, exitRadius + 8.0f);
    Vector exitOrigin = g_vecZero;
    bool foundClearExit = false;

    // Search progressively farther out from the destination plane. This
    // handles portals mounted near corners or opposite walls without
    // teleporting the player's hull into BSP geometry.
    for (float offset = minimumExitOffset; offset <= minimumExitOffset + 96.0f; offset += 8.0f)
    {
        const Vector candidateCenter = exitPlanePosition + partner->m_vecNormal * offset;
        const Vector candidateOrigin = candidateCenter - hullCenterOffset;
        if (IsPortalExitHullClear(player, candidateOrigin))
        {
            exitOrigin = candidateOrigin;
            foundClearExit = true;
            break;
        }
    }
    if (!foundClearExit)
        return false;

    // Transform both linear velocity and view direction through the portal's
    // local right/up/normal frames. The normal component is reversed, so a
    // player looking into the entry portal faces outward from the exit.
    const Vector viewForward = gpGlobals->v_forward;
    const Vector exitForward = Normalize(
        partner->m_vecRight * Dot(viewForward, m_vecRight) +
        partner->m_vecUp * Dot(viewForward, m_vecUp) -
        partner->m_vecNormal * Dot(viewForward, m_vecNormal));

    // Detach the player from the entry-side floor before applying the
    // transformed momentum. GoldSrc can retain FL_ONGROUND/groundentity for
    // the current movement frame; when entering a floor portal while falling,
    // that stale contact state can immediately cancel or overwrite the
    // upward exit velocity against the source floor.
    player->pev->flags &= ~FL_ONGROUND;
    player->pev->groundentity = nullptr;
    UTIL_SetOrigin(player->pev, exitOrigin);
    player->pev->velocity = exitVelocity;

    // Rebuild yaw/pitch from the transformed forward vector. Do not carry
    // source-world yaw or roll across portals; that is what caused the
    // camera to spin when moving between floor and wall orientations.
    Vector exitAngles = UTIL_VecToAngles(exitForward);
    exitAngles.z = 0.0f;
    player->pev->v_angle = exitAngles;
    // The view direction is transformed in 3D, but the player model must
    // remain upright. Writing pitch into pev->angles makes fake clients
    // visibly tilt or roll when they cross floor/wall portals.
    player->pev->angles = Vector(0.0f, exitAngles.y, 0.0f);
    player->pev->fixangle = 1;

    // Block both ends until the player has physically cleared the exit
    // volume. This prevents a low-speed player from being ping-ponged between
    // paired portals after the time-based cooldown expires.
    m_bTeleportBlocked[clientIndex] = true;
    partner->m_bTeleportBlocked[clientIndex] = true;
    m_flTeleportCooldown[clientIndex] = gpGlobals->time + 0.18f;
    partner->m_flTeleportCooldown[clientIndex] = gpGlobals->time + 0.18f;
    partner->m_flPreviousDistance[clientIndex] = PORTAL_EXIT_OFFSET;
    partner->m_vecPreviousCenter[clientIndex] = exitOrigin + hullCenterOffset;
    partner->m_bInitialized[clientIndex] = true;
    // Increment only after a real successful traversal through this bot's
    // orange entrance. The AI uses this as authoritative completion evidence.
    if (m_iColor == 1 && pev->owner == player->edict() &&
        (player->pev->flags & FL_FAKECLIENT)) {
        ++g_botOrangeTeleportSerial[clientIndex];
        if (g_botOrangeTeleportSerial[clientIndex] == 0)
            ++g_botOrangeTeleportSerial[clientIndex];
    }
    EMIT_SOUND_DYN(ENT(player->pev), CHAN_ITEM, "weapons/xbow_hit1.wav",
        0.8f, ATTN_NORM, 0, PITCH_NORM);
    return true;
}

void CPortalSurface::PortalThink()
{
    // Bot-owned portals are temporary combat tools. Expire mounted portals
    // too (the old code only checked the timer while the projectile was flying),
    // otherwise every bot leaves permanent portal pairs around the map.
    edict_t* owner = pev->owner;
    if (owner && (owner->free ||
        ((owner->v.flags & FL_FAKECLIENT) &&
         (gpGlobals->time >= m_flExpireTime || owner->v.deadflag != DEAD_NO))))
    {
        UTIL_Remove(this);
        return;
    }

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
        CBasePlayer* player = static_cast<CBasePlayer*>(UTIL_PlayerByIndex(i));
        if (!player || !player->IsFullyAlive() || player->IsObserver())
            continue;

        const Vector hullCenterOffset =
            (player->pev->mins + player->pev->maxs) * 0.5f;
        const Vector center = player->pev->origin + hullCenterOffset;
        const float distance = Dot(center - pev->origin, m_vecNormal);
        TryTeleport(player, i, center, distance);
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

bool CPortalGun::AddToPlayer(CBasePlayer* player)
{
    return AddToPlayerDefault(player);
}

WeaponParameters CPortalGun::GetDefaultParameters() const
{
    WeaponParameters params;
    params.maxClip = WEAPON_NOCLIP;
    params.viewModel = "models/v_portalgun.mdl";
    params.playerModel = "models/p_portalgun.mdl";
    params.worldModel = "models/w_portalgun.mdl";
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
    CPortalSurface* oldPortal = handle.Entity<CPortalSurface>();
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
    projectile->m_vecShooterForward = direction;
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
    UTIL_SetSize(projectile->pev, Vector(-PORTAL_PROJECTILE_HALF_SIZE, -PORTAL_PROJECTILE_HALF_SIZE, -PORTAL_PROJECTILE_HALF_SIZE),
        Vector(PORTAL_PROJECTILE_HALF_SIZE, PORTAL_PROJECTILE_HALF_SIZE, PORTAL_PROJECTILE_HALF_SIZE));
    projectile->pev->scale = 0.12f;
    projectile->SetTouch(&CPortalSurface::ProjectileTouch);
    ReplacePortal(color, projectile);
    const int clientIndex = ENTINDEX(m_pPlayer->edict());
    if (clientIndex >= 1 && clientIndex <= PORTAL_MAX_CLIENTS) {
        ++g_portalFireSerial[clientIndex][color];
        if (g_portalFireSerial[clientIndex][color] == 0)
            ++g_portalFireSerial[clientIndex][color];
    }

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


namespace
{
CPortalGun* FindPortalGunForBot(CBasePlayer* player)
{
    if (!player)
        return nullptr;
    for (int i = 0; i < MAX_WEAPONS; ++i)
    {
        CBasePlayerWeapon* item = player->m_rgpPlayerWeapons[i];
        if (!item || !item->pev || !item->pev->classname ||
            std::strcmp(STRING(item->pev->classname), "weapon_portalgun") != 0)
            continue;
        return static_cast<CPortalGun*>(item);
    }
    return nullptr;
}
}

void GunmodPortalGun_ClearBotPortals(CBasePlayer* player)
{
    CPortalGun* weapon = FindPortalGunForBot(player);
    if (!weapon)
        return;
    weapon->RemovePortal(0);
    weapon->RemovePortal(1);
}

unsigned int GunmodPortalGun_GetBotPortalFireSerial(CBasePlayer* player, int color)
{
    if (!player || color < 0 || color > 1)
        return 0;
    const int clientIndex = ENTINDEX(player->edict());
    if (clientIndex < 1 || clientIndex > PORTAL_MAX_CLIENTS)
        return 0;
    return g_portalFireSerial[clientIndex][color];
}

unsigned int GunmodPortalGun_GetBotTeleportSerial(CBasePlayer* player)
{
    if (!player || !player->edict())
        return 0;
    const int clientIndex = ENTINDEX(player->edict());
    if (clientIndex < 1 || clientIndex > PORTAL_MAX_CLIENTS)
        return 0;
    return g_botOrangeTeleportSerial[clientIndex];
}

bool GunmodPortalGun_GetBotPortalState(CBasePlayer* player,
    Vector& blueOrigin, Vector& blueNormal, bool& bluePlaced,
    Vector& orangeOrigin, Vector& orangeNormal, bool& orangePlaced)
{
    bluePlaced = false;
    orangePlaced = false;
    CPortalGun* weapon = FindPortalGunForBot(player);
    if (!weapon)
        return false;

    CPortalSurface* blue = weapon->GetPortal(0);
    CPortalSurface* orange = weapon->GetPortal(1);
    if (blue && blue->IsPlaced())
    {
        blueOrigin = blue->pev->origin;
        blueNormal = blue->GetNormal();
        bluePlaced = true;
    }
    if (orange && orange->IsPlaced())
    {
        orangeOrigin = orange->pev->origin;
        orangeNormal = orange->GetNormal();
        orangePlaced = true;
    }
    return true;
}

bool GunmodPortalGun_PredictBotExit(CBasePlayer* player,
    const Vector& entryVelocity, const Vector& entryForward,
    Vector& exitOrigin, Vector& exitVelocity, Vector& exitForward)
{
    CPortalGun* weapon = FindPortalGunForBot(player);
    if (!weapon || !player || !player->pev)
        return false;

    // Bot combat routes enter through the orange floor portal and emerge
    // from the blue wall portal beside the target. Player traversal remains
    // bidirectional; this helper only predicts the bot's chosen direction.
    CPortalSurface* entry = weapon->GetPortal(1);
    CPortalSurface* exit = weapon->GetPortal(0);
    if (!entry || !exit || !entry->IsPlaced() || !exit->IsPlaced())
        return false;

    const Vector hullCenterOffset = (player->pev->mins + player->pev->maxs) * 0.5f;
    const Vector hullHalfSize = (player->pev->maxs - player->pev->mins) * 0.5f;
    const auto supportRadius = [&hullHalfSize](const Vector& axis) -> float
    {
        return std::fabs(axis.x) * hullHalfSize.x +
               std::fabs(axis.y) * hullHalfSize.y +
               std::fabs(axis.z) * hullHalfSize.z;
    };

    const float exitRadius = supportRadius(exit->GetNormal());
    const float minimumOffset = Q_max(PORTAL_EXIT_OFFSET, exitRadius + 8.0f);
    bool foundClearExit = false;
    for (float offset = minimumOffset; offset <= minimumOffset + 96.0f; offset += 8.0f)
    {
        const Vector candidateCenter = exit->pev->origin + exit->GetNormal() * offset;
        const Vector candidateOrigin = candidateCenter - hullCenterOffset;
        if (IsPortalExitHullClear(player, candidateOrigin))
        {
            exitOrigin = candidateOrigin;
            foundClearExit = true;
            break;
        }
    }
    if (!foundClearExit)
        return false;

    const float vx = Dot(entryVelocity, entry->GetRight());
    const float vy = Dot(entryVelocity, entry->GetUp());
    const float vn = Dot(entryVelocity, entry->GetNormal());
    exitVelocity = exit->GetRight() * vx + exit->GetUp() * vy -
                   exit->GetNormal() * vn;

    exitForward = Normalize(
        exit->GetRight() * Dot(entryForward, entry->GetRight()) +
        exit->GetUp() * Dot(entryForward, entry->GetUp()) -
        exit->GetNormal() * Dot(entryForward, entry->GetNormal()));
    return true;
}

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
