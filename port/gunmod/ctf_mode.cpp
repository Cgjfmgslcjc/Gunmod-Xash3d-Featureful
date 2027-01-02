#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "gamerules.h"
#include "ctf_mode.h"
#include "ctf_entities.h"
#include "ctf_powerups.h"

#include <cstring>
#include <cstdio>

namespace
{
cvar_t mp_ctf_scorelimit = {"mp_ctf_scorelimit", "5", FCVAR_SERVER};
cvar_t mp_ctf_friendlyfire = {"mp_ctf_friendlyfire", "0", FCVAR_SERVER};
bool g_bCTFActiveRules = false;
bool g_bCTFPreviousTeamplaySaved = false;
int g_iPreviousTeamplay = 0;

void RegisterCTFCVars()
{
    static bool registered = false;
    if (registered)
        return;
    registered = true;
    CVAR_REGISTER(&mp_ctf_scorelimit);
    CVAR_REGISTER(&mp_ctf_friendlyfire);
}
}

namespace
{

const char* const kCTFTeams[2] = {"Black Mesa", "Opposing Force"};

struct CTFPlayerModelChoice
{
    edict_t* entity = nullptr;
    int serial = 0;
    char model[32] = {};
};
CTFPlayerModelChoice g_ctfPlayerModels[33] = {};

const char* const kBlackMesaModels[] = {
    "ctf_barney", "cl_suit", "ctf_gina", "ctf_gordon", "otis", "ctf_scientist"
};
const char* const kOpposingForceModels[] = {
    "beret", "dril", "grunt", "recruit", "shephard", "tower"
};

bool CTFPlayerModelExists(const char* model)
{
    if (!model || !model[0] || !g_engfuncs.pfnLoadFileForMe ||
        !g_engfuncs.pfnFreeFile)
        return false;
    char path[128] = {};
    std::snprintf(path, sizeof(path), "models/player/%s/%s.mdl", model, model);
    int length = 0;
    byte* data = g_engfuncs.pfnLoadFileForMe(path, &length);
    const bool exists = data && length > 0;
    if (data)
        g_engfuncs.pfnFreeFile(data);
    return exists;
}

void PrecacheCTFPlayerModels()
{
    const char* const* modelSets[] = { kBlackMesaModels, kOpposingForceModels };
    const int modelCounts[] = {
        static_cast<int>(ARRAYSIZE(kBlackMesaModels)),
        static_cast<int>(ARRAYSIZE(kOpposingForceModels))
    };

    for (int set = 0; set < ARRAYSIZE(modelSets); ++set)
    {
        for (int i = 0; i < modelCounts[set]; ++i)
        {
            const char* model = modelSets[set][i];
            if (!CTFPlayerModelExists(model))
                continue;
            char path[128] = {};
            std::snprintf(path, sizeof(path), "models/player/%s/%s.mdl", model, model);
            PRECACHE_MODEL(path);
        }
    }

    // Both fallbacks are stock models and must be available even when none
    // of the expansion-specific candidates are installed.
    if (CTFPlayerModelExists("gordon"))
        PRECACHE_MODEL("models/player/gordon/gordon.mdl");
    if (CTFPlayerModelExists("hgrunt"))
        PRECACHE_MODEL("models/player/hgrunt/hgrunt.mdl");
}

void SetCTFPlayerModel(CBasePlayer* player, bool chooseNew)
{
    if (!player || !player->edict())
        return;
    const int index = player->entindex();
    if (index <= 0 || index >= static_cast<int>(ARRAYSIZE(g_ctfPlayerModels)))
        return;

    CTFPlayerModelChoice& choice = g_ctfPlayerModels[index];
    if (chooseNew || choice.entity != player->edict() ||
        choice.serial != player->edict()->serialnumber || !choice.model[0]) {
        const int team = !stricmp(player->m_szTeamName, kCTFTeams[0])
            ? 1 : (!stricmp(player->m_szTeamName, kCTFTeams[1]) ? 2 : 0);
        if (team == 0) {
            choice.entity = player->edict();
            choice.serial = player->edict()->serialnumber;
            choice.model[0] = '\0';
            return;
        }
        const char* const* models = team == 1 ? kBlackMesaModels : kOpposingForceModels;
        const int modelCount = team == 1
            ? static_cast<int>(ARRAYSIZE(kBlackMesaModels))
            : static_cast<int>(ARRAYSIZE(kOpposingForceModels));
        const char* available[8] = {};
        int availableCount = 0;
        if (team != 0) {
            for (int i = 0; i < modelCount; ++i) {
                if (CTFPlayerModelExists(models[i]))
                    available[availableCount++] = models[i];
            }
        }
        const char* fallback = team == 1 ? "gordon" : "hgrunt";
        const char* selected = availableCount > 0
            ? available[RANDOM_LONG(0, availableCount - 1)] : fallback;
        choice.entity = player->edict();
        choice.serial = player->edict()->serialnumber;
        std::snprintf(choice.model, sizeof(choice.model), "%s", selected);
    }

    if (choice.model[0])
    {
        g_engfuncs.pfnSetClientKeyValue(player->entindex(),
            g_engfuncs.pfnGetInfoKeyBuffer(player->edict()), "model", choice.model);
        char modelPath[128] = {};
        std::snprintf(modelPath, sizeof(modelPath), "models/player/%s/%s.mdl",
            choice.model, choice.model);

        // CBasePlayer::Spawn assigns the generic player model before calling
        // GameRules::PlayerSpawn. Apply the CTF model after that lifecycle
        // point, but do not reset its sequence on unrelated userinfo updates.
        const char* currentModelPath = STRING(player->pev->model);
        if (!currentModelPath || stricmp(currentModelPath, modelPath) != 0)
        {
            SET_MODEL(player->edict(), modelPath);
            // A model swap invalidates the previous model's sequence/gait
            // indices. Rebuild the player animation through the normal player
            // animation path so locomotion, idle and attack animations resume.
            player->pev->gaitsequence = 0;
            player->pev->frame = 0.0f;
            player->pev->framerate = 1.0f;
            player->SetAnimation(PLAYER_IDLE);
            player->ResetSequenceInfo();
        }
    }
}

}

extern DLL_GLOBAL CGameRules *g_pGameRules;
extern int g_teamplay;
extern int gmsgGameMode;
extern int gmsgTeamInfo;
extern int gmsgTeamNames;
extern int gmsgScoreInfo;

// AG66-inspired CTF match controller: keep the mode lifecycle in one
// object owned by its GameRules instance. Entity and powerup systems expose
// narrow operations; they do not own match lifecycle or victory decisions.
class CGunmodCTFMatch
{
public:
    void OnMapFrame()
    {
        GunmodCTF_OnMapChanged();
        GunmodCTF_RunFrame();
        GunmodCTFPowerups_RunFrame();
    }

    void OnPlayerSpawn(CBasePlayer* player)
    {
        GunmodCTF_DropPlayerFlag(player);
    }

    void OnPlayerKilled(CBasePlayer* player)
    {
        GunmodCTF_DropPlayerFlag(player);
    }

    void OnClientDisconnected(CBasePlayer* player)
    {
        if (!player)
            return;
        GunmodCTFPowerups_DropPlayer(player, false);
        GunmodCTF_DropPlayerFlag(player);
    }

    void InitializePlayerHud(CBasePlayer* player)
    {
        GunmodCTF_SendState(player);
    }

    void AddCapture(int team)
    {
        if (team == 1 || team == 2)
            ++m_teamCaptures[team];
    }

    int GetCaptures(int team) const
    {
        return team == 1 || team == 2 ? m_teamCaptures[team] : 0;
    }

    void ResetScores()
    {
        m_teamCaptures[1] = 0;
        m_teamCaptures[2] = 0;
    }

    bool HasReachedScoreLimit() const
    {
        const int mapScoreLimit = GunmodCTF_GetMapScoreLimit();
        const int scoreLimit = mapScoreLimit > 0
            ? mapScoreLimit : static_cast<int>(mp_ctf_scorelimit.value);
        return scoreLimit > 0 &&
            (GetCaptures(1) >= scoreLimit || GetCaptures(2) >= scoreLimit);
    }

    bool TryBeginIntermission()
    {
        if (m_bEndTriggered || !HasReachedScoreLimit())
            return false;
        m_bEndTriggered = true;
        return true;
    }

private:
    bool m_bEndTriggered = false;
    int m_teamCaptures[3] = {0, 0, 0};
};


namespace
{
CGunmodCTFMatch* g_pActiveCTFMatch = nullptr;
}

void GunmodCTF_AddCapture(int team)
{
    if (g_pActiveCTFMatch)
        g_pActiveCTFMatch->AddCapture(team);
}

int GunmodCTF_GetCaptures(int team)
{
    return g_pActiveCTFMatch ? g_pActiveCTFMatch->GetCaptures(team) : 0;
}

void GunmodCTF_ResetMatchScores()
{
    if (g_pActiveCTFMatch)
        g_pActiveCTFMatch->ResetScores();
}

class CGunmodCTFGameRules : public CHalfLifeMultiplay
{
public:
    CGunmodCTFGameRules()
    {
        g_pActiveCTFMatch = &m_ctfMatch;
        m_ctfMatch.ResetScores();
        // CTF owns a fixed two-team table; avoid global teamlist parsing.
        ALERT(at_console, "Gunmod CTF: isolated two-team rules initialized.\n");
    }

    bool IsMultiplayer() override { return true; }
    bool IsDeathmatch() override { return true; }
    bool IsCoOp() override { return false; }
    bool IsTeamplay() override { return true; }
    const char* GetGameDescription() override { return "Gunmod CTF"; }

    bool FPlayerCanTakeDamage(CBasePlayer* player, CBaseEntity* attacker) override
    {
        if (player && attacker && attacker != player &&
            PlayerRelationship(player, attacker) == GR_TEAMMATE &&
            mp_ctf_friendlyfire.value == 0.0f)
            return false;
        return CHalfLifeMultiplay::FPlayerCanTakeDamage(player, attacker);
    }

    void ChangePlayerTeam(CBasePlayer* player, const char* teamName, bool kill, bool gib) override
    {
        if (!player)
            return;

        // Featureful may pass a null/empty team name when moving a player to
        // spectator. Preserve that native path, but never let a spectator
        // retain a CTF flag.
        if (!teamName || !teamName[0])
        {
            GunmodCTFPowerups_DropPlayer(player, false);
            GunmodCTF_DropPlayerFlag(player);
            player->m_szTeamName[0] = '\0';
            g_engfuncs.pfnSetClientKeyValue(player->entindex(),
                g_engfuncs.pfnGetInfoKeyBuffer(player->edict()), "team", "");
            MESSAGE_BEGIN(MSG_ALL, gmsgTeamInfo);
                WRITE_BYTE(player->entindex());
                WRITE_STRING("");
            MESSAGE_END();
            return;
        }

        const int requestedTeam = !stricmp(teamName, kCTFTeams[0]) ? 1 :
            !stricmp(teamName, kCTFTeams[1]) ? 2 : 0;
        if (!requestedTeam)
            return;

        // A player changing sides must not carry the previous team's flag.
        GunmodCTFPowerups_DropPlayer(player, false);
        GunmodCTF_DropPlayerFlag(player);
        if (kill && GetTeamIndex(player->m_szTeamName) != requestedTeam - 1)
        {
            DamageInfo damageInfo{900.0f, DMG_GENERIC};
            damageInfo.SetGibPolicy(gib ? GIB_ALWAYS : GIB_NEVER);
            entvars_t* world = VARS(INDEXENT(0));
            player->TakeDamage(world, world, damageInfo);
        }
        strncpyEnsureTermination(player->m_szTeamName, teamName);
        SetCTFPlayerModel(player, true);
        g_engfuncs.pfnSetClientKeyValue(player->entindex(),
            g_engfuncs.pfnGetInfoKeyBuffer(player->edict()), "team", teamName);
        MESSAGE_BEGIN(MSG_ALL, gmsgTeamInfo);
            WRITE_BYTE(player->entindex());
            WRITE_STRING(teamName);
        MESSAGE_END();
        MESSAGE_BEGIN(MSG_ALL, gmsgScoreInfo);
            WRITE_BYTE(player->entindex());
            WRITE_SHORT(static_cast<int>(player->pev->frags));
            WRITE_SHORT(player->m_iDeaths);
            WRITE_SHORT(0);
            WRITE_SHORT(requestedTeam);
        MESSAGE_END();
    }

    void ClientUserInfoChanged(CBasePlayer* player, char* info) override
    {
        if (!player || !info)
            return;
        CHalfLifeMultiplay::ClientUserInfoChanged(player, info);
        SetCTFPlayerModel(player, false);
        g_engfuncs.pfnSetClientKeyValue(player->entindex(),
            g_engfuncs.pfnGetInfoKeyBuffer(player->edict()), "team", player->m_szTeamName);
    }

    const char* SetDefaultPlayerTeam(CBasePlayer* player) override
    {
        if (!player)
            return "";

        int counts[2] = {0, 0};
        for (int i = 1; i <= gpGlobals->maxClients; ++i)
        {
            CBasePlayer* other = static_cast<CBasePlayer*>(UTIL_PlayerByIndex(i));
            // Count FakeClient bots as well as human clients. Bots are assigned
            // one at a time during creation and must be balanced across teams.
            if (!other || other == player || !other->IsPlayer())
                continue;
            if (!stricmp(other->m_szTeamName, kCTFTeams[0]))
                ++counts[0];
            else if (!stricmp(other->m_szTeamName, kCTFTeams[1]))
                ++counts[1];
        }

        if (IsValidTeam(player->m_szTeamName))
            return player->m_szTeamName;
        const int team = counts[0] <= counts[1] ? 0 : 1;
        ChangePlayerTeam(player, kCTFTeams[team], false, false);
        return player->m_szTeamName;
    }

    void InitHUD(CBasePlayer* player) override
    {
        if (!player)
            return;
        SetDefaultPlayerTeam(player);
        CHalfLifeMultiplay::InitHUD(player);
        // Reinitialize the stock GoldSrc target-identification status bar
        // after CTF HUD setup so teammate names are resent to the client.
        player->InitStatusBar();
        player->m_flNextSBarUpdateTime = 0.0f;
        MESSAGE_BEGIN(MSG_ONE, gmsgTeamNames, nullptr, player->edict());
            WRITE_BYTE(2);
            WRITE_STRING(kCTFTeams[0]);
            WRITE_STRING(kCTFTeams[1]);
        MESSAGE_END();
        MESSAGE_BEGIN(MSG_ALL, gmsgTeamInfo);
            WRITE_BYTE(player->entindex());
            WRITE_STRING(player->m_szTeamName);
        MESSAGE_END();
        for (int i = 1; i <= gpGlobals->maxClients; ++i)
        {
            CBasePlayer* other = static_cast<CBasePlayer*>(UTIL_PlayerByIndex(i));
            if (!other || !IsValidTeam(other->m_szTeamName))
                continue;
            MESSAGE_BEGIN(MSG_ONE, gmsgTeamInfo, nullptr, player->edict());
                WRITE_BYTE(other->entindex());
                WRITE_STRING(other->m_szTeamName);
            MESSAGE_END();
        }
        m_ctfMatch.InitializePlayerHud(player);
    }

    void UpdateGameMode(CBasePlayer* player) override
    {
        if (!player)
            return;
        MESSAGE_BEGIN(MSG_ONE, gmsgGameMode, nullptr, player->edict());
            WRITE_BYTE(1);
        MESSAGE_END();
    }

    const char* GetTeamID(CBaseEntity* entity) override
    {
        if (!entity || !entity->IsPlayer())
            return "";
        return static_cast<CBasePlayer*>(entity)->m_szTeamName;
    }

    int PlayerRelationship(CBaseEntity* player, CBaseEntity* target) override
    {
        if (!player || !target || !player->IsPlayer() || !target->IsPlayer())
            return GR_NOTTEAMMATE;
        const CBasePlayer* first = static_cast<CBasePlayer*>(player);
        const CBasePlayer* second = static_cast<CBasePlayer*>(target);
        const int firstTeam = GetTeamIndex(first->m_szTeamName);
        const int secondTeam = GetTeamIndex(second->m_szTeamName);
        return firstTeam >= 0 && firstTeam == secondTeam
            ? GR_TEAMMATE : GR_NOTTEAMMATE;
    }

    int GetTeamIndex(const char* teamName) override
    {
        if (!teamName)
            return -1;
        if (!stricmp(teamName, kCTFTeams[0]))
            return 0;
        if (!stricmp(teamName, kCTFTeams[1]))
            return 1;
        return -1;
    }

    const char* GetIndexedTeamName(int teamIndex) override
    {
        return teamIndex >= 0 && teamIndex < 2 ? kCTFTeams[teamIndex] : "";
    }

    bool IsValidTeam(const char* teamName) override
    {
        return GetTeamIndex(teamName) >= 0;
    }

    edict_t* GetPlayerSpawnSpot(CBasePlayer* player) override
    {
        edict_t* spot = GunmodCTF_FindTeamSpawn(player);
        if (!spot)
            return CHalfLifeMultiplay::GetPlayerSpawnSpot(player);

        Vector spawnOrigin = spot->v.origin + Vector(0, 0, 1);
        GunmodCTF_GetSpawnOrigin(player, spot, spawnOrigin);
        player->pev->origin = spawnOrigin;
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
        m_ctfMatch.OnPlayerSpawn(player);
        CHalfLifeMultiplay::PlayerSpawn(player);
        // CBasePlayer::Spawn overwrites the userinfo-selected model with the
        // generic player model before reaching this hook. Re-apply the
        // cached team model now, after the base spawn has completed.
        SetCTFPlayerModel(player, false);
    }

    void PlayerKilled(CBasePlayer* victim, entvars_t* killer, entvars_t* inflictor) override
    {
        m_ctfMatch.OnPlayerKilled(victim);
        CHalfLifeMultiplay::PlayerKilled(victim, killer, inflictor);
    }

    void ClientDisconnected(edict_t* client) override
    {
        CBasePlayer* player = static_cast<CBasePlayer*>(CBaseEntity::Instance(client));
        m_ctfMatch.OnClientDisconnected(player);
        CHalfLifeMultiplay::ClientDisconnected(client);
    }

    void Think() override
    {
        CHalfLifeMultiplay::Think();
        m_ctfMatch.OnMapFrame();
        if (m_ctfMatch.TryBeginIntermission())
            GoToIntermission();
    }

private:
    CGunmodCTFMatch m_ctfMatch;
};

void GunmodCTF_RegisterCVars()
{
    RegisterCTFCVars();
    GunmodCTFPowerups_RegisterCVars();
}

void GunmodCTF_RestoreTeamList()
{
    // Compatibility name for the selector hook. CTF no longer mutates
    // Featureful's global teamlist/teamplay state.
    GunmodCTFPowerups_Reset();
    g_bCTFActiveRules = false;
    g_pActiveCTFMatch = nullptr;
    if (g_bCTFPreviousTeamplaySaved)
    {
        g_teamplay = g_iPreviousTeamplay;
        g_iPreviousTeamplay = 0;
        g_bCTFPreviousTeamplaySaved = false;
    }
}

CGameRules* GunmodCTF_InstallGameRules()
{
    ALERT(at_console, "[CTFTRACE] InstallGameRules factory entered\n");
    PrecacheCTFPlayerModels();
    g_bCTFActiveRules = true;
    ALERT(at_console, "[CTFTRACE] before powerup reset\n");
    GunmodCTFPowerups_Reset();
    ALERT(at_console, "[CTFTRACE] after powerup reset\n");
    GunmodCTF_ResetFlags();
    ALERT(at_console, "[CTFTRACE] after flag reset\n");
    RegisterCTFCVars();
    ALERT(at_console, "[CTFTRACE] after CTF cvar registration\n");
    // CTF owns its own team table. Only set the legacy logging flag while
    // this rules object is active; never touch teamlist or team_names.
    if (!g_bCTFPreviousTeamplaySaved)
    {
        g_iPreviousTeamplay = g_teamplay;
        g_bCTFPreviousTeamplaySaved = true;
    }
    g_teamplay = 1;
    ALERT(at_console, "[CTFTRACE] allocating isolated CTF rules\n");
    CGameRules* rules = new CGunmodCTFGameRules();
    ALERT(at_console, "[CTFTRACE] CTF rules allocation completed\n");
    return rules;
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

    CBasePlayer* first = static_cast<CBasePlayer*>(CBaseEntity::Instance(&touched->v));
    CBasePlayer* second = static_cast<CBasePlayer*>(CBaseEntity::Instance(&other->v));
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

void GunmodCTF_RefreshPlayerModel(CBasePlayer* player, bool chooseNew)
{
    if (!g_bCTFActiveRules || !player)
        return;
    SetCTFPlayerModel(player, chooseNew);
}

bool GunmodCTF_IsActive()
{
    return g_bCTFActiveRules;
}

bool GunmodCTF_ClientCommand(CBasePlayer* player, const char* command)
{
    if (!g_bCTFActiveRules || !player || !command ||
        stricmp(command, "ctf_team") != 0)
        return false;

    if (CMD_ARGC() != 2)
    {
        ClientPrint(player->pev, HUD_PRINTCENTER, "Usage: ctf_team <0|1> (0=Black Mesa, 1=HECU)\n");
        return true;
    }

    const char* argument = CMD_ARGV(1);
    if (!argument || (strcmp(argument, "0") != 0 && strcmp(argument, "1") != 0))
    {
        ClientPrint(player->pev, HUD_PRINTCENTER, "Usage: ctf_team <0|1> (0=Black Mesa, 1=HECU)\n");
        return true;
    }

    const char* targetTeam = argument[0] == '0' ? kCTFTeams[0] : kCTFTeams[1];
    if (!g_pGameRules)
    {
        ClientPrint(player->pev, HUD_PRINTCENTER, "CTF team change is unavailable right now.\n");
        return true;
    }

    if (stricmp(player->m_szTeamName, targetTeam) == 0)
    {
        ClientPrint(player->pev, HUD_PRINTCENTER, "You are already on that CTF team.\n");
        return true;
    }

    // Route through the CTF GameRules implementation so flag drops,
    // powerup cleanup, player model, TeamInfo and ScoreInfo stay consistent.
    g_pGameRules->ChangePlayerTeam(player, targetTeam, false, false);
    char message[96];
    std::snprintf(message, sizeof(message), "You joined %s.\n", targetTeam);
    ClientPrint(player->pev, HUD_PRINTCENTER, message);
    return true;
}

 
// Player PMove uses a separate physent filter. The moving player index in
// pmove_t is zero-based; physent.info stores the engine entity index.
int GunmodCTF_GetPlayerTeamIndex(CBasePlayer* player)
{
    if (!g_bCTFActiveRules || !player || !player->m_szTeamName[0])
        return -1;
    if (!stricmp(player->m_szTeamName, kCTFTeams[0]))
        return 0;
    if (!stricmp(player->m_szTeamName, kCTFTeams[1]))
        return 1;
    return -1;
}

bool GunmodCTF_ShouldIgnorePMPlayer(int movingPlayerIndex, int otherEntityIndex)
{
    if (!g_bCTFActiveRules || movingPlayerIndex < 0 || otherEntityIndex <= 0 ||
        !g_engfuncs.pfnPEntityOfEntIndex)
        return false;

    edict_t* moving = g_engfuncs.pfnPEntityOfEntIndex(movingPlayerIndex + 1);
    edict_t* other = g_engfuncs.pfnPEntityOfEntIndex(otherEntityIndex);
    return GunmodCTF_ShouldIgnoreTeammateCollision(moving, other);
}
