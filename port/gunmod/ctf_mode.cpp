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

    bool IsDeathmatch() override { return true; }
    bool IsCoOp() override { return false; }
    bool IsTeamplay() override { return true; }
    const char* GetGameDescription() override { return "Gunmod CTF"; }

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
        strncpyEnsureTermination(player->m_szTeamName, kCTFTeams[team]);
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
        CHalfLifeTeamplay::Think();
        GunmodCTF_RunFrame();
    }
};

extern int g_teamplay;

CGameRules* GunmodCTF_InstallGameRules()
{
    g_teamplay = 1;
    GunmodCTF_ResetFlags();
    CVAR_SET_STRING("teamlist", "Black Mesa;Opposing Force");
    return new CGunmodCTFGameRules();
}
