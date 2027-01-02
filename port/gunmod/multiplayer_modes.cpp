#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "multiplayer_modes.h"
#include <cstdio>
#include <cstdlib>

namespace
{
cvar_t mp_zombie = {"mp_zombie", "0", FCVAR_SERVER};
cvar_t mp_gunmod_coop = {"mp_gunmod_coop", "0", FCVAR_SERVER};
bool g_registered = false;
bool g_haveSnapshot = false;
int g_previousCoop = 0;
int g_previousCTF = 0;
int g_previousZombie = 0;
// A runtime Co-op toggle must survive game.cfg and the previous map's
// transition snapshot until InstallGameRules has selected the new rules.
bool g_pendingCoopApply = false;
int g_pendingCoopValue = 0;

int ReadModeValue(const char* name)
{
    return CVAR_GET_FLOAT(name) != 0.0f ? 1 : 0;
}

void WriteModeValues(GunmodMultiplayerMode mode)
{
    CVAR_SET_STRING("coop", mode == GUNMOD_MODE_COOP ? "1" : "0");
    CVAR_SET_STRING("mp_ctf", mode == GUNMOD_MODE_CTF ? "1" : "0");
    CVAR_SET_STRING("mp_zombie", mode == GUNMOD_MODE_ZOMBIE ? "1" : "0");
    // Persistent mirror: game.cfg and GameDLL reload paths can reset native coop.
    CVAR_SET_STRING("mp_gunmod_coop", mode == GUNMOD_MODE_COOP ? "1" : "0");

    if (mode == GUNMOD_MODE_COOP)
        CVAR_SET_STRING("deathmatch", "0");
    else if (mode == GUNMOD_MODE_CTF || mode == GUNMOD_MODE_ZOMBIE)
        CVAR_SET_STRING("deathmatch", "1");
}

void GM_Zombie()
{
    if (CMD_ARGC() != 2)
    {
        ALERT(at_console, "Usage: zombie <0|1>\n");
        return;
    }

    const int enabled = atoi(CMD_ARGV(1));
    if (enabled != 0 && enabled != 1)
    {
        ALERT(at_console, "Usage: zombie <0|1>\n");
        return;
    }

    GunmodModes_SetActive(GUNMOD_MODE_ZOMBIE, enabled != 0);
    const char* mapName = gpGlobals ? STRING(gpGlobals->mapname) : nullptr;
    if (!mapName || !mapName[0])
    {
        ALERT(at_console, "Gunmod Zombie: mode flag updated; load a map to apply it.\n");
        return;
    }

    char command[128];
    std::snprintf(command, sizeof(command), "changelevel %s\n", mapName);
    ALERT(at_console, "Gunmod Zombie: %s; reloading map %s.\n",
        enabled ? "enabled" : "disabled", mapName);
    SERVER_COMMAND(command);
}

GunmodMultiplayerMode DetectNewlyEnabledMode(int coop, int ctf, int zombie)
{
    const bool newCoop = coop && !g_previousCoop;
    const bool newCTF = ctf && !g_previousCTF;
    const bool newZombie = zombie && !g_previousZombie;

    // If a single mode was enabled since the last server frame, that mode
    // wins even if a stale mode flag is still set. Simultaneous changes are
    // resolved deterministically rather than leaving two modes active.
    const int changes = (newCoop ? 1 : 0) + (newCTF ? 1 : 0) + (newZombie ? 1 : 0);
    if (changes == 1)
    {
        if (newZombie) return GUNMOD_MODE_ZOMBIE;
        if (newCTF) return GUNMOD_MODE_CTF;
        return GUNMOD_MODE_COOP;
    }
    if (newZombie) return GUNMOD_MODE_ZOMBIE;
    if (newCTF) return GUNMOD_MODE_CTF;
    if (newCoop) return GUNMOD_MODE_COOP;
    return GUNMOD_MODE_NONE;
}

void SaveSnapshot(int coop, int ctf, int zombie)
{
    g_previousCoop = coop;
    g_previousCTF = ctf;
    g_previousZombie = zombie;
    g_haveSnapshot = true;
}
}

void GunmodModes_Register()
{
    if (g_registered)
        return;
    g_registered = true;
    CVAR_REGISTER(&mp_zombie);
    CVAR_REGISTER(&mp_gunmod_coop);
    g_engfuncs.pfnAddServerCommand("zombie", GM_Zombie);
}

void GunmodModes_SetActive(GunmodMultiplayerMode mode, bool enabled)
{
    if (mode == GUNMOD_MODE_NONE)
        return;
    if (!enabled)
    {
        if (mode == GUNMOD_MODE_COOP)
            CVAR_SET_STRING("coop", "0");
        else if (mode == GUNMOD_MODE_CTF)
            CVAR_SET_STRING("mp_ctf", "0");
        else if (mode == GUNMOD_MODE_ZOMBIE)
            CVAR_SET_STRING("mp_zombie", "0");

        SaveSnapshot(ReadModeValue("coop"), ReadModeValue("mp_ctf"),
            ReadModeValue("mp_zombie"));
        return;
    }

    WriteModeValues(mode);
    SaveSnapshot(ReadModeValue("coop"), ReadModeValue("mp_ctf"),
        ReadModeValue("mp_zombie"));
}

void GunmodModes_ApplyPendingBeforeGameRules()
{
    if (!g_registered || !gpGlobals)
        return;

    int coop = ReadModeValue("coop");
    int ctf = ReadModeValue("mp_ctf");
    int zombie = ReadModeValue("mp_zombie");

    // A runtime request must override values restored from game.cfg and the
    // old map's transition snapshot. This runs only inside InstallGameRules,
    // after those restores and immediately before native rules selection.
    if (g_pendingCoopApply)
    {
        coop = g_pendingCoopValue;
        CVAR_SET_STRING("mp_gunmod_coop", coop ? "1" : "0");
        if (coop)
        {
            CVAR_SET_STRING("coop", "1");
            CVAR_SET_STRING("mp_ctf", "0");
            CVAR_SET_STRING("mp_zombie", "0");
            ctf = zombie = 0;
        }
        else
        {
            CVAR_SET_STRING("coop", "0");
        }
        g_pendingCoopApply = false;
    }

    // Recover Co-op even if game.cfg reset the native CVar or the GameDLL
    // was reloaded. CTF/Zombie always take priority over this persistent flag.
    if (ctf || zombie)
    {
        CVAR_SET_STRING("mp_gunmod_coop", "0");
        coop = 0;
    }
    else if (ReadModeValue("mp_gunmod_coop"))
    {
        coop = 1;
    }

    if (coop && !ctf && !zombie)
    {
        CVAR_SET_STRING("coop", "1");
        CVAR_SET_STRING("deathmatch", "0");
        gpGlobals->coop = 1;
        gpGlobals->deathmatch = 0;
    }
    else if (ctf || zombie)
    {
        CVAR_SET_STRING("coop", "0");
        CVAR_SET_STRING("deathmatch", "1");
        gpGlobals->coop = 0;
        gpGlobals->deathmatch = 1;
    }
    else
    {
        gpGlobals->coop = 0;
        gpGlobals->deathmatch = ReadModeValue("deathmatch");
    }

    SaveSnapshot(ReadModeValue("coop"), ReadModeValue("mp_ctf"),
        ReadModeValue("mp_zombie"));
}

void GunmodModes_EnforceExclusive()
{
    if (!g_registered || !gpGlobals || g_pendingCoopApply)
        return;

    const int coop = ReadModeValue("coop");
    const int ctf = ReadModeValue("mp_ctf");
    const int zombie = ReadModeValue("mp_zombie");
    // Native "coop 1" is a CVar write rather than a registered server
    // command. Detect runtime transitions so they can be applied exactly
    // like the explicit CTF/Zombie commands.
    const bool coopChangedAtRuntime = g_haveSnapshot && coop != g_previousCoop;
    const int activeCount = coop + ctf + zombie;

    if (!g_haveSnapshot)
    {
        SaveSnapshot(coop, ctf, zombie);
        if (coop && !ctf && !zombie)
            CVAR_SET_STRING("mp_gunmod_coop", "1");
        else if (ctf || zombie)
            CVAR_SET_STRING("mp_gunmod_coop", "0");
        if (activeCount > 1)
        {
            GunmodMultiplayerMode selected = zombie ? GUNMOD_MODE_ZOMBIE :
                (ctf ? GUNMOD_MODE_CTF : GUNMOD_MODE_COOP);
            WriteModeValues(selected);
            SaveSnapshot(ReadModeValue("coop"), ReadModeValue("mp_ctf"),
                ReadModeValue("mp_zombie"));
        }
        return;
    }

    if (activeCount > 1)
    {
        GunmodMultiplayerMode selected = DetectNewlyEnabledMode(coop, ctf, zombie);
        if (selected == GUNMOD_MODE_NONE)
            selected = zombie ? GUNMOD_MODE_ZOMBIE :
                (ctf ? GUNMOD_MODE_CTF : GUNMOD_MODE_COOP);
        WriteModeValues(selected);
    }

    if (coopChangedAtRuntime)
    {
        CVAR_SET_STRING("mp_gunmod_coop", coop ? "1" : "0");
        g_pendingCoopApply = true;
        g_pendingCoopValue = ReadModeValue("coop");

        const char* mapName = STRING(gpGlobals->mapname);
        if (mapName && mapName[0])
        {
            char command[128];
            std::snprintf(command, sizeof(command), "changelevel %s\n", mapName);
            ALERT(at_console, "Gunmod Co-op: %s; reloading map %s.\n",
                ReadModeValue("coop") ? "enabled" : "disabled", mapName);
            SERVER_COMMAND(command);
        }
        else
        {
            ALERT(at_console, "Gunmod Co-op: mode flag updated; load a map to apply it.\n");
        }
    }

    SaveSnapshot(ReadModeValue("coop"), ReadModeValue("mp_ctf"),
        ReadModeValue("mp_zombie"));
}

bool GunmodModes_ZombieEnabled()
{
    return ReadModeValue("mp_zombie") != 0;
}
