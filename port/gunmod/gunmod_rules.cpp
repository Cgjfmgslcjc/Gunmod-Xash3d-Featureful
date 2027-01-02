#include "extdll.h"
#include <math.h>
#include <cstdio>
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "game.h"
#include "gamerules.h"
// The server build uses this global game-rules pointer for mode-gated Co-op CVars.
extern DLL_GLOBAL CGameRules *g_pGameRules;
#include "ammoregistry.h"
#include "gunmod_rules.h"
#include "multiplayer_modes.h"
#include "zombie_mode.h"
#include "ctf_mode.h"

extern void GunmodCoop_RegisterCommands();
#include "weapons.h"
#include "gunmod_weapon_ids.h"
#include "gunmod_entity_registry.h"
#include "flying_crowbar.h"
#include "gateofbabylon.h"

void GunmodPortalGun_OnMapTransition();
#include "ar2_server.h"

extern int gmsgPlTemplate;

bool UTIL_PrecacheOtherWeapon(const char* szClassname);

namespace
{
struct GunmodWeaponRule
{
    const char* classname;
    const char* featurefulClassname;
    bool enabled;
};

struct GunmodAmmoRule
{
    const char* name;
    int amount;
};

GunmodWeaponRule g_weapons[] =
{
    {"weapon_crowbar", "weapon_crowbar", true},
    {"weapon_knife", "weapon_knife", false},
    {"weapon_gravgun", "weapon_gravgun", true},
    {"weapon_glock", "weapon_9mmhandgun", true},
    {"weapon_python", "weapon_357", false},
    {"weapon_mp5", "weapon_9mmAR", false},
    {"weapon_shotgun", "weapon_shotgun", false},
    {"weapon_crossbow", "weapon_crossbow", false},
    {"weapon_ar2", "weapon_ar2", false},
    {"weapon_m249", "weapon_m249", false},
    {"weapon_rpg", "weapon_rpg", false},
    {"weapon_gauss", "weapon_gauss", false},
    {"weapon_egon", "weapon_egon", false},
    {"weapon_hornetgun", "weapon_hornetgun", false},
    {"weapon_displacer", "weapon_displacer", false},
    {"weapon_handgrenade", "weapon_handgrenade", false},
    {"weapon_satchel", "weapon_satchel", false},
    {"weapon_tripmine", "weapon_tripmine", false},
    {"weapon_snark", "weapon_snark", false},
    {"weapon_shockrifle", "weapon_shockrifle", false},
    {"weapon_big_cock", "weapon_big_cock", false},
    {"weapon_gateofbabylon", "weapon_gateofbabylon", false},
    {"weapon_portalgun", "weapon_portalgun", true}
};

// Only Gunmod-defined ammo types belong here. Featureful owns all native
// ammo types (9mm, 556, rockets, uranium, bolts, 357, buckshot, ARgrenades)
// and their max-carry values through features/maxammo.cfg. Do not expose
// native ammo through mp_allow_ammo, which would bypass that configuration.
GunmodAmmoRule g_ammo[] =
{
    {"AR2", 0},
    {"AR2grenades", 0}
};

cvar_t mp_gunmod = {"mp_gunmod", "1", FCVAR_SERVER};
cvar_t mp_ctf = {"mp_ctf", "0", FCVAR_SERVER};
char g_szCTFPreviousDeathmatch[16] = {};
char g_szCTFPreviousCoop[16] = {};
bool g_bCTFPreviousModeSaved = false;
cvar_t mp_tolchock = {"mp_tolchock", "0", FCVAR_SERVER};
cvar_t mp_gravgun_players = {"mp_gravgun_players", "0", FCVAR_SERVER};
cvar_t mp_semclip = {"mp_semclip", "0", FCVAR_SERVER};
cvar_t mp_coop_noangry = {"mp_coop_noangry", "0", FCVAR_SERVER};
cvar_t mp_coop_checkpoints = {"mp_coop_checkpoints", "1", FCVAR_SERVER};
cvar_t mp_coop_friendlyfire = {"mp_coop_friendlyfire", "0", FCVAR_SERVER};
cvar_t mp_coop_spawn_nocollision = {"mp_coop_spawn_nocollision", "0", FCVAR_SERVER};
cvar_t mp_coop_player_nocollision = {"mp_coop_player_nocollision", "0", FCVAR_SERVER};
cvar_t mp_unduck = {"mp_unduck", "0", FCVAR_SERVER};
cvar_t mp_ar2_mp5 = {"mp_ar2_mp5", "0", FCVAR_SERVER};
cvar_t hud_colorful = {"hud_colorful", "0", FCVAR_SERVER};
cvar_t hud_colorful_speed = {"hud_colorful_speed", "0.35", FCVAR_SERVER};
cvar_t hud_colorful_mode = {"hud_colorful_mode", "0", FCVAR_SERVER};
cvar_t bot_language = {"bot_language", "0", FCVAR_SERVER}; // 0=Chinese, 1=English
}

static void GM_AllowWeapon()
{
    if (CMD_ARGC() < 3)
    {
        ALERT(at_console, "Usage: mp_allow_weapon <weapon_classname> <0|1>\n");
        for (size_t i = 0; i < (sizeof(g_weapons) / sizeof(g_weapons[0])); ++i)
            ALERT(at_console, "%s = %d\n", g_weapons[i].classname, g_weapons[i].enabled ? 1 : 0);
        return;
    }

    for (size_t i = 0; i < (sizeof(g_weapons) / sizeof(g_weapons[0])); ++i)
    {
        if (strcmp(g_weapons[i].classname, CMD_ARGV(1)) == 0)
        {
            g_weapons[i].enabled = atoi(CMD_ARGV(2)) != 0;
            return;
        }
    }
    ALERT(at_error, "Gunmod: unknown weapon classname '%s'\n", CMD_ARGV(1));
}

static void GM_AllowAmmo()
{
    if (CMD_ARGC() < 3)
    {
        ALERT(at_console, "Usage: mp_allow_ammo <ammo_name> <amount>\n");
        for (size_t i = 0; i < (sizeof(g_ammo) / sizeof(g_ammo[0])); ++i)
            ALERT(at_console, "%s = %d\n", g_ammo[i].name, g_ammo[i].amount);
        return;
    }

    for (size_t i = 0; i < (sizeof(g_ammo) / sizeof(g_ammo[0])); ++i)
    {
        if (strcmp(g_ammo[i].name, CMD_ARGV(1)) == 0)
        {
            g_ammo[i].amount = atoi(CMD_ARGV(2));
            if (g_ammo[i].amount < 0)
                g_ammo[i].amount = 0;
            return;
        }
    }
    ALERT(at_error, "Gunmod: unknown ammo name '%s'\n", CMD_ARGV(1));
}

static void GM_LightStyle()
{
    if (CMD_ARGC() != 3)
    {
        ALERT(at_error, "Usage: mp_lightstyle <number> <pattern>\n");
        return;
    }

    const int style = atoi(CMD_ARGV(1));
    if (style < 0 || style > 255)
        return;

    LIGHT_STYLE(style, CMD_ARGV(2));
}

static void GM_CTF()
{
    ALERT(at_console, "[CTFTRACE] GM_CTF entered argc=%d\n", CMD_ARGC());
    if (CMD_ARGC() != 2)
    {
        ALERT(at_console, "Usage: ctf <0|1>\n");
        ALERT(at_console, "ctf 1: enable CTF and restart the current map.\n");
        ALERT(at_console, "ctf 0: disable CTF and restart the current map.\n");
        return;
    }

    const int enabled = atoi(CMD_ARGV(1));
    if (enabled != 0 && enabled != 1)
    {
        ALERT(at_console, "Usage: ctf <0|1>\n");
        return;
    }

    if (enabled)
    {
        if (CVAR_GET_FLOAT("mp_ctf") == 0.0f && !g_bCTFPreviousModeSaved)
        {
            const char* previousDeathmatch = CVAR_GET_STRING("deathmatch");
            const char* previousCoop = CVAR_GET_STRING("coop");
            strncpyEnsureTermination(g_szCTFPreviousDeathmatch,
                previousDeathmatch ? previousDeathmatch : "0");
            strncpyEnsureTermination(g_szCTFPreviousCoop,
                previousCoop ? previousCoop : "0");
            g_bCTFPreviousModeSaved = true;
        }

        CVAR_SET_STRING("mp_ctf", "1");
        // CTF is a team-based deathmatch mode, never a Co-op or story override.
        CVAR_SET_STRING("deathmatch", "1");
        CVAR_SET_STRING("coop", "0");
        GunmodModes_SetActive(GUNMOD_MODE_CTF, true);
    }
    else
    {
        CVAR_SET_STRING("mp_ctf", "0");
        CVAR_SET_STRING("mp_zombie", "0");
        // Do not clear coop here: only restore it when this command actually
        // saved a previous mode. Otherwise ctf 0 must leave native Co-op intact.
        if (g_bCTFPreviousModeSaved)
        {
            CVAR_SET_STRING("deathmatch", g_szCTFPreviousDeathmatch);
            CVAR_SET_STRING("coop", g_szCTFPreviousCoop);
            CVAR_SET_STRING("mp_zombie", "0");
            g_bCTFPreviousModeSaved = false;
            g_szCTFPreviousDeathmatch[0] = '\0';
            g_szCTFPreviousCoop[0] = '\0';
        }
    }

    const char* mapName = gpGlobals ? STRING(gpGlobals->mapname) : nullptr;
    if (!mapName || !mapName[0])
    {
        ALERT(at_console, "Gunmod CTF: mode flag updated; load a map to apply it.\n");
        return;
    }

    char command[128];
    std::snprintf(command, sizeof(command), "changelevel %s\n", mapName);
    ALERT(at_console, "Gunmod CTF: %s; reloading map %s.\n",
        enabled ? "enabled" : "disabled", mapName);
    // Queue the level transition for the normal server command loop.
    // Executing it synchronously from inside this server-command callback can
    // re-enter map shutdown/initialization while the current command stack is
    // still active, freezing the game when CTF is enabled.
    ALERT(at_console, "[CTFTRACE] queue changelevel command: %s", command);
    SERVER_COMMAND(command);
    ALERT(at_console, "[CTFTRACE] changelevel command queued\n");
}

enum
{
    GM_GC_COMMON = 1 << 0,
    GM_GC_TRACKED_EDICTS = 4096
};

static edict_t* g_gcTrackedEntity[GM_GC_TRACKED_EDICTS] = {};
static int g_gcTrackedSerial[GM_GC_TRACKED_EDICTS] = {};
static float g_gcFirstSeen[GM_GC_TRACKED_EDICTS] = {};
static float g_gcNextMaintenance = 0.0f;
static float g_gcNextFullSweep = 0.0f;

// Keep map-placed pickups intact. Player death drops are weaponbox entities,
// so they can be aged and capped independently of normal map weapons/ammo.
static void GM_RunGarbageCollector(int flags, bool automatic = false)
{
    int total = 0;
    int removed = 0;
    int occupied = 0;
    int droppedCount = 0;
    int droppedIndices[GM_GC_TRACKED_EDICTS] = {};
    float droppedTimes[GM_GC_TRACKED_EDICTS] = {};
    const float now = gpGlobals ? gpGlobals->time : 0.0f;

    for (int index = gpGlobals->maxClients + 1; index < gpGlobals->maxEntities; ++index)
    {
        edict_t* ent = g_engfuncs.pfnPEntityOfEntIndex(index);
        if (!ent || ent->free)
            continue;

        ++occupied;
        if (index < gpGlobals->maxClients + 5 || !ent->v.classname)
            continue;

        const char* classname = STRING(ent->v.classname);
        if (!classname || !classname[0])
            continue;

        ++total;
        if (strcmp(classname, "weaponbox") == 0 &&
            index < GM_GC_TRACKED_EDICTS && droppedCount < GM_GC_TRACKED_EDICTS)
        {
            if (g_gcTrackedEntity[index] != ent ||
                g_gcTrackedSerial[index] != ent->serialnumber)
            {
                g_gcTrackedEntity[index] = ent;
                g_gcTrackedSerial[index] = ent->serialnumber;
                g_gcFirstSeen[index] = now;
            }
            droppedIndices[droppedCount] = index;
            droppedTimes[droppedCount] = g_gcFirstSeen[index];
            ++droppedCount;
        }
        else if (index < GM_GC_TRACKED_EDICTS)
        {
            g_gcTrackedEntity[index] = nullptr;
            g_gcTrackedSerial[index] = 0;
            g_gcFirstSeen[index] = 0.0f;
        }

        if (ent->v.flags & FL_KILLME)
            continue;

        // GoldSrc queues player and FakeClient Bot death bodies as
        // "bodyque" entities. Never sweep generic dead entities here:
        // monster_* corpses and their gibs belong to the map/gameplay.
        const bool isPlayerOrBotCorpse =
            strcmp(classname, "bodyque") == 0 &&
            (flags & GM_GC_COMMON) != 0;

        if (isPlayerOrBotCorpse)
        {
            ent->v.flags |= FL_KILLME;
            ++removed;
        }
    }

    const bool entityPressure = occupied >= gpGlobals->maxEntities - 120 ||
        occupied >= (gpGlobals->maxEntities * 85) / 100;
    const int maxDropped = entityPressure
        ? (gpGlobals->maxClients / 2 > 8 ? gpGlobals->maxClients / 2 : 8)
        : (gpGlobals->maxClients > 16 ? gpGlobals->maxClients : 16);
    const float maxDropAge = entityPressure ? 12.0f : 90.0f;

    int remainingDrops = 0;
    for (int i = 0; i < droppedCount; ++i)
    {
        edict_t* ent = g_engfuncs.pfnPEntityOfEntIndex(droppedIndices[i]);
        if (!ent || ent->free || (ent->v.flags & FL_KILLME))
            continue;
        if (now - droppedTimes[i] >= maxDropAge)
        {
            ent->v.flags |= FL_KILLME;
            ++removed;
        }
        else
        {
            ++remainingDrops;
        }
    }

    while (remainingDrops > maxDropped)
    {
        int oldest = -1;
        float oldestTime = now + 1.0f;
        for (int i = 0; i < droppedCount; ++i)
        {
            if (droppedTimes[i] >= oldestTime)
                continue;
            edict_t* ent = g_engfuncs.pfnPEntityOfEntIndex(droppedIndices[i]);
            if (ent && !ent->free && !(ent->v.flags & FL_KILLME))
            {
                oldest = i;
                oldestTime = droppedTimes[i];
            }
        }
        if (oldest < 0)
            break;
        edict_t* ent = g_engfuncs.pfnPEntityOfEntIndex(droppedIndices[oldest]);
        if (ent && !ent->free && !(ent->v.flags & FL_KILLME))
        {
            ent->v.flags |= FL_KILLME;
            ++removed;
        }
        droppedTimes[oldest] = now + 2.0f;
        --remainingDrops;
    }

    if (!automatic || removed > 0)
        ALERT(at_notice, "Gunmod GC: entities %d/%d, death drops %d, marked %d for removal\n",
            occupied, gpGlobals->maxEntities, droppedCount, removed);
}

void GunmodRules_RunMaintenance()
{
    if (!gpGlobals || !g_engfuncs.pfnPEntityOfEntIndex ||
        gpGlobals->time < g_gcNextMaintenance)
        return;

    g_gcNextMaintenance = gpGlobals->time + 5.0f;
    int occupied = 0;
    for (int index = gpGlobals->maxClients + 1; index < gpGlobals->maxEntities; ++index)
    {
        edict_t* ent = g_engfuncs.pfnPEntityOfEntIndex(index);
        if (ent && !ent->free)
            ++occupied;
    }

    const bool entityPressure = occupied >= gpGlobals->maxEntities - 120 ||
        occupied >= (gpGlobals->maxEntities * 85) / 100;
    if (entityPressure || gpGlobals->time >= g_gcNextFullSweep)
    {
        GM_RunGarbageCollector(GM_GC_COMMON, true);
        g_gcNextFullSweep = gpGlobals->time + (entityPressure ? 5.0f : 30.0f);
        if (entityPressure)
            g_gcNextMaintenance = gpGlobals->time + 2.0f;
    }
}

static void GM_RunGarbageCollector_f()
{
    const int mode = CMD_ARGC() > 1 ? atoi(CMD_ARGV(1)) : 0;
    if (mode != 0)
    {
        ALERT(at_console, "Usage: ent_rungc [0]\n");
        return;
    }

    GM_RunGarbageCollector(GM_GC_COMMON);
}

void GunmodRules_RegisterCVars()
{
    GunmodModes_Register();
    extern void GunmodCTF_RegisterCVars();
    GunmodCTF_RegisterCVars();
    GunmodCoop_RegisterCommands();
    static bool registered = false;
    if (registered)
        return;
    registered = true;
    CVAR_REGISTER(&mp_gunmod);
    CVAR_REGISTER(&mp_ctf);
    CVAR_REGISTER(&mp_tolchock);
    CVAR_REGISTER(&mp_gravgun_players);
    CVAR_REGISTER(&mp_semclip);
    CVAR_REGISTER(&mp_coop_noangry);
    CVAR_REGISTER(&mp_coop_checkpoints);
    CVAR_REGISTER(&mp_coop_friendlyfire);
    CVAR_REGISTER(&mp_coop_spawn_nocollision);
    CVAR_REGISTER(&mp_coop_player_nocollision);
    CVAR_REGISTER(&mp_unduck);
    CVAR_REGISTER(&mp_ar2_mp5);
    CVAR_REGISTER(&hud_colorful);
    CVAR_REGISTER(&hud_colorful_speed);
    CVAR_REGISTER(&hud_colorful_mode);
    CVAR_REGISTER(&bot_language);
    // Existing ammo types (including 9mm and 556) remain entirely under
    // Featureful's maxammo.cfg / ModFeatures configuration. Gunmod only
    // registers and configures ammo types that it adds itself.
    g_engfuncs.pfnAddServerCommand("mp_allow_weapon", GM_AllowWeapon);
    g_engfuncs.pfnAddServerCommand("mp_allow_ammo", GM_AllowAmmo);
    g_engfuncs.pfnAddServerCommand("mp_lightstyle", GM_LightStyle);
    g_engfuncs.pfnAddServerCommand("ctf", GM_CTF);
    g_engfuncs.pfnAddServerCommand("ent_rungc", GM_RunGarbageCollector_f);
}

bool GunmodRules_CustomWeaponsEnabled()
{
    return mp_gunmod.value != 0;
}

bool GunmodRules_AR2UsesMP5Ammo()
{
    return mp_ar2_mp5.value != 0;
}

bool GunmodRules_SemClipEnabled()
{
    return mp_semclip.value != 0;
}

bool GunmodRules_CoopNoAngryEnabled()
{
    return mp_coop_noangry.value != 0;
}

bool GunmodRules_CoopCheckpointsEnabled()
{
    return mp_coop_checkpoints.value != 0;
}

bool GunmodRules_CoopFriendlyFireEnabled()
{
    return mp_coop_friendlyfire.value != 0;
}

bool GunmodRules_CoopSpawnNoCollisionEnabled()
{
    return g_pGameRules && g_pGameRules->IsCoOp() &&
        mp_coop_spawn_nocollision.value != 0;
}

bool GunmodRules_CoopPlayerNoCollisionEnabled()
{
    return g_pGameRules && g_pGameRules->IsCoOp() &&
        mp_coop_player_nocollision.value != 0;
}

bool GunmodRules_TolchockEnabled()
{
    return mp_tolchock.value != 0;
}

bool GunmodRules_UseCustomSpawnLoadout()
{
    // In the original Gunmod, mp_gunmod controls custom-weapon precaching,
    // not the multiplayer spawn allow-list. GM_AddWeapons/GM_AddAmmo run
    // for every non-Co-op spawn regardless of this cvar.
    return true;
}

int GunmodRules_GetAllowedWeapons(const char** classnames, int maxCount)
{
    if (!classnames || maxCount <= 0)
        return 0;

    // Featureful builds ItemInfoArray from features/featureful_weapons.cfg.
    // Standard weapons disabled there and non-standard weapons omitted from
    // that file have no registered entry, so this is the authoritative live
    // allow-list for the Infection randomizer. It also automatically includes
    // newly added Gunmod/Featureful weapons without a second static list.
    int count = 0;
    for (int weaponId = 1; weaponId < MAX_WEAPONS && count < maxCount; ++weaponId)
    {
        const ItemInfo& info = CBasePlayerWeapon::ItemInfoArray[weaponId];
        if (!info.pszName || !info.pszName[0])
            continue;
        if (strncmp(info.pszName, "weapon_", 7) != 0)
            continue;

        classnames[count++] = info.pszName;
    }
    return count;
}

void GunmodRules_GiveSpawnLoadout(CBasePlayer* player)
{
    if (!player)
        return;

    // Preserve the original Gunmod DM/CTF allow-list loadout. Infection mode
    // owns its separate randomized role loadout in zombie_mode.cpp.
    for (size_t i = 0; i < (sizeof(g_weapons) / sizeof(g_weapons[0])); ++i)
    {
        if (g_weapons[i].enabled)
            player->GiveNamedItem(g_weapons[i].featurefulClassname);
    }

    for (size_t i = 0; i < (sizeof(g_ammo) / sizeof(g_ammo[0])); ++i)
    {
        if (g_ammo[i].amount > 0)
            player->GiveAmmo(g_ammo[i].amount, g_ammo[i].name);
    }
}


// Called after Featureful's W_Precache on every worldspawn/map transition.
// W_Precache rebuilds ItemInfoArray, so explicitly verify every Gunmod-only
// weapon slot. This only creates temporary precache entities; it never gives
// weapons or ammunition to players and never changes their current ammo.
bool GunmodRules_PrecacheWeapons()
{
    // Restore stock world brightness whenever a non-Zombie mode loads.
    if (!GunmodZombie_IsActive())
        LIGHT_STYLE(0, "m");

    // Load data-driven definitions before map-authored generic entities spawn.
    GunmodEntityRegistry::LoadDefaultFiles();
    // Register server rules for every game mode, including Co-op. The
    // non-Co-op spawn hook is intentionally bypassed by Featureful Co-op.
    GunmodRules_RegisterCVars();

    // These are map-lifetime services, not conditional weapon grants.
    GunmodGateOfBabylon_OnMapTransition();
    GunmodPortalGun_OnMapTransition();

    if (!GunmodRules_CustomWeaponsEnabled())
        return true;

    struct WeaponPrecacheEntry
    {
        const char* classname;
        int weaponId;
    };

    static const WeaponPrecacheEntry weapons[] =
    {
        // Glock is a native Featureful weapon, but it is part of Gunmod's
        // guaranteed deathmatch loadout. Verify its metadata alongside the
        // extension weapons so a missing native registry entry is repaired
        // through the same precache path.
        {"weapon_9mmhandgun", WEAPON_GLOCK},
        {"weapon_gravgun", WEAPON_GRAVGUN},
        {"weapon_ar2", WEAPON_AR2},
        {"weapon_big_cock", WEAPON_BIG_COCK},
        {"weapon_gateofbabylon", WEAPON_GATEOFBABYLON},
        {"weapon_portalgun", WEAPON_PORTALGUN}
    };

    bool success = true;
    for (const WeaponPrecacheEntry& weapon : weapons)
    {
        if (weapon.weaponId <= 0 || weapon.weaponId >= MAX_WEAPONS)
        {
            ALERT(at_error, "Gunmod: invalid weapon ID %d for %s during map precache\n",
                weapon.weaponId, weapon.classname);
            success = false;
            continue;
        }

        ItemInfo& item = CBasePlayerWeapon::ItemInfoArray[weapon.weaponId];
        if (!item.pszName)
        {
            if (!UTIL_PrecacheOtherWeapon(weapon.classname))
            {
                ALERT(at_error, "Gunmod: UTIL_PrecacheOtherWeapon rejected %s (ID %d)\n",
                    weapon.classname, weapon.weaponId);
                success = false;
                continue;
            }
        }

        // Do not silently accept a partially initialized slot. The WeaponList
        // message is generated from this table, so a blank or mismatched entry
        // here directly explains why the weapon is absent from the client's HUD.
        const ItemInfo& verified = CBasePlayerWeapon::ItemInfoArray[weapon.weaponId];
        if (!verified.pszName || verified.iId != weapon.weaponId)
        {
            ALERT(at_error, "Gunmod: invalid WeaponList metadata for %s (ID %d, name %s, stored ID %d)\n",
                weapon.classname, weapon.weaponId,
                verified.pszName ? verified.pszName : "<null>", verified.iId);
            success = false;
        }
        else
        {
            ALERT(at_notice, "Gunmod weapon metadata: %s -> %s (ID %d, slot %d, position %d)\n",
                weapon.classname, verified.pszName, verified.iId,
                verified.iSlot, verified.iPosition);
        }
    }

    return success;
}

namespace
{
struct GunmodHudColorfulSlotState
{
    bool initialized = false;
    bool enabled = false;
    float nextUpdate = 0.0f;
};

GunmodHudColorfulSlotState g_hudColorfulSlots[MAX_CLIENTS];
float g_hudColorfulLastTime = -1.0f;

Color3 GunmodHudColorfulColor(float time, int slot)
{
    float speed = hud_colorful_speed.value;
    if (speed < 0.0f)
        speed = 0.0f;
    if (speed > 5.0f)
        speed = 5.0f;

    const int mode = static_cast<int>(hud_colorful_mode.value);
    const float phase = time * speed;
    const float wave = 0.5f + 0.5f * sinf(phase * 6.28318530718f);
    const float brightness = 0.25f + 0.75f * wave;

    static const int rainbow[6][3] =
    {
        {255, 0, 0}, {255, 255, 0}, {0, 255, 0},
        {0, 255, 255}, {0, 0, 255}, {255, 0, 255}
    };
    static const int gradient[8][3] =
    {
        {255, 40, 40}, {255, 150, 30}, {255, 235, 60}, {70, 230, 90},
        {30, 220, 220}, {45, 100, 255}, {150, 65, 230}, {255, 80, 180}
    };
    // Modes 5-13: red, orange, yellow, green, cyan, blue, purple, pink, grayscale.
    static const int families[9][3] =
    {
        {255, 35, 45}, {255, 125, 25}, {255, 225, 35},
        {35, 210, 75}, {25, 210, 210}, {40, 95, 255},
        {150, 55, 230}, {255, 75, 175}, {255, 255, 255}
    };

    int r = 0, g = 0, b = 0;
    if (mode == 0)
    {
        float p = phase;
        p -= floorf(p / 6.0f) * 6.0f;
        const int segment = static_cast<int>(p);
        const int next = (segment + 1) % 6;
        const float fraction = p - segment;
        r = static_cast<int>(rainbow[segment][0] * (1.0f - fraction) + rainbow[next][0] * fraction);
        g = static_cast<int>(rainbow[segment][1] * (1.0f - fraction) + rainbow[next][1] * fraction);
        b = static_cast<int>(rainbow[segment][2] * (1.0f - fraction) + rainbow[next][2] * fraction);
    }
    else if (mode == 1)
    {
        // Smoothly cycle through the rainbow while independently breathing
        // brightness, combining continuous hue changes with a soft pulse.
        float p = phase;
        p -= floorf(p / 6.0f) * 6.0f;
        const int segment = static_cast<int>(p);
        const int next = (segment + 1) % 6;
        const float fraction = p - segment;
        const float hueR = rainbow[segment][0] * (1.0f - fraction) + rainbow[next][0] * fraction;
        const float hueG = rainbow[segment][1] * (1.0f - fraction) + rainbow[next][1] * fraction;
        const float hueB = rainbow[segment][2] * (1.0f - fraction) + rainbow[next][2] * fraction;
        r = static_cast<int>(hueR * brightness);
        g = static_cast<int>(hueG * brightness);
        b = static_cast<int>(hueB * brightness);
    }
    else if (mode == 2)
    {
        // Independent RGB pulses with phase offsets.
        r = static_cast<int>(255.0f * (0.5f + 0.5f * sinf(phase * 6.28318530718f)));
        g = static_cast<int>(255.0f * (0.5f + 0.5f * sinf((phase - 0.333333f) * 6.28318530718f)));
        b = static_cast<int>(255.0f * (0.5f + 0.5f * sinf((phase - 0.666667f) * 6.28318530718f)));
    }
    else if (mode == 3)
    {
        // Smoothly interpolate through a curated multi-color gradient.
        float p = phase;
        p -= floorf(p / 8.0f) * 8.0f;
        const int segment = static_cast<int>(p);
        const int next = (segment + 1) % 8;
        const float fraction = p - segment;
        r = static_cast<int>(gradient[segment][0] * (1.0f - fraction) + gradient[next][0] * fraction);
        g = static_cast<int>(gradient[segment][1] * (1.0f - fraction) + gradient[next][1] * fraction);
        b = static_cast<int>(gradient[segment][2] * (1.0f - fraction) + gradient[next][2] * fraction);
    }
    else if (mode == 4)
    {
        // Deterministic pseudo-random color changes; each client gets a distinct sequence.
        const unsigned int step = static_cast<unsigned int>(floorf(time * (speed > 0.0f ? speed : 0.1f)));
        unsigned int hash = step * 1664525u + static_cast<unsigned int>(slot + 1) * 1013904223u;
        hash ^= hash >> 16;
        hash *= 2246822519u;
        hash ^= hash >> 13;
        r = 64 + static_cast<int>(hash & 0xBFu);
        g = 64 + static_cast<int>((hash >> 8) & 0xBFu);
        b = 64 + static_cast<int>((hash >> 16) & 0xBFu);
    }
    else if (mode >= 5 && mode <= 13)
    {
        const int family = mode - 5;
        const float level = family == 8 ? brightness : brightness;
        r = static_cast<int>(families[family][0] * level);
        g = static_cast<int>(families[family][1] * level);
        b = static_cast<int>(families[family][2] * level);
    }
    else
    {
        // Unknown mode values safely fall back to the original rainbow mode.
        float p = phase;
        p -= floorf(p / 6.0f) * 6.0f;
        const int segment = static_cast<int>(p);
        const int next = (segment + 1) % 6;
        const float fraction = p - segment;
        r = static_cast<int>(rainbow[segment][0] * (1.0f - fraction) + rainbow[next][0] * fraction);
        g = static_cast<int>(rainbow[segment][1] * (1.0f - fraction) + rainbow[next][1] * fraction);
        b = static_cast<int>(rainbow[segment][2] * (1.0f - fraction) + rainbow[next][2] * fraction);
    }

    return Color3(r, g, b);
}

void GunmodHudColorfulSend(CBasePlayer* player, const Color3& color, bool enabled)
{
    if (!player || !player->pev || !gmsgPlTemplate)
        return;

    const PlayerTemplate* playerTemplate = player->m_playerTemplate;
    const Color3 hudColor = enabled ? color : (playerTemplate ? playerTemplate->hudColor : Color3{});
    const Color3 hudColorNoSuit = enabled ? color : (playerTemplate ? playerTemplate->hudColorNoSuit : Color3{});
    const Color3 hudColorCritical = enabled ? color : (playerTemplate ? playerTemplate->hudColorCritical : Color3{});

    int hudDrawNoSuit = 0;
    if (playerTemplate && !indeterminate(playerTemplate->hudDrawNoSuit))
        hudDrawNoSuit = playerTemplate->hudDrawNoSuit ? 1 : 2;
    if (enabled)
        hudDrawNoSuit |= 0x80;

    MESSAGE_BEGIN(MSG_ONE, gmsgPlTemplate, nullptr, player->pev);
        WRITE_STRING(STRING(player->pev->model));
        WRITE_COLOR(hudColor);
        WRITE_COLOR(hudColorNoSuit);
        WRITE_COLOR(hudColorCritical);
        WRITE_BYTE(hudDrawNoSuit);
    MESSAGE_END();
}
}

void GunmodHudColor_Update(CBasePlayer* player)
{
#ifndef CLIENT_DLL
    if (!player || !player->pev)
        return;

    const int slot = ENTINDEX(player->edict()) - 1;
    if (slot < 0 || slot >= MAX_CLIENTS)
        return;

    if (g_hudColorfulLastTime >= 0.0f && gpGlobals->time < g_hudColorfulLastTime)
    {
        // gpGlobals->time restarts on a map change; force an immediate sync
        // instead of waiting for the previous map's nextUpdate timestamps.
        for (int i = 0; i < MAX_CLIENTS; ++i)
            g_hudColorfulSlots[i].nextUpdate = 0.0f;
    }
    g_hudColorfulLastTime = gpGlobals->time;

    GunmodHudColorfulSlotState& state = g_hudColorfulSlots[slot];
    const bool enabled = hud_colorful.value != 0.0f;

    if (!enabled)
    {
        if (!state.initialized || state.enabled)
        {
            GunmodHudColorfulSend(player, Color3{}, false);
            state.initialized = true;
            state.enabled = false;
        }
        return;
    }

    if (gpGlobals->time < state.nextUpdate)
        return;

    GunmodHudColorfulSend(player, GunmodHudColorfulColor(gpGlobals->time, slot), true);
    state.initialized = true;
    state.enabled = true;
    state.nextUpdate = gpGlobals->time + 0.1f;
#endif
}

void GameDLL_ExtensionPlayerSpawn(CBasePlayer* player)
{
    if (!player)
        return;

    GunmodRules_RegisterCVars();

    // Infection owns its temporary HECU skin. On leaving it, restore the
    // previous user model first; if CTF is the destination, immediately hand
    // control to CTF's team-specific randomizer exactly once. Its cached
    // choice then remains stable through normal deaths and respawns.
    if (!GunmodZombie_IsActive())
    {
        const bool leftInfection = GunmodZombie_RestorePlayerModel(player);
        if (GunmodCTF_IsActive() && leftInfection)
            GunmodCTF_RefreshPlayerModel(player, true);
    }

    // Zombie Infection alone owns the randomized five-weapon human loadout
    // and the infected crowbar-only loadout. Do not leak either into DM/CTF.
    if (GunmodZombie_IsActive())
    {
        GunmodZombie_GiveSpawnLoadout(player);
        player->m_fKnownItem = false;
        return;
    }

    // Preserve the original non-Co-op multiplayer inventory and HEV behavior.
    GunmodRules_GiveSpawnLoadout(player);
    player->SetJustSuit();

    // Featureful sends the complete WeaponList only while m_fKnownItem is
    // false. The first client-data update can happen before this spawn hook.
    player->m_fKnownItem = false;
}


void GameDLL_ExtensionPlayerRestore(CBasePlayer* player)
{
#ifndef CLIENT_DLL
    if (!player)
        return;
    // Run after Featureful RenewItems() has reattached the restored inventory.
    // Re-resolve AR2 ammo slots against this map's registry and rebuild Gate
    // spawners only after the owner/player pointers are valid.
    GunmodAR2_OnPlayerRestore(player);
    GunmodGateOfBabylon_OnPlayerRestore(player);
#endif
}

bool GunmodHUD_AreTeammates(CBasePlayer* viewer, CBasePlayer* target)
{
    if (!viewer || !target || viewer == target ||
        !viewer->pev || !target->pev || !g_pGameRules)
        return false;

    const bool viewerIsPlayer = viewer->IsPlayer() ||
        (viewer->pev->flags & (FL_CLIENT | FL_FAKECLIENT)) != 0;
    const bool targetIsPlayer = target->IsPlayer() ||
        (target->pev->flags & (FL_CLIENT | FL_FAKECLIENT)) != 0;
    if (!viewerIsPlayer || !targetIsPlayer)
        return false;

    // Infection has two independent teams. Use its explicit role state
    // rather than falling through to generic Featureful relationship rules.
    if (GunmodZombie_IsActive())
        return GunmodZombie_AreTeammates(viewer, target);

    // Co-op is a single team: every connected player is an ally.
    if (GunmodModes_CoopEnabled())
        return true;

    // CTF has its own fixed team table. Use it directly rather than relying
    // on generic GameRules relationship state during team assignment/spawn.
    if (GunmodCTF_IsActive())
    {
        const int viewerTeam = GunmodCTF_GetPlayerTeamIndex(viewer);
        return viewerTeam >= 0 && viewerTeam == GunmodCTF_GetPlayerTeamIndex(target);
    }

    // Other teamplay modes use their explicit team names where available.
    if (g_pGameRules->IsTeamplay() &&
        viewer->m_szTeamName[0] && target->m_szTeamName[0])
        return !stricmp(viewer->m_szTeamName, target->m_szTeamName);

    return g_pGameRules->PlayerRelationship(viewer, target) == GR_TEAMMATE;
}

int GunmodBotLanguageMode() { return bot_language.value == 1.0f ? 1 : 0; }
