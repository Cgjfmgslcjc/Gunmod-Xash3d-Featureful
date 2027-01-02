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
bool g_coopRestoreAfterLoad = false;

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

    // Initialize from the public CVar once, then keep the persistent mode
    // across map loads. However, a captured explicit "coop 1" request must
    // always be accepted, even after initialization; otherwise game.cfg can
    // erase the request before the runtime frame observer sees it.
    // Captured "coop 0" is not imported here after initialization because
    // Featureful/game.cfg may reset the native CVar during a map transition.
    // A live manual coop 0 is handled by GunmodModes_EnforceExclusive().
    if (!ReadModeValue("mp_gunmod_modes_initialized"))
    {
        if (hadCapturedCoopRequest)
            coop = nativeCoop;
        else if (nativeCoop)
            coop = 1;
        CVAR_SET_STRING("mp_gunmod_modes_initialized", "1");
    }
    else if (hadCapturedCoopRequest && nativeCoop && !ctf && !zombie)
    {
        coop = 1;
    }
    if (ctf || zombie)
        coop = 0;

    ALERT(at_console, "[GunmodMode] captured coop=%d; selected coop=%d ctf=%d zombie=%d\\n",
        nativeCoop, coop, ctf, zombie);

    CVAR_SET_STRING("mp_gunmod_coop", coop ? "1" : "0");
    CVAR_SET_STRING("coop", coop ? "1" : "0");

    // Reassert both public and engine state from the persistent mode value
    // after game.cfg and transition restoration, without scheduling a restart.
    // This runs before GameRules selection, so the new map starts in Co-op.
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
    // Reassert Co-op once more on the first server frame, after map entities
    // and all startup processing have completed. This is a CVar/global write,
    // never a map restart.
    g_coopRestoreAfterLoad = coop != 0;
}

void GunmodModes_CompleteMapLoad()
{
    if (!g_registered || !gpGlobals || !g_coopRestoreAfterLoad)
        return;

    g_coopRestoreAfterLoad = false;

    // If the player manually changed coop during loading, leave that request
    // for the normal runtime-change handler instead of overriding it.
    if (ReadModeValue("coop") != g_previousNativeCoop)
        return;

    if (!ReadModeValue("mp_gunmod_coop"))
        return;

    CVAR_SET_STRING("coop", "1");
    CVAR_SET_STRING("deathmatch", "0");
    gpGlobals->coop = 1;
    gpGlobals->deathmatch = 0;
    SaveSnapshot(1, 1, ReadModeValue("mp_ctf"), ReadModeValue("mp_zombie"));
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
