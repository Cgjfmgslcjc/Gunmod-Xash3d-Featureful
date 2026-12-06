#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "gunmod_rules.h"

namespace
{
struct GunmodWeaponRule
{
    const char* classname;
    bool enabled;
};

struct GunmodAmmoRule
{
    const char* name;
    int amount;
};

GunmodWeaponRule g_weapons[] =
{
    {"weapon_crowbar", true},
    {"weapon_knife", false},
    {"weapon_gravgun", false},
    {"weapon_glock", true},
    {"weapon_python", false},
    {"weapon_mp5", false},
    {"weapon_shotgun", false},
    {"weapon_crossbow", false},
    {"weapon_ar2", false},
    {"weapon_m249", false},
    {"weapon_rpg", false},
    {"weapon_gauss", false},
    {"weapon_egon", false},
    {"weapon_hornetgun", false},
    {"weapon_displacer", false},
    {"weapon_handgrenade", false},
    {"weapon_satchel", false},
    {"weapon_tripmine", false},
    {"weapon_snark", false},
    {"weapon_shockrifle", false},
    {"weapon_big_cock", false}
};

GunmodAmmoRule g_ammo[] =
{
    {"AR2", 0},
    {"9mm", 68},
    {"rockets", 0},
    {"uranium", 0},
    {"bolts", 0},
    {"357", 0},
    {"556", 0},
    {"ARgrenades", 0},
    {"AR2grenades", 0},
    {"buckshot", 0}
};

cvar_t mp_gunmod = {"mp_gunmod", "1", FCVAR_SERVER};
cvar_t mp_tolchock = {"mp_tolchock", "0", FCVAR_SERVER};
}

static void GM_AllowWeapon()
{
    if (CMD_ARGC() < 3)
    {
        ALERT(at_console, "Usage: mp_allow_weapon <weapon_classname> <0|1>\n");
        for (size_t i = 0; i < ARRAYSIZE(g_weapons); ++i)
            ALERT(at_console, "%s = %d\n", g_weapons[i].classname, g_weapons[i].enabled ? 1 : 0);
        return;
    }

    for (size_t i = 0; i < ARRAYSIZE(g_weapons); ++i)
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
        for (size_t i = 0; i < ARRAYSIZE(g_ammo); ++i)
            ALERT(at_console, "%s = %d\n", g_ammo[i].name, g_ammo[i].amount);
        return;
    }

    for (size_t i = 0; i < ARRAYSIZE(g_ammo); ++i)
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

void GunmodRules_RegisterCVars()
{
    CVAR_REGISTER(&mp_gunmod);
    CVAR_REGISTER(&mp_tolchock);
    g_engfuncs.pfnAddServerCommand("mp_allow_weapon", GM_AllowWeapon);
    g_engfuncs.pfnAddServerCommand("mp_allow_ammo", GM_AllowAmmo);
}

bool GunmodRules_UseCustomSpawnLoadout()
{
    return mp_gunmod.value != 0;
}

void GunmodRules_GiveSpawnLoadout(CBasePlayer* player)
{
    if (!player)
        return;

    for (size_t i = 0; i < ARRAYSIZE(g_weapons); ++i)
    {
        if (g_weapons[i].enabled)
            player->GiveNamedItem(g_weapons[i].classname);
    }

    for (size_t i = 0; i < ARRAYSIZE(g_ammo); ++i)
    {
        if (g_ammo[i].amount > 0)
            player->GiveAmmo(g_ammo[i].amount, g_ammo[i].name);
    }
}
