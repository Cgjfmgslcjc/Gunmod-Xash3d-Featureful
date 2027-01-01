#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "gamerules.h"
#include "ctf_entities.h"
#include "ctf_mode.h"
#include "ctf_powerups.h"

void GunmodCTF_BroadcastState();
extern int gmsgScoreInfo;

#include <cstring>
#include <cstdio>
#include <cmath>

namespace
{
enum CTFTeam { CTF_TEAM_NONE = 0, CTF_TEAM_BLACKMESA = 1, CTF_TEAM_OPFOR = 2 };
enum CTFFlagState { CTF_FLAG_HOME = 0, CTF_FLAG_CARRIED = 1, CTF_FLAG_DROPPED = 2 };

float g_flCTFFlagReturnTime = 30.0f;
int g_iCTFMapScoreLimit = 0;
char g_szCTFCurrentMap[64] = {};
constexpr const char* kFlagModel = "models/w_longjump.mdl";
constexpr const char* kBlackMesaFlagTakenSound = "ctf/bm_flagtaken.wav";
constexpr const char* kOpposingForceFlagTakenSound = "ctf/soldier_flagtaken.wav";
constexpr const char* kCTFCaptureVictorySound = "buttons/bell1.wav";

void PlayFlagAlarm(edict_t* flag, int pickerTeam)
{
    if (!flag || flag->free)
        return;
    const char* sound = pickerTeam == CTF_TEAM_BLACKMESA
        ? kBlackMesaFlagTakenSound : kOpposingForceFlagTakenSound;
    // ATTN_NONE makes the faction-specific flag alarm audible map-wide.
    EMIT_SOUND_DYN(flag, CHAN_STATIC, sound, VOL_NORM, ATTN_NONE, 0, PITCH_NORM);
}

class CGunmodCTFFlag;
class CGunmodCTFBase;

struct FlagReference
{
    CGunmodCTFFlag* entity;
    edict_t* edict;
    int serial;
};

FlagReference g_flags[3] = {};
FlagReference g_playerFlags[33] = {};

int TeamFromName(const char* name)
{
    if (!name || !name[0]) return CTF_TEAM_NONE;
    if (!stricmp(name, "Black Mesa") || !stricmp(name, "blackmesa") || !stricmp(name, "1"))
        return CTF_TEAM_BLACKMESA;
    if (!stricmp(name, "Opposing Force") || !stricmp(name, "opfor") || !stricmp(name, "2"))
        return CTF_TEAM_OPFOR;
    return CTF_TEAM_NONE;
}

bool IsValidFlagRef(const FlagReference& ref)
{
    return ref.entity && ref.edict && !ref.edict->free && ref.edict->serialnumber == ref.serial;
}

int PlayerIndex(CBasePlayer* player)
{
    if (!player || !player->edict()) return 0;
    const int index = ENTINDEX(player->edict());
    return index > 0 && index < static_cast<int>(ARRAYSIZE(g_playerFlags)) ? index : 0;
}

void ClearPlayerFlag(CBasePlayer* player)
{
    const int index = PlayerIndex(player);
    if (index)
        g_playerFlags[index] = {};
}

void NotifyAll(const char* text)
{
    if (!text || !text[0])
        return;

    // Preserve the original CTF chat notifications. The previous
    // TE_TEXTMESSAGE path was not visible in the current client HUD.
    for (int i = 1; i <= gpGlobals->maxClients; ++i)
    {
        edict_t* entity = INDEXENT(i);
        if (!entity || entity->free || !entity->pvPrivateData ||
            !(entity->v.flags & FL_CLIENT))
            continue;
        CBasePlayer* player = static_cast<CBasePlayer*>(CBaseEntity::Instance(entity));
        if (player && player->IsNetClient())
            UTIL_SayText(text, player);
    }
}

class CGunmodCTFFlag : public CBaseEntity
{
public:
    void Spawn() override
    {
        Precache();
        pev->movetype = MOVETYPE_TOSS;
        pev->solid = SOLID_TRIGGER;
        pev->sequence = 0;
        pev->team = MAKE_STRING(m_teamName);
        const char* model = STRING(pev->model);
        SET_MODEL(ENT(pev), model && model[0] ? model : kFlagModel);
        UTIL_SetSize(pev, Vector(-16, -16, 0), Vector(16, 16, 72));

        // Match the OP4 map contract: flags are placed on the floor during
        // entity initialization, before their home position is recorded.
        // This also prevents a slightly misaligned map origin from leaving
        // the flag suspended or embedded in the floor.
        if (g_engfuncs.pfnDropToFloor && !g_engfuncs.pfnDropToFloor(edict()))
        {
            ALERT(at_error, "Gunmod CTF: flag '%s' could not be placed on the floor at %f %f %f.\\n",
                m_teamName, pev->origin.x, pev->origin.y, pev->origin.z);
            UTIL_Remove(this);
            return;
        }

        m_homeOrigin = pev->origin;
        m_homeAngles = pev->angles;
        m_state = CTF_FLAG_HOME;
        SetTouch(&CGunmodCTFFlag::FlagTouch);
        SetThink(nullptr);
        const int team = TeamFromName(m_teamName);
        if (team != CTF_TEAM_NONE)
        {
            // Keep one authoritative flag per team. A duplicate must not
            // overwrite the reference used by capture and reset logic.
            if (IsValidFlagRef(g_flags[team]) && g_flags[team].entity != this)
            {
                ALERT(at_error, "Gunmod CTF: duplicate flag for team '%s'; disabling entity.\n", m_teamName);
                pev->solid = SOLID_NOT;
                pev->movetype = MOVETYPE_NONE;
                pev->effects |= EF_NODRAW;
                SetTouch(nullptr);
                return;
            }
            g_flags[team].entity = this;
            g_flags[team].edict = edict();
            g_flags[team].serial = edict()->serialnumber;
        }
        else
        {
            pev->solid = SOLID_NOT;
            pev->movetype = MOVETYPE_NONE;
            pev->effects |= EF_NODRAW;
            SetTouch(nullptr);
            ALERT(at_error, "Gunmod CTF: flag requires team keyvalue (Black Mesa or Opposing Force).\n");
        }
    }

    void Precache() override
    {
        const char* model = STRING(pev->model);
        PRECACHE_MODEL(model && model[0] ? model : kFlagModel);
        PRECACHE_SOUND(kBlackMesaFlagTakenSound);
        PRECACHE_SOUND(kOpposingForceFlagTakenSound);
        PRECACHE_SOUND(kCTFCaptureVictorySound);
    }

    void KeyValue(KeyValueData* data) override
    {
        if (!stricmp(data->szKeyName, "team"))
        {
            strncpyEnsureTermination(m_teamName, data->szValue);
            data->fHandled = true;
            return;
        }
        if (!stricmp(data->szKeyName, "goal_no") || !stricmp(data->szKeyName, "team_no"))
        {
            const int goal = atoi(data->szValue);
            strncpyEnsureTermination(m_teamName, goal == 1 ? "Black Mesa" : goal == 2 ? "Opposing Force" : "");
            data->fHandled = true;
            return;
        }
        CBaseEntity::KeyValue(data);
    }

    void FlagTouch(CBaseEntity* other)
    {
        if (!other || !other->IsPlayer() || m_state == CTF_FLAG_CARRIED)
            return;
        CBasePlayer* player = static_cast<CBasePlayer*>(other);
        if (!player->IsAlive() || !player->pev)
            return;

        const int team = TeamFromName(player->m_szTeamName);
        const int flagTeam = TeamFromName(m_teamName);
        if (team == CTF_TEAM_NONE || flagTeam == CTF_TEAM_NONE)
            return;

        // A teammate touching their own dropped flag returns it immediately.
        if (team == flagTeam)
        {
            if (m_state == CTF_FLAG_DROPPED)
            {
                ReturnHome();
                NotifyAll("A team has recovered its dropped flag!\n");
            }
            else if (m_state == CTF_FLAG_HOME)
            {
                // In the OP4 map contract, the home flag itself is the capture touchpoint.
                TryCapture(player, team);
            }
            return;
        }

        const int index = PlayerIndex(player);
        if (!index)
            return;
        if (g_playerFlags[index].entity && !IsValidFlagRef(g_playerFlags[index]))
            g_playerFlags[index] = {};
        if (g_playerFlags[index].entity)
            return;

        m_state = CTF_FLAG_CARRIED;
        m_carrier = player->edict();
        m_carrierSerial = player->edict()->serialnumber;
        g_playerFlags[index] = {this, edict(), edict()->serialnumber};
        pev->solid = SOLID_NOT;
        pev->movetype = MOVETYPE_FOLLOW;
        pev->aiment = player->edict();
        SetThink(nullptr);
        pev->velocity = g_vecZero;
        pev->nextthink = -1;
        char message[128];
        std::snprintf(message, sizeof(message), "%s has taken the %s flag!\n",
            STRING(player->pev->netname), m_teamName);
        NotifyAll(message);
        PlayFlagAlarm(edict(), team);
        GunmodCTF_BroadcastState();
    }

    void Drop(CBasePlayer* player)
    {
        if (m_state != CTF_FLAG_CARRIED || !player || m_carrier != player->edict() ||
            m_carrierSerial != player->edict()->serialnumber)
            return;
        ClearPlayerFlag(player);
        m_carrier = nullptr;
        m_carrierSerial = 0;
        pev->aiment = nullptr;
        pev->movetype = MOVETYPE_TOSS;
        pev->solid = SOLID_TRIGGER;
        UTIL_SetOrigin(pev, player->pev->origin + Vector(0, 0, 24));
        pev->velocity = player->pev->velocity;
        m_state = CTF_FLAG_DROPPED;
        SetThink(&CGunmodCTFFlag::ReturnThink);
        pev->nextthink = gpGlobals->time + (g_flCTFFlagReturnTime > 0.0f ? g_flCTFFlagReturnTime : 30.0f);
        NotifyAll("A CTF flag has been dropped!\n");
        GunmodCTF_BroadcastState();
    }

    void ReturnHome()
    {
        if (m_carrier && !m_carrier->free &&
            m_carrier->serialnumber == m_carrierSerial)
        {
            CBasePlayer* carrier = static_cast<CBasePlayer*>(CBaseEntity::Instance(m_carrier));
            if (carrier) ClearPlayerFlag(carrier);
        }
        m_carrier = nullptr;
        m_carrierSerial = 0;
        pev->aiment = nullptr;
        pev->movetype = MOVETYPE_TOSS;
        pev->solid = SOLID_TRIGGER;
        UTIL_SetOrigin(pev, m_homeOrigin);
        pev->angles = m_homeAngles;
        pev->velocity = g_vecZero;
        pev->avelocity = g_vecZero;
        m_state = CTF_FLAG_HOME;
        SetThink(nullptr);
        pev->nextthink = 0;
        GunmodCTF_BroadcastState();
    }

    void ReturnThink()
    {
        ReturnHome();
        NotifyAll("A dropped CTF flag has returned to base.\n");
    }

    bool IsHome() const { return m_state == CTF_FLAG_HOME; }
    int Team() const { return TeamFromName(m_teamName); }
    bool IsCarriedBy(CBasePlayer* player) const
    {
        return m_state == CTF_FLAG_CARRIED && player && m_carrier == player->edict() &&
            m_carrierSerial == player->edict()->serialnumber;
    }
    bool IsCarried() const { return m_state == CTF_FLAG_CARRIED; }
    bool IsDropped() const { return m_state == CTF_FLAG_DROPPED; }
    edict_t* Carrier() const
    {
        return m_carrier && !m_carrier->free &&
            m_carrier->serialnumber == m_carrierSerial ? m_carrier : nullptr;
    }
    Vector HomeOrigin() const { return m_homeOrigin; }
    Vector CurrentObjectiveOrigin() const
    {
        edict_t* carrier = Carrier();
        return carrier ? carrier->v.origin : pev->origin;
    }

    static void DropForPlayer(CBasePlayer* player)
    {
        const int index = PlayerIndex(player);
        if (!index) return;
        FlagReference& ref = g_playerFlags[index];
        if (!IsValidFlagRef(ref))
        {
            ref = {};
            return;
        }
        ref.entity->Drop(player);
    }

    static void ResetAll()
    {
        // InstallGameRules runs before the new map's entities have spawned.
        // Old-map flag pointers must never be dereferenced here: the engine
        // may already be rebuilding the edict pool. Drop the registry and let
        // each new-map flag register itself from Spawn().
        memset(g_playerFlags, 0, sizeof(g_playerFlags));
        memset(g_flags, 0, sizeof(g_flags));
    }

    static bool TryCapture(CBasePlayer* player, int baseTeam)
    {
        const int index = PlayerIndex(player);
        if (!index || baseTeam == CTF_TEAM_NONE || !g_playerFlags[index].entity)
            return false;
        FlagReference& carried = g_playerFlags[index];
        if (!IsValidFlagRef(carried) || carried.entity->Team() == baseTeam)
            return false;

        const int ownFlagTeam = baseTeam;
        if (!IsValidFlagRef(g_flags[ownFlagTeam]) || !g_flags[ownFlagTeam].entity->IsHome())
            return false;

        carried.entity->ReturnHome();
        g_playerFlags[index] = {};
        GunmodCTF_AddCapture(baseTeam);
        player->pev->frags += 10.0f;
        MESSAGE_BEGIN(MSG_ALL, gmsgScoreInfo);
            WRITE_BYTE(ENTINDEX(player->edict()));
            WRITE_SHORT(static_cast<int>(player->pev->frags));
            WRITE_SHORT(player->m_iDeaths);
            WRITE_SHORT(0);
            WRITE_SHORT(g_pGameRules ? g_pGameRules->GetTeamIndex(player->m_szTeamName) + 1 : 0);
        MESSAGE_END();
        // Play only after the server has accepted the capture and updated
        // the team's score.
        EMIT_SOUND_DYN(player->edict(), CHAN_ITEM, kCTFCaptureVictorySound,
            VOL_NORM, ATTN_NONE, 0, PITCH_NORM);
        char message[128];
        std::snprintf(message, sizeof(message), "%s CAPTURED THE FLAG FOR %s!",
            STRING(player->pev->netname), baseTeam == CTF_TEAM_BLACKMESA ? "BLACK MESA" : "OPPOSING FORCE");
        NotifyAll(message);
        GunmodCTF_BroadcastState();
        return true;
    }

private:
    char m_teamName[32] = {};
    Vector m_homeOrigin;
    Vector m_homeAngles;
    int m_state = CTF_FLAG_HOME;
    edict_t* m_carrier = nullptr;
    int m_carrierSerial = 0;
};


bool GetBotObjectiveInternal(CBasePlayer* player, Vector& target,
    edict_t** priorityEnemy, int* role)
{
    if (priorityEnemy) *priorityEnemy = nullptr;
    if (role) *role = 0;
    if (!GunmodCTF_IsActive() || !player || !player->pev)
        return false;

    const int team = TeamFromName(player->m_szTeamName);
    if (team == CTF_TEAM_NONE)
        return false;
    const int enemyTeam = team == CTF_TEAM_BLACKMESA
        ? CTF_TEAM_OPFOR : CTF_TEAM_BLACKMESA;
    const int index = PlayerIndex(player);

    // A flag carrier's primary objective is to return to the origin of their
    // own flag/base, even while engaging nearby opponents.
    if (index && IsValidFlagRef(g_playerFlags[index]) &&
        g_playerFlags[index].entity->Team() == enemyTeam) {
        if (!IsValidFlagRef(g_flags[team]))
            return false;
        target = g_flags[team].entity->HomeOrigin();
        if (role) *role = GUNMOD_CTF_BOT_RETURN_FLAG;
        return true;
    }

    if (IsValidFlagRef(g_flags[team])) {
        CGunmodCTFFlag* ownFlag = g_flags[team].entity;
        if (ownFlag->IsCarried()) {
            edict_t* carrier = ownFlag->Carrier();
            if (carrier && carrier != player->edict()) {
                target = carrier->v.origin;
                if (priorityEnemy) *priorityEnemy = carrier;
                if (role) *role = GUNMOD_CTF_BOT_HUNT_CARRIER;
                return true;
            }
        } else if (ownFlag->IsDropped()) {
            target = ownFlag->CurrentObjectiveOrigin();
            if (role) *role = GUNMOD_CTF_BOT_RECOVER_FLAG;
            return true;
        }
    }

    if (!IsValidFlagRef(g_flags[enemyTeam]))
        return false;

    CGunmodCTFFlag* enemyFlag = g_flags[enemyTeam].entity;
    if (enemyFlag->IsCarried()) {
        edict_t* carrier = enemyFlag->Carrier();
        if (carrier && carrier != player->edict()) {
            // A live flag carrier becomes the dominant team objective:
            // 90% of teammates converge on the carrier to escort them, while
            // a small 10% reserve keeps pressure on the enemy base. The
            // carrier itself was handled above and always routes to its own
            // flag's home position.
            if ((ENTINDEX(player->edict()) % 10) != 0) {
                target = carrier->v.origin;
                if (role) *role = GUNMOD_CTF_BOT_ESCORT_CARRIER;
            } else {
                target = enemyFlag->HomeOrigin();
                if (role) *role = GUNMOD_CTF_BOT_ATTACK_FLAG;
            }
            return true;
        }
    }

    target = enemyFlag->CurrentObjectiveOrigin();
    if (role) *role = GUNMOD_CTF_BOT_ATTACK_FLAG;
    return true;
}

class CGunmodCTFSpawnPoint : public CBaseEntity
{
public:
    void Spawn() override
    {
        const char* classname = STRING(pev->classname);

        // AG66 maps use team1/team2 and several legacy blue/red aliases.
        // OP4 maps instead use info_ctfspawn + team_no. Normalize both
        // families into the same internal ctfs1/ctfs2 registry.
        if (classname)
        {
            if (!stricmp(classname, "info_player_team1") ||
                !stricmp(classname, "ctf_bluespawn") ||
                !stricmp(classname, "info_player_ctf_blue"))
                strncpyEnsureTermination(m_teamName, "Black Mesa");
            else if (!stricmp(classname, "info_player_team2") ||
                !stricmp(classname, "ctf_redspawn") ||
                !stricmp(classname, "info_player_ctf_red"))
                strncpyEnsureTermination(m_teamName, "Opposing Force");
        }

        const int team = TeamFromName(m_teamName);
        pev->team = team == CTF_TEAM_NONE ? 0 :
            MAKE_STRING(team == CTF_TEAM_BLACKMESA ? "Black Mesa" : "Opposing Force");
        pev->solid = SOLID_NOT;
        pev->movetype = MOVETYPE_NONE;
        pev->effects |= EF_NODRAW;

        // Preserve only a real master. A synthetic "info_ctfspawn" netname
        // is not a master and can incorrectly make an otherwise valid spawn
        // fail UTIL_IsMasterTriggered().
        if (m_masterName[0])
            pev->netname = MAKE_STRING(m_masterName);

        if (team != CTF_TEAM_NONE)
            pev->classname = MAKE_STRING(team == CTF_TEAM_BLACKMESA ? "ctfs1" : "ctfs2");
    }

    void KeyValue(KeyValueData* data) override
    {
        if (!stricmp(data->szKeyName, "team"))
        {
            strncpyEnsureTermination(m_teamName, data->szValue);
            data->fHandled = true;
            return;
        }
        if (!stricmp(data->szKeyName, "team_no"))
        {
            const int goal = atoi(data->szValue);
            strncpyEnsureTermination(m_teamName, goal == 1 ? "Black Mesa" : goal == 2 ? "Opposing Force" : "");
            data->fHandled = true;
            return;
        }
        if (!stricmp(data->szKeyName, "master"))
        {
            strncpyEnsureTermination(m_masterName, data->szValue);
            data->fHandled = true;
            return;
        }
        CBaseEntity::KeyValue(data);
    }

private:
    char m_teamName[32] = {};
    char m_masterName[64] = {};
};

class CGunmodCTFBaseModel : public CBaseEntity
{
public:
    void Spawn() override
    {
        pev->movetype = MOVETYPE_TOSS;
        pev->solid = SOLID_NOT;
        const char* model = STRING(pev->model);
        if (model && model[0])
        {
            PRECACHE_MODEL(model);
            SET_MODEL(ENT(pev), model);
        }
        UTIL_SetSize(pev, Vector(-16, -16, 0), Vector(16, 16, 16));
        if (g_engfuncs.pfnDropToFloor)
            g_engfuncs.pfnDropToFloor(edict());
        UTIL_SetOrigin(pev, pev->origin);
        SetThink(&CGunmodCTFBaseModel::BaseThink);
        pev->nextthink = gpGlobals->time + 0.2f;
    }

    void KeyValue(KeyValueData* data) override
    {
        if (!stricmp(data->szKeyName, "goal_no") ||
            !stricmp(data->szKeyName, "team_no"))
        {
            m_goalNumber = atoi(data->szValue);
            data->fHandled = true;
            return;
        }
        CBaseEntity::KeyValue(data);
    }

    void BaseThink()
    {
        if (m_goalNumber == CTF_TEAM_BLACKMESA || m_goalNumber == CTF_TEAM_OPFOR)
        {
            const FlagReference& flag = g_flags[m_goalNumber];
            // OP4-style base models use skin 0 while their flag is home and
            // skin 1 while it is carried or dropped.
            pev->skin = IsValidFlagRef(flag) && flag.entity->IsHome() ? 0 : 1;
        }
        pev->nextthink = gpGlobals->time + 0.25f;
    }

private:
    int m_goalNumber = 0;
};

class CGunmodCTFDetect : public CBaseEntity
{
public:
    void Spawn() override
    {
        pev->solid = SOLID_NOT;
        pev->movetype = MOVETYPE_NONE;
        GunmodCTF_OnMapChanged();
        if (m_flagReturnTime > 0.0f)
            g_flCTFFlagReturnTime = m_flagReturnTime;
        if (m_scoreLimit > 0)
            g_iCTFMapScoreLimit = m_scoreLimit;
        if (m_powerupRespawnTime > 0.0f)
            GunmodCTFPowerups_SetMapRespawnTime(m_powerupRespawnTime);
    }

    void KeyValue(KeyValueData* data) override
    {
        if (!stricmp(data->szKeyName, "flagreturntime"))
        {
            const float value = static_cast<float>(atof(data->szValue));
            if (value > 0.0f && value < 3600.0f)
                m_flagReturnTime = value;
            data->fHandled = true;
            return;
        }
        if (!stricmp(data->szKeyName, "map_score_max"))
        {
            const float value = static_cast<float>(atof(data->szValue));
            if (value > 0.0f && value <= 10000.0f)
                m_scoreLimit = static_cast<int>(value);
            data->fHandled = true;
            return;
        }
        if (!stricmp(data->szKeyName, "poweruprespawntime"))
        {
            const float value = static_cast<float>(atof(data->szValue));
            if (value > 0.0f && value <= 3600.0f)
                m_powerupRespawnTime = value;
            data->fHandled = true;
            return;
        }
        CBaseEntity::KeyValue(data);
    }

private:
    float m_flagReturnTime = 0.0f;
    float m_powerupRespawnTime = 0.0f;
    int m_scoreLimit = 0;
};

class CGunmodCTFBase : public CBaseEntity
{
public:
    void Spawn() override
    {
        pev->solid = SOLID_TRIGGER;
        pev->movetype = MOVETYPE_NONE;
        pev->team = MAKE_STRING(m_teamName);
        UTIL_SetSize(pev, Vector(-48, -48, -8), Vector(48, 48, 64));
        SetTouch(&CGunmodCTFBase::BaseTouch);
    }

    void KeyValue(KeyValueData* data) override
    {
        if (!stricmp(data->szKeyName, "team"))
        {
            strncpyEnsureTermination(m_teamName, data->szValue);
            data->fHandled = true;
            return;
        }
        CBaseEntity::KeyValue(data);
    }

    void BaseTouch(CBaseEntity* other)
    {
        if (!other || !other->IsPlayer())
            return;
        CBasePlayer* player = static_cast<CBasePlayer*>(other);
        const int team = TeamFromName(player->m_szTeamName);
        const int baseTeam = TeamFromName(m_teamName);
        if (team == baseTeam && player->IsAlive())
            CGunmodCTFFlag::TryCapture(player, baseTeam);
    }

private:
    char m_teamName[32] = {};
};

LINK_ENTITY_TO_CLASS(info_ctf_team_spawn, CGunmodCTFSpawnPoint)
LINK_ENTITY_TO_CLASS(info_ctfspawn, CGunmodCTFSpawnPoint)
// AG66 CTF spawn names and legacy blue/red map aliases.
LINK_ENTITY_TO_CLASS(info_player_team1, CGunmodCTFSpawnPoint)
LINK_ENTITY_TO_CLASS(info_player_team2, CGunmodCTFSpawnPoint)
LINK_ENTITY_TO_CLASS(ctf_bluespawn, CGunmodCTFSpawnPoint)
LINK_ENTITY_TO_CLASS(ctf_redspawn, CGunmodCTFSpawnPoint)
LINK_ENTITY_TO_CLASS(info_player_ctf_blue, CGunmodCTFSpawnPoint)
LINK_ENTITY_TO_CLASS(info_player_ctf_red, CGunmodCTFSpawnPoint)
LINK_ENTITY_TO_CLASS(item_gunmod_ctf_flag, CGunmodCTFFlag)
LINK_ENTITY_TO_CLASS(item_ctfflag, CGunmodCTFFlag)
LINK_ENTITY_TO_CLASS(item_ctfbase, CGunmodCTFBaseModel)
LINK_ENTITY_TO_CLASS(info_ctfdetect, CGunmodCTFDetect)
LINK_ENTITY_TO_CLASS(info_ctf_team_base, CGunmodCTFBase)

}

bool GunmodCTF_GetBotObjective(CBasePlayer* player, Vector& target,
    edict_t** priorityEnemy, int* role)
{
    return GetBotObjectiveInternal(player, target, priorityEnemy, role);
}

void GunmodCTF_DropPlayerFlag(CBasePlayer* player)
{
    CGunmodCTFFlag::DropForPlayer(player);
}

void GunmodCTF_ResetFlags()
{
    CGunmodCTFFlag::ResetAll();
    g_flCTFFlagReturnTime = 30.0f;
    g_iCTFMapScoreLimit = 0;
}

void GunmodCTF_SendState(CBasePlayer* player)
{
    if (!player || !player->pev) return;
    char text[128];
    std::snprintf(text, sizeof(text), "CTF | Black Mesa: %d | Opposing Force: %d\n",
        GunmodCTF_GetCaptures(CTF_TEAM_BLACKMESA), GunmodCTF_GetCaptures(CTF_TEAM_OPFOR));
    UTIL_SayText(text, player);
}

void GunmodCTF_RunFrame()
{
    // Flag return timers are owned by each flag entity's Think callback.
}

void GunmodCTF_OnMapChanged()
{
    const char* mapName = STRING(gpGlobals->mapname);
    if (!mapName || !mapName[0] || !stricmp(g_szCTFCurrentMap, mapName))
        return;

    strncpyEnsureTermination(g_szCTFCurrentMap, mapName);
    memset(g_playerFlags, 0, sizeof(g_playerFlags));
    GunmodCTF_ResetMatchScores();
    g_flCTFFlagReturnTime = 30.0f;
    g_iCTFMapScoreLimit = 0;
}

edict_t* GunmodCTF_FindTeamSpawn(CBasePlayer* player)
{
    if (!player || !player->pev)
        return nullptr;

    const int playerTeam = TeamFromName(player->m_szTeamName);
    if (playerTeam == CTF_TEAM_NONE)
        return nullptr;

    edict_t* matches[128] = {};
    int occupancy[128] = {};
    int count = 0;
    const char* spawnClasses[] = {
        "info_ctf_team_spawn", "info_ctfspawn", "ctfs1", "ctfs2"
    };

    for (const char* spawnClass : spawnClasses)
    {
        edict_t* spot = FIND_ENTITY_BY_CLASSNAME(nullptr, spawnClass);
        while (!FNullEnt(spot))
        {
            const int spawnTeam = TeamFromName(STRING(spot->v.team));
            const bool masterTriggered = FStringNull(spot->v.netname) ||
                UTIL_IsMasterTriggered(spot->v.netname, player);
            if (spawnTeam == playerTeam && masterTriggered &&
                count < static_cast<int>(ARRAYSIZE(matches)))
            {
                matches[count] = spot;
                int nearbyPlayers = 0;
                CBaseEntity* nearby = nullptr;
                while ((nearby = UTIL_FindEntityInSphere(nearby,
                    spot->v.origin, 72.0f)) != nullptr)
                {
                    if (!nearby->IsPlayer() || nearby == player || !nearby->IsAlive())
                        continue;
                    ++nearbyPlayers;
                }
                occupancy[count] = nearbyPlayers;
                ++count;
            }
            spot = FIND_ENTITY_BY_CLASSNAME(spot, spawnClass);
        }
    }

    if (count <= 0)
        return nullptr;

    // Prefer a spawn with no living player nearby. If all team spawns are
    // occupied, choose the least crowded one instead of stacking every
    // respawn at the same origin. Randomize ties to avoid deterministic
    // spawn camping while preserving safe spacing.
    int bestOccupancy = occupancy[0];
    for (int i = 1; i < count; ++i)
        if (occupancy[i] < bestOccupancy)
            bestOccupancy = occupancy[i];

    int best[128] = {};
    int bestCount = 0;
    for (int i = 0; i < count; ++i)
        if (occupancy[i] == bestOccupancy)
            best[bestCount++] = i;

    return matches[best[RANDOM_LONG(0, bestCount - 1)]];
}

bool GunmodCTF_GetSpawnOrigin(CBasePlayer* player, edict_t* spot, Vector& origin)
{
    if (!player || !player->pev || !spot || spot->free)
        return false;

    const float yaw = spot->v.angles.y * 0.01745329252f;
    const Vector forward(std::cos(yaw), std::sin(yaw), 0.0f);
    const Vector right(std::sin(yaw), -std::cos(yaw), 0.0f);
    const Vector offsets[] = {
        right * 56.0f, right * -56.0f,
        forward * -64.0f, forward * 64.0f,
        right * 88.0f, right * -88.0f,
        forward * -96.0f, forward * 96.0f,
        (right + forward) * 72.0f,
        (right - forward) * 72.0f,
        (right * -1.0f + forward) * 72.0f,
        (right * -1.0f - forward) * 72.0f
    };

    // Score each collision-free point by its distance from the nearest living
    // player. This spreads simultaneous respawns even on maps with one spawn
    // entity per team, while keeping all placements close to the team spawn.
    float bestScore = -1.0f;
    Vector bestOrigin = spot->v.origin + Vector(0, 0, 1);
    bool found = false;
    for (unsigned int i = 0; i < ARRAYSIZE(offsets); ++i)
    {
        const Vector candidate = spot->v.origin + offsets[i] + Vector(0, 0, 1);
        TraceResult placement;
        UTIL_TraceHull(candidate, candidate, dont_ignore_monsters,
            1, player->edict(), &placement);
        if (placement.fStartSolid || placement.fAllSolid ||
            placement.flFraction < 1.0f)
            continue;

        // A clear hull is not enough near ledges. Require a walkable floor
        // beneath the candidate so respawn spreading cannot place players
        // beyond a platform edge or on a steep face.
        const Vector floorStart = candidate + Vector(0, 0, 64.0f);
        const Vector floorEnd = candidate - Vector(0, 0, 80.0f);
        TraceResult floor;
        UTIL_TraceLine(floorStart, floorEnd, dont_ignore_monsters,
            player->edict(), &floor);
        const float floorDelta = candidate.z - floor.vecEndPos.z;
        if (floor.flFraction >= 0.98f || floor.vecPlaneNormal[2] <= 0.55f ||
            floorDelta < -80.0f || floorDelta > 64.0f)
            continue;

        float nearestPlayer = 1024.0f * 1024.0f;
        CBaseEntity* nearby = nullptr;
        while ((nearby = UTIL_FindEntityInSphere(nearby, candidate, 160.0f)) != nullptr)
        {
            if (!nearby->IsPlayer() || nearby == player || !nearby->IsAlive())
                continue;
            const Vector delta = nearby->pev->origin - candidate;
            const float distance = delta.x * delta.x + delta.y * delta.y;
            if (distance < nearestPlayer)
                nearestPlayer = distance;
        }

        if (!found || nearestPlayer > bestScore)
        {
            found = true;
            bestScore = nearestPlayer;
            bestOrigin = candidate;
        }
    }

    if (found)
    {
        origin = bestOrigin;
        return true;
    }

    // Last-resort fallback: retain the map's authored spawn position. Same-
    // team collision filtering remains active, so a crowded spawn must not
    // cause teammate hulls to crush one another.
    origin = spot->v.origin + Vector(0, 0, 1);
    return true;
}

int GunmodCTF_GetMapScoreLimit()
{
    return g_iCTFMapScoreLimit;
}

void GunmodCTF_BroadcastState()
{
    char text[128];
    std::snprintf(text, sizeof(text), "CTF | Black Mesa: %d | Opposing Force: %d\n",
        GunmodCTF_GetCaptures(CTF_TEAM_BLACKMESA), GunmodCTF_GetCaptures(CTF_TEAM_OPFOR));
    NotifyAll(text);
}
