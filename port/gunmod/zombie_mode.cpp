#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "gamerules.h"
#include "multiplayer_modes.h"
#include "gunmod_rules.h"
#include "weapons.h"

#include <cstdio>
#include <cstring>
#include <cmath>

namespace GunmodBot
{
void GunmodBot_ResetZombieRoundRelations();
}

void GunmodZombie_GiveSpawnLoadout(CBasePlayer* player, bool preserveInventory = false);

// These HUD message IDs are defined by the game DLL at global scope.
extern int gmsgGameMode;
extern int gmsgTeamInfo;
extern int gmsgTeamNames;

namespace
{
const char* const kZombieTeams[2] = {"Humans", "Zombies"};
cvar_t mp_zombie_roundtime = {"mp_zombie_roundtime", "10", FCVAR_SERVER};
cvar_t mp_zombie_duration = {"mp_zombie_duration", "240", FCVAR_SERVER};
cvar_t mp_zombie_human_health = {"mp_zombie_human_health", "100", FCVAR_SERVER};
cvar_t mp_zombie_infected_health = {"mp_zombie_infected_health", "2000", FCVAR_SERVER};
cvar_t mp_zombie_infected_speed = {"mp_zombie_infected_speed", "360", FCVAR_SERVER};
cvar_t mp_zombie_regen = {"mp_zombie_regen", "20", FCVAR_SERVER};
bool g_zombieCvarsRegistered = false;

struct ZombieOriginalModel
{
    edict_t* entity = nullptr;
    int serial = 0;
    char model[64] = {};
    char humanModel[32] = {};
    bool participant = false;
};

const char* const kHumanHecuModelCandidates[] = {
    // Opposing Force / HECU survivor models.
    "hgrunt", "recon", "grunt", "recruit", "dril",
    "fassn", "massn", "beret", "tower", "shephard",
    // Black Mesa personnel and security faction models, matching CTF assets.
    "ctf_barney", "cl_suit", "ctf_gina", "ctf_gordon", "otis", "ctf_scientist"
};
const char* g_availableHumanHecuModels[ARRAYSIZE(kHumanHecuModelCandidates)] = {};
int g_availableHumanHecuModelCount = 0;

bool IsModelFileAvailable(const char* modelName)
{
    if (!modelName || !modelName[0] ||
        !g_engfuncs.pfnLoadFileForMe || !g_engfuncs.pfnFreeFile)
        return false;

    char modelPath[128];
    std::snprintf(modelPath, sizeof(modelPath), "models/player/%s/%s.mdl",
        modelName, modelName);
    int fileLength = 0;
    byte* fileData = g_engfuncs.pfnLoadFileForMe(modelPath, &fileLength);
    if (!fileData || fileLength <= 0)
    {
        if (fileData)
            g_engfuncs.pfnFreeFile(fileData);
        return false;
    }

    g_engfuncs.pfnFreeFile(fileData);
    return true;
}

void DiscoverHumanHecuModels()
{
    g_availableHumanHecuModelCount = 0;
    for (int i = 0; i < ARRAYSIZE(kHumanHecuModelCandidates); ++i)
    {
        const char* modelName = kHumanHecuModelCandidates[i];
        if (!IsModelFileAvailable(modelName))
            continue;

        g_availableHumanHecuModels[g_availableHumanHecuModelCount++] = modelName;
        char modelPath[128];
        std::snprintf(modelPath, sizeof(modelPath), "models/player/%s/%s.mdl",
            modelName, modelName);
        PRECACHE_MODEL(modelPath);
    }

    // The stock Half-Life HECU multiplayer model is the compatibility
    // fallback. It is expected to exist in every supported Valve game install.
    if (g_availableHumanHecuModelCount == 0)
    {
        g_availableHumanHecuModels[g_availableHumanHecuModelCount++] = "hgrunt";
        PRECACHE_MODEL("models/player/hgrunt/hgrunt.mdl");
    }
}
ZombieOriginalModel g_zombieOriginalModels[33] = {};
struct ZombieCoopLoadoutState
{
    edict_t* entity = nullptr;
    int serial = 0;
    bool granted = false;
};
ZombieCoopLoadoutState g_zombieCoopLoadouts[33] = {};

const char* const kCountdownSounds[11] = {nullptr, "vox/one.wav", "vox/two.wav", "vox/three.wav", "vox/four.wav", "vox/five.wav", "vox/six.wav", "vox/seven.wav", "vox/eight.wav", "vox/nine.wav", "vox/ten.wav"};
const char* const kZombieVictorySound = "buttons/bell1.wav";
const char* const kZombieDefeatSound = "buttons/button10.wav";
const char* const kZombieMusicTrack = "media/Half-Life01.mp3";

// Reuse the stock Half-Life zombie NPC voice set for player infection events.
const char* const kZombieAlertSounds[] = {
    "zombie/zo_alert10.wav", "zombie/zo_alert20.wav", "zombie/zo_alert30.wav"
};
const char* const kZombieAttackSounds[] = {
    "zombie/zo_attack1.wav", "zombie/zo_attack2.wav"
};
const char* const kZombieClawHitSounds[] = {
    "zombie/claw_strike1.wav", "zombie/claw_strike2.wav", "zombie/claw_strike3.wav"
};
const char* const kZombiePainSounds[] = {
    "zombie/zo_pain1.wav", "zombie/zo_pain2.wav"
};
float g_zombiePainSoundNext[33] = {};
struct ZombiePendingRespawn
{
    edict_t* entity = nullptr;
    int serial = 0;
    bool pendingRespawn = false;
    bool pendingObserver = false;
    Vector origin = g_vecZero;
    Vector angles = g_vecZero;
    float actionTime = 0.0f;
};
ZombiePendingRespawn g_zombiePendingRespawn[33] = {};

void PlayZombieVoice(CBasePlayer* player, const char* const* sounds, int count)
{
    if (!player || !player->pev || !sounds || count <= 0)
        return;
    const int selected = RANDOM_LONG(0, count - 1);
    EMIT_SOUND(player->edict(), CHAN_VOICE, sounds[selected], VOL_NORM, ATTN_NORM);
}

void PlayZombieClawHit(CBasePlayer* player)
{
    if (!player || !player->pev)
        return;
    const int selected = RANDOM_LONG(0, ARRAYSIZE(kZombieClawHitSounds) - 1);
    EMIT_SOUND(player->edict(), CHAN_ITEM, kZombieClawHitSounds[selected], VOL_NORM, ATTN_NORM);
}

float g_zombieEquipmentNextCheck[33] = {};

bool IsZombie(const CBasePlayer* player);

void EnforceZombieEquipment(CBasePlayer* player)
{
    if (!player || !player->pev || !player->IsAlive() || !IsZombie(player))
        return;

    // The suit is a mode-wide requirement, not a pickup. Restore its ownership
    // bit even if another inventory path stripped the player during a round.
    player->SetJustSuit();

    CBasePlayerWeapon* crowbar = nullptr;
    for (int weaponId = 1; weaponId < MAX_WEAPONS; ++weaponId)
    {
        CBasePlayerWeapon* weapon = player->WeaponById(weaponId);
        if (!weapon)
            continue;

        const char* weaponName = weapon->pszName();
        if (weaponName && !stricmp(weaponName, "weapon_crowbar"))
        {
            crowbar = weapon;
            continue;
        }

        // Defensive cleanup for any script/admin/custom pickup path that
        // bypassed GameRules::CanHavePlayerItem.
        player->RemovePlayerItem(weapon, true);
        UTIL_Remove(weapon);
    }

    if (!crowbar)
    {
        player->GiveNamedItem("weapon_crowbar");
        for (int weaponId = 1; weaponId < MAX_WEAPONS; ++weaponId)
        {
            CBasePlayerWeapon* weapon = player->WeaponById(weaponId);
            if (weapon && weapon->pszName() &&
                !stricmp(weapon->pszName(), "weapon_crowbar"))
            {
                crowbar = weapon;
                break;
            }
        }
    }

    if (crowbar && player->m_pActiveItem != crowbar)
        player->SelectItem("weapon_crowbar");
}

bool IsZombie(const CBasePlayer* player)
{
    return player && !stricmp(player->m_szTeamName, kZombieTeams[1]);
}

bool IsHuman(const CBasePlayer* player)
{
    return player && !stricmp(player->m_szTeamName, kZombieTeams[0]);
}

bool IsZombieRoundParticipant(CBasePlayer* player)
{
    if (!player || !player->edict())
        return false;
    const int index = player->entindex();
    if (index <= 0 || index >= static_cast<int>(ARRAYSIZE(g_zombieOriginalModels)))
        return false;
    const ZombieOriginalModel& original = g_zombieOriginalModels[index];
    return original.entity == player->edict() &&
        original.serial == player->edict()->serialnumber &&
        original.participant;
}

void ForceZombiePlayerModel(CBasePlayer* player)
{
    if (!player || !player->pev || !player->edict())
        return;

    const int playerIndex = player->entindex();
    const char* modelName = IsZombie(player) ? "zombie" : "hgrunt";
    if (IsHuman(player) && playerIndex > 0 &&
        playerIndex < static_cast<int>(ARRAYSIZE(g_zombieOriginalModels)) &&
        g_zombieOriginalModels[playerIndex].entity == player->edict() &&
        g_zombieOriginalModels[playerIndex].serial == player->edict()->serialnumber &&
        g_zombieOriginalModels[playerIndex].humanModel[0])
        modelName = g_zombieOriginalModels[playerIndex].humanModel;

    char* userInfo = g_engfuncs.pfnGetInfoKeyBuffer(player->edict());
    if (userInfo)
        g_engfuncs.pfnSetClientKeyValue(playerIndex, userInfo, "model",
            const_cast<char*>(modelName));

    char modelPath[128];
    std::snprintf(modelPath, sizeof(modelPath), "models/player/%s/%s.mdl",
        modelName, modelName);
    const char* currentModelPath = STRING(player->pev->model);
    if (!currentModelPath || stricmp(currentModelPath, modelPath) != 0)
    {
        SET_MODEL(player->edict(), modelPath);
        // Model changes invalidate player sequence/gait indices. Rebuild the
        // locomotion animation through CBasePlayer's normal animation path.
        player->pev->gaitsequence = 0;
        player->pev->frame = 0.0f;
        player->pev->framerate = 1.0f;
        player->SetAnimation(PLAYER_IDLE);
        player->ResetSequenceInfo();
    }
}

void BroadcastZombieMessage(const char* message)
{
    if (!gpGlobals || !message)
        return;
    for (int i = 1; i <= gpGlobals->maxClients; ++i)
    {
        CBasePlayer* player = static_cast<CBasePlayer*>(UTIL_PlayerByIndex(i));
        if (player && player->pev)
            ClientPrint(player->pev, HUD_PRINTCENTER, message);
    }
}

void ApplyZombieAtmosphere(CBasePlayer* player)
{
    (void)player;
    // Darken the actual world lighting with a slow, subtle pulse instead of
    // repeatedly covering the player's view with a full-screen fade.
    LIGHT_STYLE(0, "g");
}

void PlayZombieMusic(CBasePlayer* player)
{
    if (!player || !player->pev || !g_engfuncs.pfnClientCommand)
        return;
    char command[96];
    std::snprintf(command, sizeof(command), "mp3 loop %s\n", kZombieMusicTrack);
    g_engfuncs.pfnClientCommand(player->edict(), command);
}

void StopZombieMusic(CBasePlayer* player)
{
    if (!player || !player->pev || !g_engfuncs.pfnClientCommand)
        return;
    char command[] = "mp3 stop\n";
    g_engfuncs.pfnClientCommand(player->edict(), command);
}

void PlayZombieResult(CBasePlayer* player, bool won)
{
    if (!player || !player->pev) return;
    const char* command = won ? "spk buttons/bell1.wav\n" : "spk buttons/button10.wav\n";
    if (g_engfuncs.pfnClientCommand)
        g_engfuncs.pfnClientCommand(player->edict(), const_cast<char*>(command));
    StopZombieMusic(player);
}

void PlayZombieCountdownSound(int number)
{
    if (!gpGlobals || number < 1 || number > 10)
        return;

    // Emit once from the world so every connected player hears the cue.
    edict_t* world = g_engfuncs.pfnPEntityOfEntIndex
        ? g_engfuncs.pfnPEntityOfEntIndex(0) : nullptr;
    if (world)
        EMIT_SOUND(world, CHAN_VOICE, kCountdownSounds[number], VOL_NORM, ATTN_NONE);
}

void SetZombieTeam(CBasePlayer* player, bool zombie, bool announce, bool giveLoadout = true, bool applyModel = true)
{
    if (!player || !player->pev)
        return;

    const char* team = zombie ? kZombieTeams[1] : kZombieTeams[0];
    const bool wasZombie = IsZombie(player);
    char* userInfo = g_engfuncs.pfnGetInfoKeyBuffer(player->edict());
    if (!userInfo)
        return;
    const int playerIndex = player->entindex();
    if (playerIndex > 0 && playerIndex < static_cast<int>(ARRAYSIZE(g_zombieOriginalModels)))
    {
        ZombieOriginalModel& original = g_zombieOriginalModels[playerIndex];
        if (original.entity != player->edict() ||
            original.serial != player->edict()->serialnumber)
        {
            original = {};
            original.entity = player->edict();
            original.serial = player->edict()->serialnumber;
        }
        original.participant = true;

        // Preserve the player's pre-Infection model once. Pick one installed
        // HECU model per player and keep it stable across respawns/map rounds.
        if (!original.model[0] && g_engfuncs.pfnInfoKeyValue)
        {
            const char* currentModel = g_engfuncs.pfnInfoKeyValue(userInfo, "model");
            if (currentModel && currentModel[0])
                std::snprintf(original.model, sizeof(original.model), "%s", currentModel);
        }
        if (!original.humanModel[0] && g_availableHumanHecuModelCount > 0)
        {
            const int selected = RANDOM_LONG(0, g_availableHumanHecuModelCount - 1);
            std::snprintf(original.humanModel, sizeof(original.humanModel), "%s",
                g_availableHumanHecuModels[selected]);
        }
    }

    if (!((zombie && wasZombie) || (!zombie && IsHuman(player))))
    {
        std::snprintf(player->m_szTeamName, sizeof(player->m_szTeamName), "%s", team);
        g_engfuncs.pfnSetClientKeyValue(player->entindex(), userInfo, "team", team);
        if (giveLoadout && player->IsAlive())
            GunmodZombie_GiveSpawnLoadout(player);
    }

    // Apply the server-authoritative role model after team assignment.
    // Death handling can defer this until the actual respawn to preserve the
    // player's normal death animation on the original human model.
    if (applyModel)
        ForceZombiePlayerModel(player);

    MESSAGE_BEGIN(MSG_ALL, gmsgTeamInfo);
        WRITE_BYTE(player->entindex());
        WRITE_STRING(team);
    MESSAGE_END();

    if (player->IsAlive())
    {
        float health = zombie ? mp_zombie_infected_health.value : mp_zombie_human_health.value;
        if (health < 1.0f) health = 1.0f;
        player->pev->health = health;
        player->pev->max_health = health;
        if (zombie) { player->pev->armorvalue = 0.0f; player->pev->maxspeed = mp_zombie_infected_speed.value; player->pev->gravity = 0.85f; }
        else player->pev->gravity = 1.0f;
    }

    if (zombie && !wasZombie)
        PlayZombieVoice(player, kZombieAlertSounds, ARRAYSIZE(kZombieAlertSounds));

    if (announce)
    {
        const char* name = STRING(player->pev->netname);
        ALERT(at_console, "Gunmod Zombie: %s has become %s.\n",
            name ? name : "player", team);
    }
}
}

namespace
{
// Find a nearby player-sized position that does not overlap another living
// player. Prefer the exact requested origin; only move a respawn when that
// position is occupied. This keeps infection respawns visually local while
// preventing player hulls from being stacked into an immovable pile.
bool FindZombieClearSpawn(CBasePlayer* player, const Vector& preferred, Vector& result)
{
    if (!player || !player->edict() || !gpGlobals)
        return false;

    static const Vector offsets[] = {
        Vector(0, 0, 0),
        Vector(56, 0, 0), Vector(0, 56, 0), Vector(-56, 0, 0), Vector(0, -56, 0),
        Vector(80, 56, 0), Vector(-80, 56, 0), Vector(80, -56, 0), Vector(-80, -56, 0),
        Vector(112, 0, 0), Vector(0, 112, 0), Vector(-112, 0, 0), Vector(0, -112, 0),
        Vector(56, 112, 0), Vector(-56, 112, 0), Vector(56, -112, 0), Vector(-56, -112, 0),
        Vector(160, 0, 0), Vector(0, 160, 0), Vector(-160, 0, 0), Vector(0, -160, 0)
    };

    float bestSeparation = -1.0f;
    Vector bestOrigin = preferred;
    bool foundWorldClear = false;

    for (unsigned int offsetIndex = 0;
         offsetIndex < sizeof(offsets) / sizeof(offsets[0]); ++offsetIndex)
    {
        Vector candidate = preferred + offsets[offsetIndex];

        // Validate map geometry independently of other players. Player
        // separation is measured explicitly below so a crowded preferred
        // point does not make every alternative appear start-solid.
        TraceResult floor;
        UTIL_TraceLine(candidate + Vector(0, 0, 36),
            candidate - Vector(0, 0, 96), ignore_monsters,
            player->edict(), &floor);
        if (floor.fStartSolid || floor.flFraction >= 0.98f ||
            floor.vecPlaneNormal[2] < 0.55f)
            continue;
        candidate.z = floor.vecEndPos.z + 1.0f;

        TraceResult hull;
        UTIL_TraceHull(candidate, candidate, ignore_monsters, 1,
            player->edict(), &hull);
        if (hull.fStartSolid || hull.fAllSolid)
            continue;

        foundWorldClear = true;
        float nearestPlayerDistance = 1.0e30f;
        bool overlapsPlayer = false;
        for (int i = 1; i <= gpGlobals->maxClients; ++i)
        {
            CBasePlayer* other = static_cast<CBasePlayer*>(UTIL_PlayerByIndex(i));
            if (!other || other == player || !other->IsPlayer() ||
                other->IsObserver() || !other->IsAlive())
                continue;

            const Vector delta = other->pev->origin - candidate;
            if (std::fabs(delta.z) >= 72.0f)
                continue;
            const float distanceSquared = delta.x * delta.x + delta.y * delta.y;
            if (distanceSquared < nearestPlayerDistance)
                nearestPlayerDistance = distanceSquared;
            if (distanceSquared < 48.0f * 48.0f)
                overlapsPlayer = true;
        }

        if (!overlapsPlayer)
        {
            result = candidate;
            return true;
        }

        if (nearestPlayerDistance > bestSeparation)
        {
            bestSeparation = nearestPlayerDistance;
            bestOrigin = candidate;
        }
    }

    // If the map has no fully clear point nearby, choose the world-clear
    // candidate with the greatest player separation rather than exact overlap.
    if (foundWorldClear)
    {
        result = bestOrigin;
        return true;
    }
    return false;
}
}

class CGunmodZombieGameRules : public CHalfLifeMultiplay
{
public:
    CGunmodZombieGameRules()
    {
        m_roundStarted = false;
        m_countdownStarted = false;
        m_lastCountdown = -1;
        m_nextRoundTime = 0.0f;
        m_roundEndPending = false;
        m_roundEndTime = 0.0f;
        m_nextZombieRegenTime = 0.0f;
        ALERT(at_console, "Gunmod Zombie: independent infection rules initialized.\n");
    }

    edict_t* GetPlayerSpawnSpot(CBasePlayer* player) override
    {
        edict_t* spot = CHalfLifeMultiplay::GetPlayerSpawnSpot(player);
        if (player && player->pev)
        {
            Vector separatedOrigin;
            if (FindZombieClearSpawn(player, player->pev->origin, separatedOrigin))
                UTIL_SetOrigin(player->pev, separatedOrigin);
        }
        return spot;
    }

    bool IsMultiplayer() override { return true; }
    bool IsDeathmatch() override { return true; }
    bool IsCoOp() override { return false; }
    bool IsTeamplay() override { return true; }
    const char* GetGameDescription() override { return "Gunmod Zombie Infection"; }

    void ClientUserInfoChanged(CBasePlayer* player, char* info) override
    {
        CHalfLifeMultiplay::ClientUserInfoChanged(player, info);
        if (player && (IsZombie(player) || IsHuman(player)))
        {
            // Re-apply the role model after the engine processes userinfo so
            // clients cannot replace the Infection model through the model key.
            ForceZombiePlayerModel(player);
        }
    }

    bool FPlayerCanTakeDamage(CBasePlayer* player, CBaseEntity* attacker) override
    {
        if (!player || !attacker || attacker == player)
            return CHalfLifeMultiplay::FPlayerCanTakeDamage(player, attacker);

        // Resolve both direct player attacks and player-owned projectiles /
        // damage entities. Teammate protection must cover splash damage too,
        // not only hits where the attacker argument is the player edict.
        CBasePlayer* attackingPlayer = nullptr;
        if (attacker->IsPlayer())
            attackingPlayer = static_cast<CBasePlayer*>(attacker);
        else if (attacker->pev && attacker->pev->owner)
        {
            CBaseEntity* owner = CBaseEntity::Instance(attacker->pev->owner);
            if (owner && owner->IsPlayer())
                attackingPlayer = static_cast<CBasePlayer*>(owner);
        }

        if (!attackingPlayer)
            return CHalfLifeMultiplay::FPlayerCanTakeDamage(player, attacker);

        // Same-team damage is always zero in Infection, including grenades,
        // rockets and other player-owned damage sources. This is independent
        // of global mp_friendlyfire settings.
        if ((IsZombie(attackingPlayer) && IsZombie(player)) ||
            (IsHuman(attackingPlayer) && IsHuman(player)))
            return false;

        if (IsZombie(attackingPlayer) && IsHuman(player))
        {
            // Zombie claw hits are lethal infections. Route the lethal damage
            // through the normal death pipeline using world as attacker so
            // PlayerKilled records the death exactly once and queues the
            // infected player's same-position zombie respawn.
            CBasePlayerWeapon* activeWeapon = attackingPlayer->m_pActiveItem;
            if (activeWeapon && activeWeapon->pszName() &&
                stricmp(activeWeapon->pszName(), "weapon_crowbar") == 0)
            {
                PlayZombieVoice(attackingPlayer, kZombieAttackSounds, ARRAYSIZE(kZombieAttackSounds));
                PlayZombieClawHit(attackingPlayer);
                entvars_t* world = VARS(INDEXENT(0));
                DamageInfo infectionDamage{9999.0f, DMG_CLUB};
                player->TakeDamage(world, world, infectionDamage);
                return false;
            }
            return true;
        }

        if (IsZombie(player) && IsHuman(attackingPlayer))
        {
            const int index = player->entindex();
            if (index > 0 && index < static_cast<int>(ARRAYSIZE(g_zombiePainSoundNext)) &&
                gpGlobals && gpGlobals->time >= g_zombiePainSoundNext[index])
            {
                g_zombiePainSoundNext[index] = gpGlobals->time + 0.6f;
                PlayZombieVoice(player, kZombiePainSounds, ARRAYSIZE(kZombiePainSounds));
            }
            return true;
        }

        // Opposing infection teams can always damage one another, regardless
        // of mp_friendlyfire or the stock teamplay damage gate.
        return true;
    }

    bool CanHavePlayerItem(CBasePlayer* player, CBasePlayerWeapon* weapon) override
    {
        if (IsZombie(player))
        {
            // Only the role crowbar is permitted. Every firearm and custom
            // weapon pickup is rejected; the crowbar is also the only weapon
            // the role-enforcement pass will retain.
            return weapon && weapon->pszName() &&
                !stricmp(weapon->pszName(), "weapon_crowbar");
        }
        return CHalfLifeMultiplay::CanHavePlayerItem(player, weapon);
    }

    bool CanHaveItem(CBasePlayer* player, CItem* item) override
    {
        if (IsZombie(player))
            return false;
        return CHalfLifeMultiplay::CanHaveItem(player, item);
    }

    bool CanHaveAmmo(CBasePlayer* player, const char* ammoName) override
    {
        if (IsZombie(player))
            return false;
        return CHalfLifeMultiplay::CanHaveAmmo(player, ammoName);
    }

    bool PlayerCanDropWeapon(CBasePlayer* player) override
    {
        if (IsZombie(player))
            return false;
        return CHalfLifeMultiplay::PlayerCanDropWeapon(player);
    }

    void PlayerSpawn(CBasePlayer* player) override
    {
        CHalfLifeMultiplay::PlayerSpawn(player);
        if (!player || !player->pev)
            return;

        // Every Infection participant receives HEV suit ownership, regardless
        // of team, inventory preservation, or previous round state.
        player->SetJustSuit();

        const bool assignedInitialHuman = !IsZombie(player) && !IsHuman(player);
        if (assignedInitialHuman)
            SetZombieTeam(player, false, false, false);

        if (IsZombie(player))
        {
            // Re-apply the zombie userinfo model after every respawn.
            // This call deliberately suppresses team-change loadout handling;
            // the single spawn loadout is granted once at the end below.
            SetZombieTeam(player, true, false, false);
            float health = mp_zombie_infected_health.value;
            if (health < 1.0f) health = 1.0f;
            player->pev->health = health;
            player->pev->max_health = health;
            player->pev->armorvalue = 0.0f;
            player->pev->maxspeed = mp_zombie_infected_speed.value;
            player->pev->gravity = 0.85f;
        }
        else
        {
            // The engine assigns models/player.mdl during CBasePlayer::Spawn.
            // Re-apply the forced HECU human model after that base lifecycle.
            SetZombieTeam(player, false, false, false);
            float health = mp_zombie_human_health.value;
            if (health < 1.0f) health = 1.0f;
            player->pev->health = health;
            player->pev->max_health = health;
            player->pev->gravity = 1.0f;
        }

        // Every life receives exactly one role loadout. Team assignment above
        // is intentionally configured not to grant a second copy.
        if (player->IsAlive())
        {
            GunmodZombie_GiveSpawnLoadout(player);
            if (IsZombie(player))
                EnforceZombieEquipment(player);
        }
    }

    void PlayerKilled(CBasePlayer* victim, entvars_t* killer, entvars_t* inflictor) override
    {
        if (!victim || !victim->pev)
        {
            CHalfLifeMultiplay::PlayerKilled(victim, killer, inflictor);
            return;
        }

        const bool wasZombie = IsZombie(victim);
        const Vector deathOrigin = victim->pev->origin;
        const Vector deathAngles = victim->pev->angles;
        CHalfLifeMultiplay::PlayerKilled(victim, killer, inflictor);

        const int index = victim->entindex();
        if (index <= 0 || index >= static_cast<int>(ARRAYSIZE(g_zombiePendingRespawn)))
            return;

        ZombiePendingRespawn& pending = g_zombiePendingRespawn[index];
        pending = {};
        pending.entity = victim->edict();
        pending.serial = victim->edict()->serialnumber;
        pending.origin = deathOrigin;
        pending.angles = deathAngles;

        if (wasZombie)
        {
            // A dead zombie is eliminated for the remainder of this round.
            // Move them into GoldSrc's normal multiplayer observer system.
            pending.pendingObserver = true;
            pending.actionTime = gpGlobals ? gpGlobals->time + 0.65f : 0.0f;
            return;
        }

        // Every human death (infection, weapon, NPC, fall, world, etc.)
        // first completes the normal human death animation. Team conversion
        // is deliberately deferred until immediately before the respawn so
        // teammates still see a dead human rather than a living zombie model.
        pending.pendingRespawn = true;
        pending.actionTime = gpGlobals ? gpGlobals->time + 0.65f : 0.0f;

        MESSAGE_BEGIN(MSG_PVS, SVC_TEMPENTITY, &deathOrigin.x, static_cast<edict_t*>(nullptr));
            WRITE_BYTE(TE_BLOODSTREAM);
            WRITE_COORD(deathOrigin.x);
            WRITE_COORD(deathOrigin.y);
            WRITE_COORD(deathOrigin.z + 24.0f);
            WRITE_COORD(0);
            WRITE_COORD(0);
            WRITE_COORD(1);
            WRITE_BYTE(247);
            WRITE_BYTE(100);
        MESSAGE_END();
    }

    bool FPlayerCanRespawn(CBasePlayer* player) override
    {
        // Respawns are exclusively controlled by the Infection round state:
        // humans return as zombies; eliminated zombies remain observers.
        return false;
    }

    void InitHUD(CBasePlayer* player) override
    {
        if (!player)
            return;
        CHalfLifeMultiplay::InitHUD(player);
        MESSAGE_BEGIN(MSG_ONE, gmsgGameMode, nullptr, player->edict());
            WRITE_BYTE(1);
        MESSAGE_END();
        if (m_roundStarted && !m_roundEndPending) { ApplyZombieAtmosphere(player); PlayZombieMusic(player); }
        MESSAGE_BEGIN(MSG_ONE, gmsgTeamNames, nullptr, player->edict());
            WRITE_BYTE(2);
            WRITE_STRING(kZombieTeams[0]);
            WRITE_STRING(kZombieTeams[1]);
        MESSAGE_END();

        for (int i = 1; i <= gpGlobals->maxClients; ++i)
        {
            CBasePlayer* other = static_cast<CBasePlayer*>(UTIL_PlayerByIndex(i));
            if (!other || (!IsZombie(other) && !IsHuman(other)))
                continue;
            MESSAGE_BEGIN(MSG_ONE, gmsgTeamInfo, nullptr, player->edict());
                WRITE_BYTE(other->entindex());
                WRITE_STRING(other->m_szTeamName);
            MESSAGE_END();
        }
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

    int PlayerRelationship(CBaseEntity* first, CBaseEntity* second) override
    {
        if (!first || !second || !first->IsPlayer() || !second->IsPlayer())
            return GR_NOTTEAMMATE;
        const CBasePlayer* a = static_cast<CBasePlayer*>(first);
        const CBasePlayer* b = static_cast<CBasePlayer*>(second);
        return (IsZombie(a) && IsZombie(b)) || (IsHuman(a) && IsHuman(b))
            ? GR_TEAMMATE : GR_NOTTEAMMATE;
    }

    int GetTeamIndex(const char* teamName) override
    {
        if (!teamName) return -1;
        if (!stricmp(teamName, kZombieTeams[0])) return 0;
        if (!stricmp(teamName, kZombieTeams[1])) return 1;
        return -1;
    }

    const char* GetIndexedTeamName(int index) override
    {
        return index >= 0 && index < 2 ? kZombieTeams[index] : "";
    }

    bool IsValidTeam(const char* teamName) override
    {
        return GetTeamIndex(teamName) >= 0;
    }

    void Think() override
    {
        CHalfLifeMultiplay::Think();
        if (!gpGlobals)
            return;

        // Complete queued human-to-zombie respawns and zombie eliminations
        // outside PlayerKilled/TakeDamage callbacks.
        for (int i = 1; i <= gpGlobals->maxClients && i < static_cast<int>(ARRAYSIZE(g_zombiePendingRespawn)); ++i)
        {
            ZombiePendingRespawn& pending = g_zombiePendingRespawn[i];
            if ((!pending.pendingRespawn && !pending.pendingObserver) ||
                (pending.actionTime > 0.0f && gpGlobals->time < pending.actionTime))
                continue;

            CBasePlayer* player = static_cast<CBasePlayer*>(UTIL_PlayerByIndex(i));
            if (!player || player->edict() != pending.entity ||
                player->edict()->serialnumber != pending.serial)
            {
                pending = {};
                continue;
            }

            const Vector destination = pending.origin;
            const Vector viewAngles = pending.angles;
            const bool respawnAsZombie = pending.pendingRespawn;
            const bool enterObserver = pending.pendingObserver;
            pending = {};

            if (respawnAsZombie)
            {
                // Now the human death is complete: switch the server team and
                // userinfo first, then enter the ordinary Spawn lifecycle.
                // PlayerSpawn will therefore select the zombie model, stats,
                // crowbar loadout and team state from the very first frame.
                SetZombieTeam(player, true, true, false, false);
                player->pev->iuser1 = 0;
                player->pev->iuser2 = 0;
                player->m_afPhysicsFlags = 0;
                player->Spawn();
                Vector separatedOrigin = destination;
                if (FindZombieClearSpawn(player, destination, separatedOrigin))
                    UTIL_SetOrigin(player->pev, separatedOrigin);
                else
                    UTIL_SetOrigin(player->pev, destination);
                player->pev->angles = viewAngles;
                player->pev->v_angle = viewAngles;
                player->pev->velocity = g_vecZero;
                player->pev->fixangle = 1;
                continue;
            }

            if (enterObserver && !player->IsObserver())
                player->StartObserver(destination, viewAngles);
        }

        if (m_roundEndPending)
        {
            if (gpGlobals->time >= m_roundEndTime)
            {
                // Restart only the match: keep the current map and server
                // session alive, restore every connected player to human,
                // and use the normal Spawn path to reset health/inventory.
                for (int i = 1; i <= gpGlobals->maxClients; ++i)
                {
                    CBasePlayer* player = static_cast<CBasePlayer*>(UTIL_PlayerByIndex(i));
                    if (!player || !player->IsPlayer() || !IsZombieRoundParticipant(player))
                        continue;

                    const int playerIndex = player->entindex();
                    if (playerIndex > 0 && playerIndex < static_cast<int>(ARRAYSIZE(g_zombiePendingRespawn)))
                        g_zombiePendingRespawn[playerIndex] = {};

                    // Re-admit players eliminated as zombies, as well as
                    // living players, into the next round as humans.
                    player->pev->iuser1 = 0;
                    player->pev->iuser2 = 0;
                    player->m_afPhysicsFlags = 0;
                    player->pev->effects &= ~EF_NODRAW;
                    SetZombieTeam(player, false, false, false);
                    player->Spawn();
                }

                GunmodBot::GunmodBot_ResetZombieRoundRelations();
                m_roundStarted = false;
                m_countdownStarted = false;
                m_lastCountdown = -1;
                m_nextRoundTime = 0.0f;
                m_nextZombieRegenTime = 0.0f;
                m_roundEndPending = false;
                m_roundEndTime = 0.0f;
                m_roundDeadline = 0.0f;
                BroadcastZombieMessage("僵尸感染模式：新一局即将开始！\n");
            }
            return;
        }

        int livingHumans = 0;
        int livingZombies = 0;
        int livingPlayers = 0;
        int connectedPlayers = 0;
        int realConnectedPlayers = 0;
        int livingRealPlayers = 0;
        int pendingRealRespawns = 0;
        CBasePlayer* candidates[33] = {};
        int candidateCount = 0;

        for (int i = 1; i <= gpGlobals->maxClients && i < 33; ++i)
        {
            CBasePlayer* player = static_cast<CBasePlayer*>(UTIL_PlayerByIndex(i));
            if (!player || !player->IsPlayer() || !IsZombieRoundParticipant(player))
                continue;

            ++connectedPlayers;
            player->SetJustSuit();
            const int equipmentIndex = player->entindex();
            if (IsZombie(player) && player->IsAlive() &&
                equipmentIndex > 0 &&
                equipmentIndex < static_cast<int>(ARRAYSIZE(g_zombieEquipmentNextCheck)) &&
                gpGlobals->time >= g_zombieEquipmentNextCheck[equipmentIndex])
            {
                g_zombieEquipmentNextCheck[equipmentIndex] = gpGlobals->time + 0.25f;
                EnforceZombieEquipment(player);
            }
            const bool isRealPlayer = (player->edict()->v.flags & FL_FAKECLIENT) == 0;
            if (isRealPlayer)
                ++realConnectedPlayers;

            if (player->IsObserver() || !player->IsAlive())
            {
                // A human who has died but is waiting for the short death
                // animation before becoming a zombie is still in this round.
                const int playerIndex = player->entindex();
                if (isRealPlayer && playerIndex > 0 &&
                    playerIndex < static_cast<int>(ARRAYSIZE(g_zombiePendingRespawn)) &&
                    g_zombiePendingRespawn[playerIndex].pendingRespawn)
                    ++pendingRealRespawns;
                continue;
            }

            ++livingPlayers;
            if (isRealPlayer)
                ++livingRealPlayers;
            if (IsZombie(player))
                ++livingZombies;
            else
            {
                if (!IsHuman(player))
                    SetZombieTeam(player, false, false);
                ++livingHumans;
                candidates[candidateCount++] = player;
            }
        }

        if (m_roundStarted && gpGlobals->time >= m_nextZombieRegenTime)
        {
            m_nextZombieRegenTime = gpGlobals->time + 1.0f;
            float maximumHealth = mp_zombie_infected_health.value;
            if (maximumHealth < 1.0f) maximumHealth = 1.0f;
            float regeneration = mp_zombie_regen.value;
            if (regeneration < 0.0f) regeneration = 0.0f;
            for (int i = 1; i <= gpGlobals->maxClients && i < 33; ++i)
            {
                CBasePlayer* player = static_cast<CBasePlayer*>(UTIL_PlayerByIndex(i));
                if (!player || !player->IsAlive() || !IsZombie(player)) continue;
                player->pev->max_health = maximumHealth;
                player->pev->health += regeneration;
                if (player->pev->health > maximumHealth) player->pev->health = maximumHealth;
            }
        }

        if (!m_roundStarted)
        {
            if (livingPlayers < 2)
            {
                m_countdownStarted = false;
                m_nextRoundTime = 0.0f;
                m_lastCountdown = -1;
            }

            if (livingPlayers >= 2 && !m_countdownStarted)
            {
                m_countdownStarted = true;
                float duration = mp_zombie_roundtime.value;
                if (duration < 1.0f) duration = 1.0f;
                m_nextRoundTime = gpGlobals->time + duration;
                m_lastCountdown = -1;
                BroadcastZombieMessage("僵尸感染模式：准备阶段开始！\n");
            }

            if (m_countdownStarted)
            {
                const int remaining = static_cast<int>(m_nextRoundTime - gpGlobals->time + 0.999f);
                if (remaining > 0 && remaining <= 10 && remaining != m_lastCountdown)
                {
                    m_lastCountdown = remaining;
                    BroadcastZombieMessage(UTIL_VarArgs("僵尸感染模式：%d\n", remaining));
                    PlayZombieCountdownSound(remaining);
                }
            }

            if (m_countdownStarted && gpGlobals->time >= m_nextRoundTime && candidateCount > 0)
            {
                for (int i = 0; i < candidateCount; ++i)
                    SetZombieTeam(candidates[i], false, false);
                // One infected per nine connected players (minimum one).
                // Below nine players retain the classic single first zombie.
                int initialZombieCount = connectedPlayers >= 9 ? connectedPlayers / 9 : 1;
                if (initialZombieCount < 1) initialZombieCount = 1;
                if (initialZombieCount > candidateCount) initialZombieCount = candidateCount;
                for (int i = 0; i < initialZombieCount; ++i)
                {
                    const int selected = RANDOM_LONG(i, candidateCount - 1);
                    CBasePlayer* swap = candidates[i];
                    candidates[i] = candidates[selected];
                    candidates[selected] = swap;
                    SetZombieTeam(candidates[i], true, true);
                }
                m_roundStarted = true;
                // Team assignment has just changed. Clear every Bot's cached
                // hostile target so the next AI scan uses the new Infection
                // team relationships instead of attacking former teammates.
                GunmodBot::GunmodBot_ResetZombieRoundRelations();
                const float roundDuration = mp_zombie_duration.value;
                m_roundDeadline = roundDuration > 0.0f
                    ? gpGlobals->time + roundDuration : 0.0f;
                m_countdownStarted = false;
                m_lastCountdown = -1;
                BroadcastZombieMessage("僵尸感染模式：游戏正式开始！\n");
                for (int i = 1; i <= gpGlobals->maxClients; ++i)
                {
                    CBasePlayer* player = static_cast<CBasePlayer*>(UTIL_PlayerByIndex(i));
                    if (player && player->IsPlayer()) { ApplyZombieAtmosphere(player); PlayZombieMusic(player); }
                }
                m_nextZombieRegenTime = gpGlobals->time + 1.0f;
                ALERT(at_console, "Gunmod Zombie: round started with %d players.\n", livingPlayers);
            }
            return;
        }

        if (connectedPlayers < 2)
        {
            m_countdownStarted = false;
            m_nextRoundTime = 0.0f;
            m_lastCountdown = -1;
        }

        const bool timeExpired = m_roundDeadline > 0.0f &&
            gpGlobals->time >= m_roundDeadline && livingHumans > 0 && livingZombies > 0;
        const bool allRealPlayersEliminated = realConnectedPlayers > 0
            ? (livingRealPlayers + pendingRealRespawns) == 0
            : (connectedPlayers > 0 && livingPlayers == 0);
        // Zombies have no respawn path: once the final living zombie is
        // eliminated while humans remain, award the round to the humans.
        const bool allZombiesEliminated = livingZombies == 0 && livingHumans > 0;
        if (allRealPlayersEliminated || allZombiesEliminated || timeExpired)
        {
            const bool zombiesWon = livingHumans == 0;
            m_roundEndPending = true;
            m_roundEndTime = gpGlobals->time + 5.0f;
            m_roundDeadline = 0.0f;
            if (timeExpired && !zombiesWon)
                BroadcastZombieMessage("僵尸感染模式：人类成功坚持到时间！人类胜利！本局将在数秒后重新开始。\n");
            else
                BroadcastZombieMessage(zombiesWon
                    ? "僵尸感染模式：僵尸胜利！本局将在数秒后重新开始。\n"
                    : "僵尸感染模式：人类胜利！本局将在数秒后重新开始。\n");
            for (int i = 1; i <= gpGlobals->maxClients; ++i)
            {
                CBasePlayer* player = static_cast<CBasePlayer*>(UTIL_PlayerByIndex(i));
                if (!player || !player->IsPlayer()) continue;
                PlayZombieResult(player, IsZombie(player) == zombiesWon);
            }
            ALERT(at_console, "Gunmod Zombie: %s win; round ended.\n", zombiesWon ? "Zombies" : "Humans");
        }
    }

private:
    bool m_roundStarted = false;
    bool m_countdownStarted = false;
    int m_lastCountdown = -1;
    float m_nextRoundTime = 0.0f;
    bool m_roundEndPending = false;
    float m_roundEndTime = 0.0f;
    float m_roundDeadline = 0.0f;
    float m_nextZombieRegenTime = 0.0f;
};

bool GunmodZombie_RestorePlayerModel(CBasePlayer* player)
{
    if (!player || !player->pev)
        return false;

    const int playerIndex = player->entindex();
    if (playerIndex <= 0 || playerIndex >= static_cast<int>(ARRAYSIZE(g_zombieOriginalModels)))
        return false;

    ZombieOriginalModel& original = g_zombieOriginalModels[playerIndex];
    if (original.entity != player->edict() ||
        original.serial != player->edict()->serialnumber)
        return false;

    char* userInfo = g_engfuncs.pfnGetInfoKeyBuffer(player->edict());
    if (!userInfo)
        return false;

    // Report whether Infection actually owned this player's model. The
    // destination mode uses this to decide whether its own randomizer needs
    // one fresh selection, without rerolling on ordinary respawns.
    const bool hadInfectionModel = original.humanModel[0] != '\0';

    // Clear the Infection skin selection even if the player had no model key
    // saved on entry. If a prior model was saved, restore it exactly.
    if (original.model[0])
    {
        g_engfuncs.pfnSetClientKeyValue(playerIndex, userInfo, "model", original.model);
        char modelPath[128];
        std::snprintf(modelPath, sizeof(modelPath), "models/player/%s/%s.mdl",
            original.model, original.model);
        SET_MODEL(player->edict(), modelPath);
    }
    original.model[0] = '\0';
    original.humanModel[0] = '\0';
    return hadInfectionModel;
}

void GunmodZombie_RegisterCVars()
{
    if (g_zombieCvarsRegistered)
        return;
    g_zombieCvarsRegistered = true;
    CVAR_REGISTER(&mp_zombie_roundtime);
    CVAR_REGISTER(&mp_zombie_duration);
    CVAR_REGISTER(&mp_zombie_human_health);
    CVAR_REGISTER(&mp_zombie_infected_health);
    CVAR_REGISTER(&mp_zombie_infected_speed);
    CVAR_REGISTER(&mp_zombie_regen);
}

CGameRules* GunmodZombie_InstallGameRules()
{
    GunmodZombie_RegisterCVars();
    LIGHT_STYLE(0, "g");
    // Discover installed HECU player models before precaching. This avoids
    // fatal missing-model errors on installations without Opposing Force.
    DiscoverHumanHecuModels();
    PRECACHE_MODEL("models/player/zombie/zombie.mdl");
    for (int i = 1; i <= 10; ++i)
        PRECACHE_SOUND(kCountdownSounds[i]);
    PRECACHE_SOUND(kZombieVictorySound);
    PRECACHE_SOUND(kZombieDefeatSound);
    for (int i = 0; i < ARRAYSIZE(kZombieAlertSounds); ++i)
        PRECACHE_SOUND(kZombieAlertSounds[i]);
    for (int i = 0; i < ARRAYSIZE(kZombieAttackSounds); ++i)
        PRECACHE_SOUND(kZombieAttackSounds[i]);
    for (int i = 0; i < ARRAYSIZE(kZombieClawHitSounds); ++i)
        PRECACHE_SOUND(kZombieClawHitSounds[i]);
    for (int i = 0; i < ARRAYSIZE(kZombiePainSounds); ++i)
        PRECACHE_SOUND(kZombiePainSounds[i]);
    ALERT(at_console, "Gunmod Zombie: installing independent infection GameRules.\n");
    return new CGunmodZombieGameRules();
}

bool GunmodZombie_IsActive()
{
    return GunmodModes_ZombieEnabled();
}


bool GunmodZombie_IsPlayerZombie(CBasePlayer* player)
{
    return IsZombie(player);
}

bool GunmodZombie_AreTeammates(CBasePlayer* first, CBasePlayer* second)
{
    if (!GunmodZombie_IsActive() || !first || !second || first == second)
        return false;
    return (IsZombie(first) && IsZombie(second)) ||
        (IsHuman(first) && IsHuman(second));
}

int GunmodZombie_ShouldCollide(edict_t* touched, edict_t* other)
{
    if (!GunmodZombie_IsActive() || !touched || !other)
        return -1;

    CBaseEntity* first = CBaseEntity::Instance(touched);
    CBaseEntity* second = CBaseEntity::Instance(other);
    if (!first || !second || !first->IsPlayer() || !second->IsPlayer())
        return -1;

    CBasePlayer* firstPlayer = static_cast<CBasePlayer*>(first);
    CBasePlayer* secondPlayer = static_cast<CBasePlayer*>(second);
    const bool sameZombieTeam = IsZombie(firstPlayer) && IsZombie(secondPlayer);
    const bool sameHumanTeam = IsHuman(firstPlayer) && IsHuman(secondPlayer);

    // Teammates pass through one another, but retain normal entity hitboxes,
    // weapon traces, damage rules, use interactions and world collision.
    // Opposing teams still collide physically as usual.
    return (sameZombieTeam || sameHumanTeam) ? 0 : -1;
}

void GunmodZombie_GiveSpawnLoadout(CBasePlayer* player, bool preserveInventory)
{
    if (!player || !player->pev)
        return;

    // Infection zombies still need the HEV suit ownership bit: Featureful's
    // stock HUD uses it to expose health/armor status to the local player.
    // Grant it before the Co-op once-only loadout guard as well, so inventory
    // restoration cannot leave an infected player without the status HUD.
    if (IsZombie(player))
        player->SetJustSuit();

    if (preserveInventory)
    {
        const int index = player->entindex();
        if (index <= 0 || index >= static_cast<int>(ARRAYSIZE(g_zombieCoopLoadouts)))
            return;
        ZombieCoopLoadoutState& state = g_zombieCoopLoadouts[index];
        if (state.entity != player->edict() || state.serial != player->edict()->serialnumber)
        {
            state = {};
            state.entity = player->edict();
            state.serial = player->edict()->serialnumber;
        }
        if (state.granted)
            return;
        state.granted = true;
    }

    // Non-Co-op multiplayer owns its full spawn inventory. Co-op preserves
    // its shared-pickup and saved-inventory rules while receiving the random
    // five-weapon starter set once per player.
    if (!preserveInventory)
        player->RemoveAllItems(STRIP_ALL_ITEMS);

    if (IsZombie(player))
    {
        player->SetJustSuit();
        player->GiveNamedItem("weapon_crowbar");
        player->pev->armorvalue = 0.0f;
        player->pev->maxspeed = mp_zombie_infected_speed.value;
        player->pev->gravity = 0.85f;
        player->pev->max_health = mp_zombie_infected_health.value;
        ClientPrint(player->pev, HUD_PRINTCENTER,
            "你的身份：僵尸\n获得武器：撬棍\n");
        return;
    }

    // Build the pool from Gunmod's active weapon allow-list. This keeps the
    // Infection randomizer synchronized with mp_allow_weapon / feature config
    // instead of maintaining a second hard-coded list that can grant disabled
    // or omit newly supported weapons. Names here are Featureful entity classes.
    const char* kHumanWeaponPool[64] = {};
    const int kPoolCount = GunmodRules_GetAllowedWeapons(
        kHumanWeaponPool, static_cast<int>(ARRAYSIZE(kHumanWeaponPool)));
    if (kPoolCount <= 0)
    {
        ClientPrint(player->pev, HUD_PRINTCENTER,
            "僵尸感染模式：当前没有允许使用的武器，请检查武器配置。\n");
        ALERT(at_error, "Gunmod Zombie: weapon allow-list is empty; cannot grant survivor loadout.\n");
        return;
    }
    int indices[64];
    for (int i = 0; i < kPoolCount; ++i)
        indices[i] = i;

    const char* grantedNames[5] = {};
    int granted = 0;

    // Suppress AddToPlayerDefault's automatic pickup message while granting;
    // we send one explicit notification below so all five icons appear once,
    // including weapons whose entity class uses the exhaustible add path.
    const bool previousHidePickups = player->m_hidePickups;
    player->m_hidePickups = true;

    // Partial Fisher-Yates shuffle. Continue through the shuffled pool until
    // five registered weapon entities have actually been granted.
    for (int i = 0; i < kPoolCount && granted < 5; ++i)
    {
        const int selected = RANDOM_LONG(i, kPoolCount - 1);
        const int swap = indices[i];
        indices[i] = indices[selected];
        indices[selected] = swap;

        const char* classname = kHumanWeaponPool[indices[i]];
        player->GiveNamedItem(classname);
        CBasePlayerWeapon* weapon = player->GetWeaponByName(classname);
        if (!weapon)
            continue;

        // Fill both the magazine and reserve pools. GiveAmmo enforces the
        // weapon/ammo registry's real carry limit rather than overflowing it.
        const int maxClip = weapon->iMaxClip();
        if (weapon->UsesClip() && maxClip > 0)
            weapon->m_iClip = maxClip;

        if (weapon->pszAmmo1() && weapon->pszAmmo1()[0])
            player->GiveAmmo(9999, weapon->pszAmmo1());
        if (weapon->pszAmmo2() && weapon->pszAmmo2()[0])
            player->GiveAmmo(9999, weapon->pszAmmo2());

        grantedNames[granted++] = weapon->pszName();

        // Use Featureful's native weapon-pickup history message. The client
        // resolves WeaponId() through its weapon_<classname>.txt HUD manifest
        // and displays the same icon used by the weapon-selection HUD.
        if (!previousHidePickups)
        {
            MESSAGE_BEGIN(MSG_ONE, gmsgWeapPickup, nullptr, player->pev);
                WRITE_BYTE(weapon->WeaponId());
            MESSAGE_END();
        }
    }

    player->m_hidePickups = previousHidePickups;

    if (granted > 0)
    {
        char message[512];
        std::snprintf(message, sizeof(message),
            "你的身份：人类\n随机获得武器（%d/5）：\n", granted);
        for (int i = 0; i < granted; ++i)
        {
            const char* name = grantedNames[i] ? grantedNames[i] : "未知武器";
            const size_t used = std::strlen(message);
            if (used < sizeof(message) - 1)
                std::snprintf(message + used, sizeof(message) - used, "%s%s\n",
                    i == 0 ? "" : "、", name);
        }
        ClientPrint(player->pev, HUD_PRINTCENTER, message);
    }

    // A malformed/partial registry must never silently claim that five were
    // granted. Keep a diagnostic for server logs and preserve the normal suit.
    if (granted != 5)
        ALERT(at_error, "Gunmod Zombie: only %d of 5 random survivor weapons were granted.\n", granted);

    if (!preserveInventory)
        player->SetJustSuit();
}
