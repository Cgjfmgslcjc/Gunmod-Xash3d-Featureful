#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "gamerules.h"
#include "teamplay_gamerules.h"
#include "ctf_mode.h"
#include "ctf_entities.h"

#include <cstring>

namespace
{
cvar_t mp_ctf_scorelimit = {"mp_ctf_scorelimit", "5", FCVAR_SERVER};
bool g_bCTFTeamListSaved = false;
bool g_bCTFActiveRules = false;
char g_szCTFPreviousTeamList[512] = {};
int g_iPreviousTeamplay = 0;

void RegisterCTFCVars()
{
    static bool registered = false;
    if (registered)
        return;
    registered = true;
    CVAR_REGISTER(&mp_ctf_scorelimit);
}
}

namespace
{
const char* const kCTFTeams[2] = {"Black Mesa", "Opposing Force"};
}

class CGunmodCTFGameRules : public CHalfLifeTeamplay
{
public:
    CGunmodCTFGameRules()
    {
        // CHalfLifeTeamplay builds its team table in its constructor.
        // The factory sets teamlist before construction.
        ALERT(at_console, "Gunmod CTF: two-team rules initialized.\n");
    }

    bool IsMultiplayer() override { return true; }
    bool IsDeathmatch() override { return true; }
    bool IsCoOp() override { return false; }
    bool IsTeamplay() override { return true; }
    const char* GetGameDescription() override { return "Gunmod CTF"; }

    void ChangePlayerTeam(CBasePlayer* player, const char* teamName, bool kill, bool gib) override
    {
        if (!player)
            return;

        // Featureful may pass a null/empty team name when moving a player to
        // spectator. Preserve that native path, but never let a spectator
        // retain a CTF flag.
        if (!teamName || !teamName[0])
        {
            GunmodCTF_DropPlayerFlag(player);
            CHalfLifeTeamplay::ChangePlayerTeam(player, teamName, kill, gib);
            return;
        }

        const int requestedTeam = !stricmp(teamName, kCTFTeams[0]) ? 1 :
            !stricmp(teamName, kCTFTeams[1]) ? 2 : 0;
        if (!requestedTeam)
            return;

        // A player changing sides must not carry the previous team's flag.
        GunmodCTF_DropPlayerFlag(player);
        CHalfLifeTeamplay::ChangePlayerTeam(player, teamName, kill, gib);
        const char* model = !stricmp(teamName, kCTFTeams[0]) ? "gordon" : "hgrunt";
        g_engfuncs.pfnSetClientKeyValue(player->entindex(),
            g_engfuncs.pfnGetInfoKeyBuffer(player->edict()), "model", model);
        g_engfuncs.pfnSetClientKeyValue(player->entindex(),
            g_engfuncs.pfnGetInfoKeyBuffer(player->edict()), "team", teamName);
    }

    void ClientUserInfoChanged(CBasePlayer* player, char* info) override
    {
        if (!player || !info)
            return;
        const char* model = !stricmp(player->m_szTeamName, kCTFTeams[0]) ? "gordon" : "hgrunt";
        g_engfuncs.pfnSetClientKeyValue(player->entindex(),
            g_engfuncs.pfnGetInfoKeyBuffer(player->edict()), "model", model);
        g_engfuncs.pfnSetClientKeyValue(player->entindex(),
            g_engfuncs.pfnGetInfoKeyBuffer(player->edict()), "team", player->m_szTeamName);
        player->SetPrefsFromUserinfo(info);
    }

    const char* SetDefaultPlayerTeam(CBasePlayer* player) override
    {
        if (!player)
            return "";

        int counts[2] = {0, 0};
        for (int i = 1; i <= gpGlobals->maxClients; ++i)
        {
            CBasePlayer* other = static_cast<CBasePlayer*>(UTIL_PlayerByIndex(i));
            if (!other || other == player || !other->IsNetClient())
                continue;
            if (!stricmp(other->m_szTeamName, kCTFTeams[0]))
                ++counts[0];
            else if (!stricmp(other->m_szTeamName, kCTFTeams[1]))
                ++counts[1];
        }

        const int team = counts[0] <= counts[1] ? 0 : 1;
        // Use the normal team-change path so userinfo, player model and
        // TeamInfo/ScoreInfo synchronization are applied for first-time joins.
        ChangePlayerTeam(player, kCTFTeams[team], false, false);
        return player->m_szTeamName;
    }

    void InitHUD(CBasePlayer* player) override
    {
        CHalfLifeTeamplay::InitHUD(player);
        GunmodCTF_SendState(player);
    }

    edict_t* GetPlayerSpawnSpot(CBasePlayer* player) override
    {
        edict_t* spot = GunmodCTF_FindTeamSpawn(player);
        if (!spot)
            return CHalfLifeTeamplay::GetPlayerSpawnSpot(player);

        player->pev->origin = spot->v.origin + Vector(0, 0, 1);
        player->pev->v_angle = g_vecZero;
        player->pev->velocity = g_vecZero;
        player->pev->angles = spot->v.angles;
        player->pev->punchangle = g_vecZero;
        player->pev->fixangle = 1;
        if (spot->v.target)
            FireTargets(STRING(spot->v.target), player, player);
        return spot;
    }

    void PlayerSpawn(CBasePlayer* player) override
    {
        GunmodCTF_DropPlayerFlag(player);
        CHalfLifeTeamplay::PlayerSpawn(player);
    }

    void PlayerKilled(CBasePlayer* victim, entvars_t* killer, entvars_t* inflictor) override
    {
        GunmodCTF_DropPlayerFlag(victim);
        CHalfLifeTeamplay::PlayerKilled(victim, killer, inflictor);
    }

    void ClientDisconnected(edict_t* client) override
    {
        CBasePlayer* player = static_cast<CBasePlayer*>(CBaseEntity::Instance(client));
        if (player)
            GunmodCTF_DropPlayerFlag(player);
        CHalfLifeTeamplay::ClientDisconnected(client);
    }

    void Think() override
    {
        GunmodCTF_OnMapChanged();
        CHalfLifeTeamplay::Think();
        GunmodCTF_RunFrame();
        const int mapScoreLimit = GunmodCTF_GetMapScoreLimit();
        const int scoreLimit = mapScoreLimit > 0 ? mapScoreLimit : static_cast<int>(mp_ctf_scorelimit.value);
        if (!m_bCTFEndTriggered && scoreLimit > 0 &&
            (GunmodCTF_GetCaptures(1) >= scoreLimit || GunmodCTF_GetCaptures(2) >= scoreLimit))
        {
            m_bCTFEndTriggered = true;
            GoToIntermission();
        }
    }

private:
    bool m_bCTFEndTriggered = false;
};

extern int g_teamplay;

void GunmodCTF_RegisterCVars()
{
    RegisterCTFCVars();
}

void GunmodCTF_RestoreTeamList()
{
    g_bCTFActiveRules = false;
    if (!g_bCTFTeamListSaved)
        return;
    CVAR_SET_STRING("teamlist", g_szCTFPreviousTeamList);
    g_bCTFTeamListSaved = false;
    g_szCTFPreviousTeamList[0] = '\0';
    g_teamplay = g_iPreviousTeamplay;
    g_iPreviousTeamplay = 0;
}

CGameRules* GunmodCTF_InstallGameRules()
{
    g_bCTFActiveRules = true;
    g_teamplay = 1;
    GunmodCTF_ResetFlags();
    RegisterCTFCVars();
    if (!g_bCTFTeamListSaved)
    {
        const char* current = CVAR_GET_STRING("teamlist");
        strncpyEnsureTermination(g_szCTFPreviousTeamList, current ? current : "");
        g_iPreviousTeamplay = g_teamplay;
        g_bCTFTeamListSaved = true;
    }
    CVAR_SET_STRING("teamlist", "Black Mesa;Opposing Force");
    return new CGunmodCTFGameRules();
}

// Called from Featureful's existing ShouldCollide adapter. Keep this policy
// active only while the dedicated Gunmod CTF GameRules instance is installed.
bool GunmodCTF_ShouldIgnoreTeammateCollision(edict_t* touched, edict_t* other)
{
    if (!g_bCTFActiveRules || !touched || !other || touched == other ||
        touched->free || other->free ||
        !(touched->v.flags & (FL_CLIENT | FL_FAKECLIENT)) ||
        !(other->v.flags & (FL_CLIENT | FL_FAKECLIENT)))
        return false;

    CBasePlayer* first = CBasePlayer::Instance(&touched->v);
    CBasePlayer* second = CBasePlayer::Instance(&other->v);
    if (!first || !second || !first->IsPlayer() || !second->IsPlayer())
        return false;

    const char* firstTeam = first->m_szTeamName;
    const char* secondTeam = second->m_szTeamName;
    const bool firstIsCTFTeam = firstTeam &&
        (!stricmp(firstTeam, kCTFTeams[0]) || !stricmp(firstTeam, kCTFTeams[1]));
    const bool secondIsCTFTeam = secondTeam &&
        (!stricmp(secondTeam, kCTFTeams[0]) || !stricmp(secondTeam, kCTFTeams[1]));
    return firstIsCTFTeam && secondIsCTFTeam && !stricmp(firstTeam, secondTeam);
}

bool GunmodCTF_IsActive()
{
    return g_bCTFActiveRules;
}
