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
cvar_t mp_gunmod_modes_initialized = {"mp_gunmod_modes_initialized", "0", FCVAR_SERVER};
bool g_registered = false;
bool g_haveSnapshot = false;
int g_previousNativeCoop = 0;
int g_previousCoop = 0;
int g_previousCTF = 0;
int g_previousZombie = 0;
bool g_requestedCoopCaptured = false;
int g_requestedCoopBeforeGameConfig = 0;

int ReadModeValue(const char* name)
{
    return CVAR_GET_FLOAT(name) != 0.0f ? 1 : 0;
}

void SaveSnapshot(int nativeCoop, int coop, int ctf, int zombie)
{
    g_previousNativeCoop = nativeCoop;
    g_previousCoop = coop;
    g_previousCTF = ctf;
    g_previousZombie = zombie;
    g_haveSnapshot = true;
}

void WriteModeValues(GunmodMultiplayerMode mode)
{
    const bool coop = mode == GUNMOD_MODE_COOP;
    const bool ctf = mode == GUNMOD_MODE_CTF;
    const bool zombie = mode == GUNMOD_MODE_ZOMBIE;

    // coop remains the public console switch, but GameRules selection and
    // runtime behavior are owned by mp_gunmod_coop, not Featureful's selector.
    CVAR_SET_STRING("coop", coop ? "1" : "0");
    CVAR_SET_STRING("mp_gunmod_coop", coop ? "1" : "0");
    CVAR_SET_STRING("mp_ctf", ctf ? "1" : "0");
    CVAR_SET_STRING("mp_zombie", zombie ? "1" : "0");
    CVAR_SET_STRING("deathmatch", (ctf || zombie) ? "1" : "0");
}

GunmodMultiplayerMode DetectNewlyEnabledMode(int coop, int ctf, int zombie)
{
    const bool newCoop = coop && !g_previousCoop;
    const bool newCTF = ctf && !g_previousCTF;
    const bool newZombie = zombie && !g_previousZombie;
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

void QueueCurrentMapRestart(const char* modeName, bool enabled)
{
    if (!gpGlobals)
        return;
    const char* mapName = STRING(gpGlobals->mapname);
    if (!mapName || !mapName[0])
    {
        ALERT(at_console, "Gunmod %s: mode flag updated; load a map to apply it.\n", modeName);
        return;
    }

    char command[128];
    std::snprintf(command, sizeof(command), "changelevel %s\n", mapName);
    ALERT(at_console, "Gunmod %s: %s; reloading map %s.\n",
        modeName, enabled ? "enabled" : "disabled", mapName);
    SERVER_COMMAND(command);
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
    QueueCurrentMapRestart("Zombie", enabled != 0);
}
}

void GunmodModes_Register()
{
    if (g_registered)
        return;
    g_registered = true;
    CVAR_REGISTER(&mp_zombie);
    CVAR_REGISTER(&mp_gunmod_coop);
    CVAR_REGISTER(&mp_gunmod_modes_initialized);
    g_engfuncs.pfnAddServerCommand("zombie", GM_Zombie);
}

void GunmodModes_SetActive(GunmodMultiplayerMode mode, bool enabled)
{
    if (mode == GUNMOD_MODE_NONE)
        return;

    if (!enabled)
    {
        if (mode == GUNMOD_MODE_COOP)
        {
            CVAR_SET_STRING("coop", "0");
            CVAR_SET_STRING("mp_gunmod_coop", "0");
        }
        else if (mode == GUNMOD_MODE_CTF)
            CVAR_SET_STRING("mp_ctf", "0");
        else if (mode == GUNMOD_MODE_ZOMBIE)
            CVAR_SET_STRING("mp_zombie", "0");
    }
    else
    {
        WriteModeValues(mode);
    }

    SaveSnapshot(ReadModeValue("coop"), ReadModeValue("mp_gunmod_coop"),
        ReadModeValue("mp_ctf"), ReadModeValue("mp_zombie"));
}

void GunmodModes_CaptureRequestedCoop()
{
    // Featureful executes game.cfg inside InstallGameRules(). Capture the
    // requested coop CVar before that config can overwrite it.
    g_requestedCoopBeforeGameConfig = ReadModeValue("coop");
    g_requestedCoopCaptured = true;
}

void GunmodModes_ApplyPendingBeforeGameRules()
{
    if (!g_registered || !gpGlobals)
        return;

    const bool hadCapturedCoopRequest = g_requestedCoopCaptured;
    int nativeCoop = hadCapturedCoopRequest
        ? g_requestedCoopBeforeGameConfig : ReadModeValue("coop");
    g_requestedCoopCaptured = false;
    int ctf = ReadModeValue("mp_ctf");
    int zombie = ReadModeValue("mp_zombie");
    int coop = ReadModeValue("mp_gunmod_coop");

    // The coordinator captures the public coop CVar before Featureful runs
    // game.cfg. That captured request must be consumed on EVERY GameRules
    // installation; limiting it to the first map leaves later coop 1/0 changes
    // ignored after mp_gunmod_modes_initialized has become 1.
    if (hadCapturedCoopRequest)
    {
        coop = nativeCoop;
        CVAR_SET_STRING("mp_gunmod_modes_initialized", "1");
    }
    else if (!ReadModeValue("mp_gunmod_modes_initialized") && nativeCoop)
    {
        coop = 1;
        CVAR_SET_STRING("mp_gunmod_modes_initialized", "1");
    }
    if (ctf || zombie)
        coop = 0;

    ALERT(at_console, "[GunmodMode] captured coop=%d; selected coop=%d ctf=%d zombie=%d\\n",
        nativeCoop, coop, ctf, zombie);

    CVAR_SET_STRING("mp_gunmod_coop", coop ? "1" : "0");
    CVAR_SET_STRING("coop", coop ? "1" : "0");

    // The Gunmod factory is selected independently by mp_gunmod_coop.
    // Keep the engine Co-op runtime flag synchronized: inherited Featureful
    // routines use gpGlobals->coop to select spawn, movement and rule paths.
    gpGlobals->coop = coop ? 1 : 0;
    if (coop)
    {
        CVAR_SET_STRING("deathmatch", "0");
        gpGlobals->deathmatch = 0;
    }
    else if (ctf || zombie)
    {
        CVAR_SET_STRING("deathmatch", "1");
        gpGlobals->deathmatch = 1;
    }
    else
    {
        gpGlobals->deathmatch = ReadModeValue("deathmatch");
    }

    SaveSnapshot(ReadModeValue("coop"), coop, ctf, zombie);
}

void GunmodModes_EnforceExclusive()
{
    if (!g_registered || !gpGlobals)
        return;

    const int nativeCoop = ReadModeValue("coop");
    int coop = ReadModeValue("mp_gunmod_coop");
    int ctf = ReadModeValue("mp_ctf");
    int zombie = ReadModeValue("mp_zombie");

    if (!g_haveSnapshot)
    {
        if (nativeCoop && !ctf && !zombie)
            coop = 1;
        if (ctf || zombie)
            coop = 0;
        CVAR_SET_STRING("mp_gunmod_coop", coop ? "1" : "0");

        if (coop + ctf + zombie > 1)
        {
            GunmodMultiplayerMode selected = zombie ? GUNMOD_MODE_ZOMBIE :
                (ctf ? GUNMOD_MODE_CTF : GUNMOD_MODE_COOP);
            WriteModeValues(selected);
            coop = ReadModeValue("mp_gunmod_coop");
            ctf = ReadModeValue("mp_ctf");
            zombie = ReadModeValue("mp_zombie");
        }
        SaveSnapshot(nativeCoop, coop, ctf, zombie);
        return;
    }

    const bool coopCommandChanged = nativeCoop != g_previousNativeCoop;
    if (coopCommandChanged)
    {
        coop = nativeCoop;
        CVAR_SET_STRING("mp_gunmod_coop", coop ? "1" : "0");
        if (coop)
        {
            CVAR_SET_STRING("mp_ctf", "0");
            CVAR_SET_STRING("mp_zombie", "0");
            CVAR_SET_STRING("deathmatch", "0");
            ctf = zombie = 0;
        }
        else if (!ctf && !zombie)
        {
            const bool multiplayerServer = gpGlobals->maxClients > 1;
            CVAR_SET_STRING("deathmatch", multiplayerServer ? "1" : "0");
        }

        // Match CTF/Zombie: one queued changelevel applies the selected
        // standalone GameRules. No pending state is injected into Featureful.
        QueueCurrentMapRestart("Co-op", coop != 0);
    }

    coop = ReadModeValue("mp_gunmod_coop");
    ctf = ReadModeValue("mp_ctf");
    zombie = ReadModeValue("mp_zombie");
    if (coop + ctf + zombie > 1)
    {
        GunmodMultiplayerMode selected = DetectNewlyEnabledMode(coop, ctf, zombie);
        if (selected == GUNMOD_MODE_NONE)
            selected = zombie ? GUNMOD_MODE_ZOMBIE :
                (ctf ? GUNMOD_MODE_CTF : GUNMOD_MODE_COOP);
        WriteModeValues(selected);
        coop = ReadModeValue("mp_gunmod_coop");
        ctf = ReadModeValue("mp_ctf");
        zombie = ReadModeValue("mp_zombie");
    }

    SaveSnapshot(ReadModeValue("coop"), coop, ctf, zombie);
}

bool GunmodModes_ZombieEnabled()
{
    return ReadModeValue("mp_zombie") != 0;
}

bool GunmodModes_CoopEnabled()
{
    return ReadModeValue("mp_gunmod_coop") != 0;
}
