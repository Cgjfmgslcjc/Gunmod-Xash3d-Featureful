#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "weapons.h"
#include "gamerules.h"
#include "ctf_mode.h"
#include "ctf_powerups.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace
{
enum class CTFPowerupType
{
    None,
    LongJump,
    PortableHEV,
    Regeneration,
    Accelerator,
    Backpack
};

constexpr bool kCTFPowerupsEnabled = false; // OP4 powerups remain disabled until their map entities are validated.
constexpr int kMaxPowerupPlayers = 33;
constexpr int kRandomSpawnFlag = 1 << 2;
constexpr int kIgnoreSpawnTeamFlag = 1 << 3;
float g_flMapPowerupRespawnTime = 0.0f;

cvar_t mp_ctf_powerup_respawn = {"mp_ctf_powerup_respawn", "30", FCVAR_SERVER};

constexpr int kMaxBackpackWeapons = 64;

struct CTFWeaponClipOverride
{
    edict_t* weapon = nullptr;
    int serial = 0;
    int originalMaxClip = 0;
};

struct CTFPowerupPlayerState
{
    edict_t* player = nullptr;
    int playerSerial = 0;
    edict_t* item = nullptr;
    int itemSerial = 0;
    CTFPowerupType type = CTFPowerupType::None;
    float nextEffectTime = 0.0f;
    bool hadLongJump = false;
    CTFWeaponClipOverride clipOverrides[kMaxBackpackWeapons] = {};
};

CTFPowerupPlayerState g_playerPowerups[kMaxPowerupPlayers] = {};

const char* PowerupModel(CTFPowerupType type)
{
    switch (type)
    {
    case CTFPowerupType::LongJump: return "models/w_jumppack.mdl";
    case CTFPowerupType::PortableHEV: return "models/w_porthev.mdl";
    case CTFPowerupType::Regeneration: return "models/w_health.mdl";
    case CTFPowerupType::Accelerator: return "models/w_accelerator.mdl";
    case CTFPowerupType::Backpack: return "models/w_backpack.mdl";
    default: return "models/w_battery.mdl";
    }
}

const char* PowerupName(CTFPowerupType type)
{
    switch (type)
    {
    case CTFPowerupType::LongJump: return "Long Jump";
    case CTFPowerupType::PortableHEV: return "Portable HEV";
    case CTFPowerupType::Regeneration: return "Health Regeneration";
    case CTFPowerupType::Accelerator: return "Damage Accelerator";
    case CTFPowerupType::Backpack: return "Ammo Backpack";
    default: return "Unknown";
    }
}

CTFPowerupType PowerupTypeFromClassname(const char* classname)
{
    if (!classname) return CTFPowerupType::None;
    if (!stricmp(classname, "item_ctflongjump")) return CTFPowerupType::LongJump;
    if (!stricmp(classname, "item_ctfportablehev")) return CTFPowerupType::PortableHEV;
    if (!stricmp(classname, "item_ctfregeneration")) return CTFPowerupType::Regeneration;
    if (!stricmp(classname, "item_ctfaccelerator")) return CTFPowerupType::Accelerator;
    if (!stricmp(classname, "item_ctfbackpack")) return CTFPowerupType::Backpack;
    return CTFPowerupType::None;
}

int PlayerTeam(CBasePlayer* player)
{
    if (!player) return 0;
    if (!stricmp(player->m_szTeamName, "Black Mesa")) return 1;
    if (!stricmp(player->m_szTeamName, "Opposing Force")) return 2;
    return 0;
}

CTFPowerupPlayerState* FindPlayerState(CBasePlayer* player)
{
    if (!player || !player->edict()) return nullptr;
    const int index = player->entindex();
    if (index <= 0 || index >= kMaxPowerupPlayers) return nullptr;

    CTFPowerupPlayerState& state = g_playerPowerups[index];
    if (state.player && (state.player != player->edict() ||
        state.playerSerial != player->edict()->serialnumber))
        state = {};

    return &state;
}

bool StateHasItem(const CTFPowerupPlayerState& state, edict_t* item)
{
    return item && state.item == item && !item->free &&
        state.itemSerial == item->serialnumber;
}

void RestoreBackpackClipSizes(CTFPowerupPlayerState& state)
{
    for (CTFWeaponClipOverride& saved : state.clipOverrides)
    {
        if (!saved.weapon || saved.weapon->free ||
            saved.weapon->serialnumber != saved.serial)
            continue;
        CBaseEntity* entity = CBaseEntity::Instance(saved.weapon);
        CBasePlayerWeapon* weapon = entity ? entity->MyWeaponPointer() : nullptr;
        if (!weapon)
            continue;
        weapon->m_iMaxClip = saved.originalMaxClip;
        weapon->m_iClientMaxClip = -1;
    }
    std::memset(state.clipOverrides, 0, sizeof(state.clipOverrides));
}

void ApplyBackpackClipSizes(CBasePlayer* player, CTFPowerupPlayerState& state)
{
    if (!player) return;
    for (int i = 0; i < MAX_WEAPONS; ++i)
    {
        CBasePlayerWeapon* weapon = player->m_rgpPlayerWeapons[i];
        if (!weapon || !weapon->edict() || weapon->m_iMaxClip <= 0)
            continue;

        CTFWeaponClipOverride* saved = nullptr;
        for (CTFWeaponClipOverride& entry : state.clipOverrides)
        {
            if (entry.weapon == weapon->edict() &&
                entry.serial == weapon->edict()->serialnumber) {
                saved = &entry;
                break;
            }
        }
        if (saved)
            continue;

        for (CTFWeaponClipOverride& entry : state.clipOverrides)
        {
            if (!entry.weapon) {
                saved = &entry;
                break;
            }
        }
        if (!saved)
            continue;

        saved->weapon = weapon->edict();
        saved->serial = weapon->edict()->serialnumber;
        saved->originalMaxClip = weapon->m_iMaxClip;
        weapon->m_iMaxClip = saved->originalMaxClip * 2;
        weapon->m_iClientMaxClip = -1;
    }
}

void ClearPlayerState(CBasePlayer* player)
{
    CTFPowerupPlayerState* state = FindPlayerState(player);
    if (!state || state->type == CTFPowerupType::None) return;

    if (state->type == CTFPowerupType::LongJump && player)
        player->m_fLongJump = state->hadLongJump;
    if (state->type == CTFPowerupType::Backpack)
        RestoreBackpackClipSizes(*state);
    *state = {};
}

void ClearStateForItem(edict_t* item)
{
    if (!item) return;
    for (int i = 1; i < kMaxPowerupPlayers; ++i)
    {
        CTFPowerupPlayerState& state = g_playerPowerups[i];
        if (StateHasItem(state, item))
        {
            CBasePlayer* player = nullptr;
            if (state.player && !state.player->free &&
                state.player->serialnumber == state.playerSerial) {
                player = static_cast<CBasePlayer*>(CBaseEntity::Instance(state.player));
                ClearPlayerState(player);
            } else {
                state = {};
            }
            return;
        }
    }
}

edict_t* FindPowerupSpawnPoint(int team)
{
    edict_t* candidates[128] = {};
    int count = 0;
    edict_t* cursor = nullptr;
    while ((cursor = g_engfuncs.pfnFindEntityByString(cursor,
        "classname", "info_ctfspawn_powerup")) != nullptr)
    {
        const int spawnTeam = cursor->v.iuser1;
        if (spawnTeam != 0 && team != 0 && spawnTeam != team)
            continue;
        if (count < static_cast<int>(ARRAYSIZE(candidates)))
            candidates[count++] = cursor;
    }

    if (count == 0) return nullptr;
    return candidates[RANDOM_LONG(0, count - 1)];
}

void GiveBackpackAmmo(CBasePlayer* player)
{
    if (!player) return;

    // The backpack supplies one round of every supported ammunition type
    // each second while it is carried. GiveAmmo applies each ammo registry's
    // configured maximum, so custom maxammo.cfg limits remain authoritative.
    static const char* const ammoTypes[] = {
        "9mm", "357", "buckshot", "bolts", "rockets", "uranium",
        "ARgrenades", "hornets", "556", "762", "spores",
        "hand_grenade", "satchel_charge", "trip_mine", "snarks",
        "hornets", "medicine", "penguins", "shocks", "45acp",
        "57mm", "nails"
    };
    for (const char* ammo : ammoTypes)
        player->GiveAmmo(1, ammo);
}

class CGunmodCTFPowerup : public CBaseEntity
{
public:
    void KeyValue(KeyValueData* data) override
    {
        if (!stricmp(data->szKeyName, "team_no"))
        {
            m_teamNo = atoi(data->szValue);
            data->fHandled = true;
            return;
        }
        CBaseEntity::KeyValue(data);
    }

    void Precache() override
    {
        m_type = PowerupTypeFromClassname(STRING(pev->classname));
        if (FStringNull(pev->model))
            pev->model = MAKE_STRING(PowerupModel(m_type));
        PRECACHE_MODEL(const_cast<char*>(STRING(pev->model)));
        PRECACHE_SOUND("items/ammopickup1.wav");
        PRECACHE_SOUND("ctf/itemthrow.wav");
    }

    void Spawn() override
    {
        if (!kCTFPowerupsEnabled)
        {
            // Keep OP4 map entity names registered, but do not precache,
            // move, drop-to-floor, touch, or run any powerup logic.
            pev->solid = SOLID_NOT;
            pev->movetype = MOVETYPE_NONE;
            pev->effects |= EF_NODRAW;
            SetTouch(nullptr);
            SetThink(nullptr);
            pev->nextthink = 0;
            return;
        }
        m_type = PowerupTypeFromClassname(STRING(pev->classname));
        if (m_type == CTFPowerupType::None)
        {
            pev->solid = SOLID_NOT;
            pev->effects |= EF_NODRAW;
            return;
        }

        if (!GunmodCTF_IsActive()) {
            pev->solid = SOLID_NOT;
            pev->effects |= EF_NODRAW;
            return;
        }
        Precache();
        m_homeOrigin = pev->origin;
        pev->movetype = MOVETYPE_TOSS;
        pev->solid = SOLID_TRIGGER;
        UTIL_SetSize(pev, Vector(-16, -16, 0), Vector(16, 16, 48));

        if (g_engfuncs.pfnSetModel)
            g_engfuncs.pfnSetModel(edict(), STRING(pev->model));
        if (pev->spawnflags & kRandomSpawnFlag)
            MoveToSpawnPoint();

        UTIL_SetOrigin(pev, pev->origin);
        if (g_engfuncs.pfnDropToFloor(edict()) == 0)
        {
            ALERT(at_error, "CTF powerup %s fell out of level at %f,%f,%f\n",
                STRING(pev->classname), pev->origin.x, pev->origin.y, pev->origin.z);
            UTIL_Remove(this);
            return;
        }

        SetTouch(&CGunmodCTFPowerup::ItemTouch);
        m_lastTouched = 0;
        m_nextTouchTime = 0.0f;
    }

    void ItemTouch(CBaseEntity* other)
    {
        if (!GunmodCTF_IsActive() || !other || !other->IsPlayer() ||
            !other->IsAlive() || m_type == CTFPowerupType::None)
            return;

        CBasePlayer* player = static_cast<CBasePlayer*>(other);
        const int team = PlayerTeam(player);
        if (team == 0 || !player->HasSuit() ||
            (m_teamNo > 0 && m_teamNo != team))
            return;
        if (m_lastTouched == player->entindex() && m_nextTouchTime > gpGlobals->time)
            return;

        // A player can carry one powerup. Picking up another throws the old one.
        GunmodCTFPowerups_DropPlayer(player, true);

        CTFPowerupPlayerState* state = FindPlayerState(player);
        if (!state) return;
        state->player = player->edict();
        state->playerSerial = player->edict()->serialnumber;
        state->item = edict();
        state->itemSerial = edict()->serialnumber;
        state->type = m_type;
        state->nextEffectTime = gpGlobals->time + 0.5f;
        state->hadLongJump = player->m_fLongJump;

        if (m_type == CTFPowerupType::LongJump)
            player->m_fLongJump = true;
        pev->owner = player->edict();
        pev->aiment = player->edict();
        pev->movetype = MOVETYPE_FOLLOW;
        pev->solid = SOLID_NOT;
        pev->effects |= EF_NODRAW;
        SetTouch(nullptr);
        SetThink(&CGunmodCTFPowerup::CarryThink);
        pev->nextthink = gpGlobals->time + 1.0f;

        EMIT_SOUND_DYN(player->edict(), CHAN_ITEM, "items/ammopickup1.wav",
            VOL_NORM, ATTN_NORM, 0, PITCH_NORM);
        char message[128] = {};
        std::snprintf(message, sizeof(message), "[CTF] Power-up acquired: %s\n",
            PowerupName(m_type));
        ClientPrint(player->pev, HUD_PRINTTALK, message);
    }

    void CarryThink()
    {
        CBasePlayer* player = pev->owner
            ? static_cast<CBasePlayer*>(CBaseEntity::Instance(pev->owner)) : nullptr;
        CTFPowerupPlayerState* state = FindPlayerState(player);
        if (!player || !player->IsAlive() || !state || !StateHasItem(*state, edict()))
        {
            DropFromPlayer(player, false);
            return;
        }
        pev->nextthink = gpGlobals->time + 1.0f;
    }

    void DropFromPlayer(CBasePlayer* player, bool thrown)
    {
        if (!player)
        {
            ClearStateForItem(edict());
        }
        else
        {
            ClearPlayerState(player);
            const float height = (player->pev->flags & FL_DUCKING) ? 34.0f : 16.0f;
            pev->origin = player->pev->origin + Vector(0, 0, height);
            pev->velocity = player->pev->velocity;
            if (thrown) {
                pev->velocity = pev->velocity + gpGlobals->v_forward * 274.0f;
                EMIT_SOUND_DYN(edict(), CHAN_VOICE, "ctf/itemthrow.wav",
                    VOL_NORM, ATTN_NORM, 0, PITCH_NORM);
            } else {
                pev->velocity.z = -100.0f;
            }
            m_lastTouched = player->entindex();
            m_nextTouchTime = gpGlobals->time + 5.0f;
        }

        pev->owner = nullptr;
        pev->aiment = nullptr;
        pev->movetype = MOVETYPE_TOSS;
        pev->solid = SOLID_TRIGGER;
        pev->effects &= ~EF_NODRAW;
        pev->angles = g_vecZero;
        UTIL_SetOrigin(pev, pev->origin);
        SetTouch(&CGunmodCTFPowerup::ItemTouch);
        SetThink(&CGunmodCTFPowerup::RespawnThink);
        const float respawnTime = g_flMapPowerupRespawnTime > 0.0f
            ? g_flMapPowerupRespawnTime : mp_ctf_powerup_respawn.value;
        pev->nextthink = gpGlobals->time + std::max(5.0f, respawnTime);
    }

    void RespawnThink()
    {
        MoveToSpawnPoint();
        pev->velocity = g_vecZero;
        pev->avelocity = g_vecZero;
        pev->movetype = MOVETYPE_TOSS;
        pev->solid = SOLID_TRIGGER;
        UTIL_SetOrigin(pev, pev->origin);
        if (g_engfuncs.pfnDropToFloor(edict()) == 0)
        {
            pev->origin = m_homeOrigin;
            UTIL_SetOrigin(pev, pev->origin);
            g_engfuncs.pfnDropToFloor(edict());
        }
        m_lastTouched = 0;
        m_nextTouchTime = 0.0f;
        SetTouch(&CGunmodCTFPowerup::ItemTouch);
        SetThink(nullptr);
        pev->nextthink = 0;
    }

private:
    void MoveToSpawnPoint()
    {
        const int spawnTeam = (pev->spawnflags & kIgnoreSpawnTeamFlag) ? 0 : m_teamNo;
        edict_t* spawn = FindPowerupSpawnPoint(spawnTeam);
        if (spawn)
            pev->origin = spawn->v.origin;
        else
            pev->origin = m_homeOrigin;
    }

    CTFPowerupType m_type = CTFPowerupType::None;
    int m_teamNo = 0;
    int m_lastTouched = 0;
    float m_nextTouchTime = 0.0f;
    Vector m_homeOrigin = g_vecZero;
};

class CGunmodCTFPowerupSpawn : public CBaseEntity
{
public:
    void KeyValue(KeyValueData* data) override
    {
        if (!stricmp(data->szKeyName, "team_no"))
        {
            m_teamNo = atoi(data->szValue);
            data->fHandled = true;
            return;
        }
        CBaseEntity::KeyValue(data);
    }

    void Spawn() override
    {
        pev->solid = SOLID_NOT;
        pev->movetype = MOVETYPE_NONE;
        pev->effects |= EF_NODRAW;
        pev->iuser1 = m_teamNo;
    }

private:
    int m_teamNo = 0;
};

} // namespace

LINK_ENTITY_TO_CLASS(item_ctflongjump, CGunmodCTFPowerup)
LINK_ENTITY_TO_CLASS(item_ctfportablehev, CGunmodCTFPowerup)
LINK_ENTITY_TO_CLASS(item_ctfregeneration, CGunmodCTFPowerup)
LINK_ENTITY_TO_CLASS(item_ctfaccelerator, CGunmodCTFPowerup)
LINK_ENTITY_TO_CLASS(item_ctfbackpack, CGunmodCTFPowerup)
LINK_ENTITY_TO_CLASS(info_ctfspawn_powerup, CGunmodCTFPowerupSpawn)

void GunmodCTFPowerups_RegisterCVars()
{
    if (!kCTFPowerupsEnabled)
        return;
    static bool registered = false;
    if (registered) return;
    registered = true;
    CVAR_REGISTER(&mp_ctf_powerup_respawn);
}

void GunmodCTFPowerups_Reset()
{
    // Called while GameRules are being installed, before the new map's
    // player entities are available. Never dereference player edicts retained
    // from the previous map here; the old entity pool may already be rebuilding.
    g_flMapPowerupRespawnTime = 0.0f;
    for (int i = 1; i < kMaxPowerupPlayers; ++i)
        g_playerPowerups[i] = {};
}

void GunmodCTFPowerups_SetMapRespawnTime(float seconds)
{
    if (!kCTFPowerupsEnabled)
        return;
    if (seconds > 0.0f && seconds <= 3600.0f)
        g_flMapPowerupRespawnTime = seconds;
}

void GunmodCTFPowerups_RunFrame()
{
    if (!kCTFPowerupsEnabled || !GunmodCTF_IsActive()) return;

    for (int i = 1; i <= gpGlobals->maxClients && i < kMaxPowerupPlayers; ++i)
    {
        CBasePlayer* player = static_cast<CBasePlayer*>(UTIL_PlayerByIndex(i));
        CTFPowerupPlayerState* state = FindPlayerState(player);
        if (!player || !player->IsAlive() || !state ||
            state->type == CTFPowerupType::None)
            continue;
        if (!StateHasItem(*state, state->item)) {
            ClearPlayerState(player);
            continue;
        }

        if (state->type == CTFPowerupType::LongJump)
            player->m_fLongJump = true;

        if (gpGlobals->time < state->nextEffectTime)
            continue;

        switch (state->type)
        {
        case CTFPowerupType::PortableHEV:
            player->pev->armorvalue = std::min(100.0f, player->pev->armorvalue + 1.0f);
            state->nextEffectTime = gpGlobals->time + 0.35f;
            break;
        case CTFPowerupType::Regeneration:
        {
            const float maxHealth = player->pev->max_health > 0.0f
                ? player->pev->max_health : 100.0f;
            if (player->pev->health < maxHealth)
                player->TakeHealth(player, 1.0f, 0);
            state->nextEffectTime = gpGlobals->time + 0.5f;
            break;
        }
        case CTFPowerupType::Backpack:
            ApplyBackpackClipSizes(player, *state);
            GiveBackpackAmmo(player);
            state->nextEffectTime = gpGlobals->time + 1.0f;
            break;
        default:
            state->nextEffectTime = gpGlobals->time + 0.5f;
            break;
        }
    }
}

bool GunmodCTFPowerups_DropPlayer(CBasePlayer* player, bool thrown)
{
    if (!kCTFPowerupsEnabled)
        return false;
    CTFPowerupPlayerState* state = FindPlayerState(player);
    if (!state || state->type == CTFPowerupType::None)
        return false;

    edict_t* item = state->item;
    if (item && !item->free && item->serialnumber == state->itemSerial)
    {
        CBaseEntity* entity = CBaseEntity::Instance(item);
        CGunmodCTFPowerup* powerup = static_cast<CGunmodCTFPowerup*>(entity);
        if (powerup)
            powerup->DropFromPlayer(player, thrown);
        else
            ClearPlayerState(player);
    }
    else
    {
        ClearPlayerState(player);
    }
    return true;
}

float GunmodCTFPowerups_ScaleDamage(entvars_t* attacker, float damage)
{
    if (!kCTFPowerupsEnabled || !GunmodCTF_IsActive() || !attacker || damage <= 0.0f)
        return damage;
    CBaseEntity* entity = CBaseEntity::Instance(attacker);
    if (!entity || !entity->IsPlayer())
        return damage;
    CBasePlayer* player = static_cast<CBasePlayer*>(entity);
    CTFPowerupPlayerState* state = FindPlayerState(player);
    return state && state->type == CTFPowerupType::Accelerator &&
        StateHasItem(*state, state->item) ? damage * 2.0f : damage;
}
