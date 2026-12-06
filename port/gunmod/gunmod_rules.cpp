#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "game.h"
#include "gunmod_rules.h"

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
    {"weapon_gravgun", "weapon_gravgun", false},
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
    {"weapon_big_cock", "weapon_big_cock", false}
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
        ALERT(at_error, "Usage: mp_lightstyle <number> <pattern>\\n");
        return;
    }

    const int style = atoi(CMD_ARGV(1));
    if (style < 0 || style > 256)
        return;

    LIGHT_STYLE(style, CMD_ARGV(2));
}

void GunmodRules_RegisterCVars()
{
    CVAR_REGISTER(&mp_gunmod);
    CVAR_REGISTER(&mp_tolchock);
    // Big Cock uses the shared 9mm ammo pool with the original five-times carry cap.
    g_modFeatures.SetMaxAmmo("9mm", 1250);
    g_engfuncs.pfnAddServerCommand("mp_allow_weapon", GM_AllowWeapon);
    g_engfuncs.pfnAddServerCommand("mp_allow_ammo", GM_AllowAmmo);
    g_engfuncs.pfnAddServerCommand("mp_lightstyle", GM_LightStyle);
}

bool GunmodRules_CustomWeaponsEnabled()
{
    return mp_gunmod.value != 0;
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

void GunmodRules_GiveSpawnLoadout(CBasePlayer* player)
{
    if (!player)
        return;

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
