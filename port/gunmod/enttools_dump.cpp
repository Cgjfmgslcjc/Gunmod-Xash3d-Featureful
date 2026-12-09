#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "saverestore.h"
#include "enttools_dump.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <cstdarg>
#include <cmath>

namespace
{
bool IsValidOwnerId(const char* ownerId)
{
    if (!ownerId || !*ownerId || strlen(ownerId) > 32)
        return false;
    for (const unsigned char* p = reinterpret_cast<const unsigned char*>(ownerId); *p; ++p)
        if (*p < 33 || *p > 126)
            return false;
    return true;
}

bool WildcardMatchInsensitive(const char* pattern, const char* value)
{
    if (!pattern || !*pattern)
        return true;
    if (!value)
        value = "";

    const char* star = nullptr;
    const char* retry = nullptr;
    while (*value)
    {
        if (*pattern == '?' || std::tolower(static_cast<unsigned char>(*pattern)) ==
                              std::tolower(static_cast<unsigned char>(*value)))
        {
            ++pattern;
            ++value;
        }
        else if (*pattern == '*')
        {
            star = pattern++;
            retry = value;
        }
        else if (star)
        {
            pattern = star + 1;
            value = ++retry;
        }
        else
            return false;
    }
    while (*pattern == '*')
        ++pattern;
    return *pattern == '\0';
}

bool EntityMatchesPattern(const CBaseEntity* entity, const char* pattern)
{
    if (!pattern || !*pattern)
        return true;
    const char* classname = entity && entity->pev && entity->pev->classname
        ? STRING(entity->pev->classname) : "";
    const char* targetname = entity && entity->pev && entity->pev->targetname
        ? STRING(entity->pev->targetname) : "";
    return WildcardMatchInsensitive(pattern, classname) ||
           WildcardMatchInsensitive(pattern, targetname);
}

cvar_t mp_enttools_enable = {"mp_enttools_enable", "0", FCVAR_SERVER};
cvar_t mp_enttools_maxfire = {"mp_enttools_maxfire", "5", FCVAR_SERVER};
cvar_t mp_enttools_players = {"mp_enttools_players", "0", FCVAR_SERVER};
cvar_t mp_enttools_lockmapentities = {"mp_enttools_lockmapentities", "0", FCVAR_SERVER};
cvar_t mp_enttools_checkowner = {"mp_enttools_checkowner", "0", FCVAR_SERVER};
cvar_t mp_enttools_checkmodels = {"mp_enttools_checkmodels", "0", FCVAR_SERVER};

void DumpPrint(edict_t* client, const char* format, ...);

bool ParseStateArgument(const char* text, int& state)
{
    if (!text || !*text)
        return false;
    char* end = nullptr;
    const long parsed = strtol(text, &end, 10);
    if (!end || *end != '\0' || parsed < GUNMOD_ENTTOOLS_MAP ||
        parsed > GUNMOD_ENTTOOLS_IMPORTED)
        return false;
    state = static_cast<int>(parsed);
    return true;
}


void GetSessionOwnerId(edict_t* player, char* output, size_t outputSize)
{
    if (!output || outputSize == 0)
        return;
    output[0] = '\0';
    if (!player)
        return;

    const int userId = GETPLAYERUSERID(player);
    if (userId > 0)
        snprintf(output, outputSize, "uid:%d", userId);
    else
        snprintf(output, outputSize, "client:%d", ENTINDEX(player));
}

bool IsSessionOwnerOnline(const char* ownerId)
{
    if (!IsValidOwnerId(ownerId))
        return false;

    for (int index = 1; index <= gpGlobals->maxClients; ++index)
    {
        edict_t* player = g_engfuncs.pfnPEntityOfEntIndex(index);
        if (!player || player->free || !player->pvPrivateData)
            continue;

        char currentOwner[33];
        GetSessionOwnerId(player, currentOwner, sizeof(currentOwner));
        if (strcmp(currentOwner, ownerId) == 0)
            return true;
    }
    return false;
}

void EntCreateClientCommand(edict_t* player)
{
    if (!player || player->free || !player->pvPrivateData)
        return;
    if (CMD_ARGC() < 2)
    {
        DumpPrint(player, "Usage: ent_create <classname> <key> <value> [<key> <value> ...] [| <postspawn key> <value> ...]\n");
        return;
    }
    if (CMD_ARGC() > 96)
    {
        DumpPrint(player, "ent_create: too many arguments\n");
        return;
    }

    const char* className = CMD_ARGV(1);
    if (!className || !*className)
    {
        DumpPrint(player, "ent_create: classname is empty\n");
        return;
    }

    edict_t* ent = CREATE_NAMED_ENTITY(ALLOC_STRING(className));
    if (!ent || ent->free)
    {
        DumpPrint(player, "ent_create: invalid entity '%s'\n", className);
        return;
    }

    const float yaw = player->v.angles[1] * (3.14159265358979323846f / 180.0f);
    const Vector origin = player->v.origin + Vector(100.0f * std::cos(yaw),
                                                       100.0f * std::sin(yaw), 25.0f);
    UTIL_SetOrigin(&ent->v, origin);

    int arg = 2;
    for (; arg + 1 < CMD_ARGC(); arg += 2)
    {
        if (strcmp(CMD_ARGV(arg), "|") == 0)
        {
            ++arg;
            break;
        }

        KeyValueData keyValue{};
        keyValue.szClassName = const_cast<char*>(STRING(ent->v.classname));
        keyValue.szKeyName = const_cast<char*>(CMD_ARGV(arg));
        keyValue.szValue = const_cast<char*>(CMD_ARGV(arg + 1));
        keyValue.fHandled = false;
        DispatchKeyValue(ent, &keyValue);
        if (keyValue.fHandled)
            DumpPrint(player, "value \"%s\" set to \"%s\"\n", keyValue.szKeyName, keyValue.szValue);
    }

    if (arg < CMD_ARGC() && strcmp(CMD_ARGV(arg), "|") == 0)
        ++arg;
    if (arg < CMD_ARGC() && arg + 1 >= CMD_ARGC())
    {
        ent->v.flags |= FL_KILLME;
        DumpPrint(player, "ent_create: key/value arguments must be paired\n");
        return;
    }

    if (!ent->v.targetname)
    {
        char safeName[33]{};
        const char* playerName = STRING(player->v.netname);
        for (int i = 0; i < 32 && playerName && playerName[i]; ++i)
        {
            const unsigned char ch = static_cast<unsigned char>(playerName[i]);
            const char lower = static_cast<char>(std::tolower(ch));
            safeName[i] = (lower >= 'a' && lower <= 'z') ? lower : '_';
        }

        char generatedName[128];
        snprintf(generatedName, sizeof(generatedName), "%s_%d_e%d",
                 safeName[0] ? safeName : "player", GETPLAYERUSERID(player), ENTINDEX(ent));
        ent->v.targetname = ALLOC_STRING(generatedName);
        DumpPrint(player, "Created targetname %s\n", generatedName);
    }

    DispatchSpawn(ent);
    if (ent->free)
    {
        DumpPrint(player, "ent_create: entity was removed during Spawn\n");
        return;
    }
    g_engfuncs.pfnDropToFloor(ent);
    if (!ent->free)
        DispatchThink(ent);
    if (!ent->free)
        g_engfuncs.pfnDropToFloor(ent);

    for (; arg + 1 < CMD_ARGC(); arg += 2)
    {
        KeyValueData keyValue{};
        keyValue.szClassName = const_cast<char*>(STRING(ent->v.classname));
        keyValue.szKeyName = const_cast<char*>(CMD_ARGV(arg));
        keyValue.szValue = const_cast<char*>(CMD_ARGV(arg + 1));
        keyValue.fHandled = false;
        DispatchKeyValue(ent, &keyValue);
        if (keyValue.fHandled)
            DumpPrint(player, "postspawn value \"%s\" set to \"%s\"\n", keyValue.szKeyName, keyValue.szValue);
    }
    if (arg < CMD_ARGC())
    {
        ent->v.flags |= FL_KILLME;
        DumpPrint(player, "ent_create: postspawn key/value arguments must be paired\n");
        return;
    }

    if (ent->free || (ent->v.flags & FL_KILLME))
    {
        DumpPrint(player, "ent_create: entity did not survive creation\n");
        return;
    }

    CBaseEntity* entity = CBaseEntity::Instance(ent);
    char ownerId[33];
    GetSessionOwnerId(player, ownerId, sizeof(ownerId));
    if (entity && IsValidOwnerId(ownerId))
        GunmodEntTools_SetOwner(entity, GUNMOD_ENTTOOLS_TEMPORARY, ownerId);

    DumpPrint(player, "Created %d: %s, targetname %s (owner %s)\n",
              ENTINDEX(ent), className,
              ent->v.targetname ? STRING(ent->v.targetname) : "(none)",
              ownerId[0] ? ownerId : "(none)");
}


void EntFireHelp(edict_t* player)
{
    DumpPrint(player, "ent_fire <index|!index_serial|!cross|pattern> <command> [values]\n");
    DumpPrint(player, "Commands: health gravity movetype solid rename settarget setmodel set touch use\n");
    DumpPrint(player, "          movehere moveup move drop2floor becomeowner becomeenemy becomeaiment relink\n");
    DumpPrint(player, "          hullmin hullmax rendercolor renderamt renderfx rendermode angles\n");
    DumpPrint(player, "          setflag clearflag setspawnflag clearspawnflag\n");
}

bool EntToolsModelAllowed(const char* model)
{
    if (mp_enttools_checkmodels.value == 0.0f || !model || !*model)
        return true;
    if (model[0] == '*')
        return false; // Brush submodels need engine model-table validation; fail closed.
    const char* extension = strrchr(model, '.');
    return extension && (stricmp(extension, ".mdl") == 0 || stricmp(extension, ".spr") == 0);
}

bool ParseEntFireBit(const char* text, unsigned int& bit)
{
    if (!text || !*text)
        return false;
    char* end = nullptr;
    const long value = strtol(text, &end, 10);
    if (!end || *end != '\0' || value < 0 || value > 31)
        return false;
    bit = static_cast<unsigned int>(value);
    return true;
}

bool ApplyEntFireAction(edict_t* player, edict_t* target, const char* command)
{
    if (!player || !target || target->free || !command)
        return false;

    const int argc = CMD_ARGC();
    const char* value = argc > 3 ? CMD_ARGV(3) : "";

    if (stricmp(command, "health") == 0)
    {
        if (argc != 4) return false;
        target->v.health = static_cast<float>(atof(value));
    }
    else if (stricmp(command, "gravity") == 0)
    {
        if (argc != 4) return false;
        target->v.gravity = static_cast<float>(atof(value));
    }
    else if (stricmp(command, "movetype") == 0)
    {
        if (argc != 4) return false;
        target->v.movetype = atoi(value);
    }
    else if (stricmp(command, "solid") == 0)
    {
        if (argc != 4) return false;
        target->v.solid = atoi(value);
    }
    else if (stricmp(command, "rename") == 0)
    {
        if (argc != 4) return false;
        target->v.targetname = ALLOC_STRING(value);
    }
    else if (stricmp(command, "settarget") == 0)
    {
        if (argc != 4) return false;
        target->v.target = ALLOC_STRING(value);
    }
    else if (stricmp(command, "setmodel") == 0)
    {
        if (argc != 4) return false;
        if (!EntToolsModelAllowed(value))
        {
            DumpPrint(player, "ent_fire: model rejected by mp_enttools_checkmodels: %s\n", value);
            return true;
        }
        SET_MODEL(target, value);
    }
    else if (stricmp(command, "set") == 0)
    {
        if (argc != 5) return false;
        KeyValueData keyValue{};
        keyValue.szClassName = const_cast<char*>(STRING(target->v.classname));
        keyValue.szKeyName = const_cast<char*>(CMD_ARGV(3));
        keyValue.szValue = const_cast<char*>(CMD_ARGV(4));
        keyValue.fHandled = false;
        DispatchKeyValue(target, &keyValue);
        if (keyValue.fHandled)
            DumpPrint(player, "value set successfully\n");
    }
    else if (stricmp(command, "touch") == 0 || stricmp(command, "use") == 0)
    {
        if (argc != 3 && argc != 4) return false;
        edict_t* other = argc == 4 ? nullptr : player;
        if (argc == 4)
        {
            CBaseEntity* otherEntity = FindDumpEntity(CMD_ARGV(3), player);
            if (!otherEntity)
            {
                DumpPrint(player, "ent_fire: other entity '%s' not found\n", CMD_ARGV(3));
                return true;
            }
            other = otherEntity->edict();
        }
        if (stricmp(command, "touch") == 0)
            DispatchTouch(target, other);
        else
            DispatchUse(target, other);
    }
    else if (stricmp(command, "movehere") == 0)
    {
        if (argc != 3) return false;
        const float yaw = player->v.angles[1] * (3.14159265358979323846f / 180.0f);
        const Vector origin = player->v.origin + Vector(100.0f * std::cos(yaw),
                                                           100.0f * std::sin(yaw), 25.0f);
        UTIL_SetOrigin(&target->v, origin);
    }
    else if (stricmp(command, "drop2floor") == 0)
    {
        if (argc != 3) return false;
        g_engfuncs.pfnDropToFloor(target);
    }
    else if (stricmp(command, "moveup") == 0 || stricmp(command, "move") == 0)
    {
        if (argc < 3 || argc > 5) return false;
        const float distance = argc >= 4 ? static_cast<float>(atof(CMD_ARGV(3))) : 25.0f;
        target->v.origin.z += distance;
        if (argc >= 5)
        {
            const float yaw = player->v.angles[1] * (3.14159265358979323846f / 180.0f);
            const float horizontal = static_cast<float>(atof(CMD_ARGV(4)));
            target->v.origin = target->v.origin + Vector(std::cos(yaw), std::sin(yaw), 0.0f) * horizontal;
        }
    }
    else if (stricmp(command, "becomeowner") == 0 ||
             stricmp(command, "becomeenemy") == 0 ||
             stricmp(command, "becomeaiment") == 0)
    {
        if (argc != 3 && argc != 4) return false;
        edict_t* other = player;
        if (argc == 4)
        {
            CBaseEntity* otherEntity = FindDumpEntity(CMD_ARGV(3), player);
            if (!otherEntity) return false;
            other = otherEntity->edict();
        }
        if (stricmp(command, "becomeowner") == 0) target->v.owner = other;
        else if (stricmp(command, "becomeenemy") == 0) target->v.enemy = other;
        else target->v.aiment = other;
    }
    else if (stricmp(command, "relink") == 0)
    {
        if (argc != 3) return false;
        UTIL_SetOrigin(&target->v, target->v.origin);
    }
    else if (stricmp(command, "hullmin") == 0 || stricmp(command, "hullmax") == 0 ||
             stricmp(command, "rendercolor") == 0 || stricmp(command, "angles") == 0)
    {
        if (argc != 6) return false;
        float x = static_cast<float>(atof(CMD_ARGV(3)));
        float y = static_cast<float>(atof(CMD_ARGV(4)));
        float z = static_cast<float>(atof(CMD_ARGV(5)));
        if (stricmp(command, "hullmin") == 0) target->v.mins = Vector(x, y, z);
        else if (stricmp(command, "hullmax") == 0) target->v.maxs = Vector(x, y, z);
        else if (stricmp(command, "rendercolor") == 0) target->v.rendercolor = Vector(x, y, z);
        else target->v.angles = Vector(x, y, z);
    }
    else if (stricmp(command, "renderamt") == 0)
    {
        if (argc != 4) return false;
        target->v.renderamt = static_cast<float>(atof(value));
    }
    else if (stricmp(command, "renderfx") == 0)
    {
        if (argc != 4) return false;
        target->v.renderfx = atoi(value);
    }
    else if (stricmp(command, "rendermode") == 0)
    {
        if (argc != 4) return false;
        target->v.rendermode = atoi(value);
    }
    else if (stricmp(command, "setflag") == 0 || stricmp(command, "clearflag") == 0 ||
             stricmp(command, "setspawnflag") == 0 || stricmp(command, "clearspawnflag") == 0)
    {
        unsigned int bit = 0;
        if (argc != 4 || !ParseEntFireBit(value, bit)) return false;
        const unsigned int mask = 1U << bit;
        if (stricmp(command, "setflag") == 0) target->v.flags |= mask;
        else if (stricmp(command, "clearflag") == 0) target->v.flags &= ~mask;
        else if (stricmp(command, "setspawnflag") == 0) target->v.spawnflags |= mask;
        else target->v.spawnflags &= ~mask;
    }
    else
        return false;

    return true;
}

void EntFireClientCommand(edict_t* player)
{
    if (!player || player->free || !player->pvPrivateData)
        return;
    if (CMD_ARGC() < 3)
    {
        DumpPrint(player, "Usage: ent_fire <index|!index_serial|!cross|pattern> <command> [values]\n");
        if (CMD_ARGC() == 2 && stricmp(CMD_ARGV(1), "help") == 0)
            EntFireHelp(player);
        return;
    }

    const char* selector = CMD_ARGV(1);
    const char* action = CMD_ARGV(2);
    if (stricmp(action, "help") == 0)
    {
        EntFireHelp(player);
        return;
    }

    char callerOwnerId[33];
    GetSessionOwnerId(player, callerOwnerId, sizeof(callerOwnerId));
    const int ownerMode = static_cast<int>(mp_enttools_checkowner.value);
    const bool lockMapEntities = mp_enttools_lockmapentities.value != 0.0f;
    const bool allowPlayerTargets = mp_enttools_players.value != 0.0f;
    const int maxActions = static_cast<int>(mp_enttools_maxfire.value);
    if (maxActions <= 0)
    {
        DumpPrint(player, "ent_fire: mp_enttools_maxfire is zero; no actions allowed\n");
        return;
    }

    char* end = nullptr;
    strtol(selector, &end, 10);
    const bool numeric = end && *end == '\0' && end != selector;
    const bool single = numeric || selector[0] == '!';
    int count = 0;

    if (single)
    {
        CBaseEntity* entity = FindDumpEntity(selector, player);
        if (!entity)
        {
            DumpPrint(player, "ent_fire: entity '%s' not found\n", selector);
            return;
        }

        const bool ownerOnline = IsSessionOwnerOnline(entity->m_szEntToolsOwner);
        if (!GunmodEntTools_CanFireEntity(entity, callerOwnerId, ownerOnline, ownerMode,
                                          lockMapEntities, allowPlayerTargets))
        {
            DumpPrint(player, "ent_fire: permission denied for entity %d\n", ENTINDEX(entity->edict()));
            return;
        }

        if (!ApplyEntFireAction(player, entity->edict(), action))
            DumpPrint(player, "ent_fire: invalid arguments or unknown command '%s'\n", action);
        else
            DumpPrint(player, "entity %d\n", ENTINDEX(entity->edict()));
        return;
    }

    for (int index = gpGlobals->maxClients + 1;
         index < gpGlobals->maxEntities && count < maxActions; ++index)
    {
        edict_t* targetEdict = g_engfuncs.pfnPEntityOfEntIndex(index);
        if (!targetEdict || targetEdict->free)
            continue;
        CBaseEntity* entity = CBaseEntity::Instance(targetEdict);
        if (!entity || !EntityMatchesPattern(entity, selector))
            continue;

        const bool ownerOnline = IsSessionOwnerOnline(entity->m_szEntToolsOwner);
        if (!GunmodEntTools_CanFireEntity(entity, callerOwnerId, ownerOnline, ownerMode,
                                          lockMapEntities, allowPlayerTargets))
            continue;

        if (!ApplyEntFireAction(player, targetEdict, action))
        {
            DumpPrint(player, "ent_fire: invalid arguments or unknown command '%s'\n", action);
            return;
        }
        DumpPrint(player, "entity %d\n", index);
        ++count;
    }

    if (count == 0)
        DumpPrint(player, "ent_fire: no matching permitted entities\n");
}

void EntChownServerCommand()
{
    if (mp_enttools_enable.value == 0.0f)
    {
        ALERT(at_console, "Entity Tools are disabled; set mp_enttools_enable 1 to enable them.\n");
        return;
    }
    if (CMD_ARGC() != 6)
    {
        ALERT(at_console, "Usage: ent_chown <oldowner|*> <pattern|*> <newowner|-> <oldstate> <newstate>\n");
        return;
    }

    int oldState = 0;
    int newState = 0;
    if (!ParseStateArgument(CMD_ARGV(4), oldState) ||
        !ParseStateArgument(CMD_ARGV(5), newState))
    {
        ALERT(at_console, "ent_chown: states must be 0, 1 or 2\n");
        return;
    }

    const char* oldOwner = CMD_ARGV(1);
    const char* pattern = CMD_ARGV(2);
    const char* newOwner = CMD_ARGV(3);
    if (strcmp(oldOwner, "*") == 0)
        oldOwner = "";
    if (strcmp(pattern, "*") == 0)
        pattern = "";
    if (strcmp(newOwner, "-") == 0)
        newOwner = "";

    if (newState != GUNMOD_ENTTOOLS_MAP && !IsValidOwnerId(newOwner))
    {
        ALERT(at_console, "ent_chown: new owner must be a printable ID of at most 32 characters\n");
        return;
    }

    const int changed = GunmodEntTools_ChangeOwner(oldOwner, pattern, newOwner,
                                                    oldState, newState);
    if (changed < 0)
        ALERT(at_console, "ent_chown: invalid owner/state arguments\n");
    else
        ALERT(at_console, "ent_chown: changed ownership on %d entities\n", changed);
}

void EntRunGCServerCommand()
{
    if (mp_enttools_enable.value == 0.0f)
    {
        ALERT(at_console, "Entity Tools are disabled; set mp_enttools_enable 1 to enable them.\n");
        return;
    }
    if (CMD_ARGC() > 2)
    {
        ALERT(at_console, "Usage: ent_rungc [owner_uid]\n");
        return;
    }
    const char* ownerId = CMD_ARGC() == 2 ? CMD_ARGV(1) : "";
    const int removed = GunmodEntTools_RunGC(ownerId);
    if (removed < 0)
        ALERT(at_console, "ent_rungc: invalid owner ID\n");
    else
        ALERT(at_console, "ent_rungc: marked %d temporary entities for removal\n", removed);
}

void DumpPrint(edict_t* player, const char* format, ...)
{
    char buffer[512];
    va_list args;
    va_start(args, format);
    const int length = vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    if (length < 0)
        return;
    buffer[sizeof(buffer) - 1] = '\0';
    CLIENT_PRINTF(player, print_console, buffer);
}

size_t FieldElementSize(int type)
{
    switch (type)
    {
    case FIELD_FLOAT:
    case FIELD_TIME: return sizeof(float);
    case FIELD_STRING:
    case FIELD_MODELNAME:
    case FIELD_SOUNDNAME: return sizeof(string_t);
    case FIELD_ENTITY: return sizeof(EOFFSET);
    case FIELD_CLASSPTR:
    case FIELD_EVARS:
    case FIELD_EDICT:
    case FIELD_POINTER: return sizeof(void*);
    case FIELD_EHANDLE: return sizeof(EHANDLE);
    case FIELD_VECTOR:
    case FIELD_POSITION_VECTOR: return sizeof(float) * 3;
    case FIELD_INTEGER: return sizeof(int);
    case FIELD_BOOLEAN:
    case FIELD_CHARACTER: return sizeof(byte);
    case FIELD_SHORT: return sizeof(short);
    case FIELD_FUNCTION: return 0; // member-function pointer layout is ABI-specific
    case FIELD_INT64: return sizeof(std::uint64_t);
    default: return 0;
    }
}

bool IsFieldEmpty(const TYPEDESCRIPTION* field, const void* data)
{
    const size_t elementSize = FieldElementSize(field->fieldType);
    if (!elementSize || field->fieldSize <= 0)
        return false;
    const unsigned char* bytes = static_cast<const unsigned char*>(data);
    const size_t total = elementSize * static_cast<size_t>(field->fieldSize);
    for (size_t i = 0; i < total; ++i)
        if (bytes[i] != 0)
            return false;
    return true;
}

edict_t* FindCrossEntity(edict_t* player)
{
    if (!player)
        return nullptr;

    edict_t* closest = nullptr;
    float maxDot = 0.94f;
    Vector forward;
    UTIL_MakeVectorsPrivate(player->v.v_angle, forward, nullptr, nullptr);
    const Vector viewPos = player->v.origin + player->v.view_ofs;
    float maxLength = 1000.0f;

    TraceResult trace;
    UTIL_TraceLine(viewPos, viewPos + forward * 1000.0f, missile, player, &trace);
    closest = trace.pHit;
    maxLength = (viewPos - trace.vecEndPos).Length() + 30.0f;

    for (int i = 1; i < gpGlobals->maxEntities; ++i)
    {
        edict_t* candidate = g_engfuncs.pfnPEntityOfEntIndex(i);
        if (!candidate || candidate->free || candidate == player)
            continue;
        if (candidate->v.solid == SOLID_BSP || candidate->v.movetype == MOVETYPE_PUSHSTEP ||
            candidate->v.movetype == MOVETYPE_FOLLOW)
            continue;

        const Vector origin = VecBModelOrigin(&candidate->v);
        Vector lineOfSight = origin - viewPos;
        const float distance = lineOfSight.Length();
        if (distance > maxLength || distance <= 0.0f)
            continue;

        lineOfSight = UTIL_ClampVectorToBox(lineOfSight, candidate->v.size * 0.5f);
        const float dot = DotProduct(lineOfSight, forward);
        if (dot <= maxDot)
            continue;

        TraceResult visibility;
        UTIL_TraceLine(viewPos, origin, missile, player, &visibility);
        if ((visibility.vecEndPos - viewPos).Length() + 30.0f < distance)
            continue;

        closest = candidate;
        maxDot = dot;
    }

    return closest;
}

CBaseEntity* FindDumpEntity(const char* selector, edict_t* player)
{
    if (!selector || !*selector)
        return nullptr;

    if (stricmp(selector, "!cross") == 0)
        return CBaseEntity::Instance(FindCrossEntity(player));

    if (selector[0] == '!' && selector[1])
    {
        char* end = nullptr;
        const long index = strtol(selector + 1, &end, 10);
        if (end && *end == '_' && index >= 0 && index < gpGlobals->maxEntities)
        {
            char* serialEnd = nullptr;
            const long serial = strtol(end + 1, &serialEnd, 10);
            if (serialEnd && *serialEnd == '\0' && serial >= 0)
            {
                edict_t* ent = g_engfuncs.pfnPEntityOfEntIndex(static_cast<int>(index));
                if (ent && !ent->free && ent->serialnumber == serial)
                    return CBaseEntity::Instance(ent);
            }
            return nullptr;
        }
    }

    char* end = nullptr;
    const long index = strtol(selector, &end, 10);
    if (end && *end == '\0')
    {
        if (index < 0 || index >= gpGlobals->maxEntities)
            return nullptr;
        edict_t* ent = g_engfuncs.pfnPEntityOfEntIndex(static_cast<int>(index));
        return ent && !ent->free ? CBaseEntity::Instance(ent) : nullptr;
    }

    CBaseEntity* found = UTIL_FindEntityByTargetname(nullptr, selector);
    if (found)
        return found;
    return UTIL_FindEntityByClassname(nullptr, selector);
}

class CGunmodEntityDumper final : public CSave
{
public:
    CGunmodEntityDumper(edict_t* client, bool includeEmpty, bool includeEntvars)
        : CSave(nullptr), m_client(client), m_includeEmpty(includeEmpty), m_includeEntvars(includeEntvars) {}

    int WriteEntVars(const char* name, entvars_t* vars) override
    {
        if (!m_includeEntvars)
            return 1;
        if (!m_client || !vars)
            return 0;

        // This dumper is deliberately constructed with CSave(nullptr): it
        // must never invoke the base serializer, which writes into a save
        // buffer. Emit a useful, bounded summary of the entity's entvars.
        DumpPrint(m_client, "%s (selected fields):\n", name ? name : "ENTVARS");
        DumpPrint(m_client, "classname: %s\n", vars->classname ? STRING(vars->classname) : "");
        DumpPrint(m_client, "globalname: %s\n", vars->globalname ? STRING(vars->globalname) : "");
        DumpPrint(m_client, "targetname: %s\n", vars->targetname ? STRING(vars->targetname) : "");
        DumpPrint(m_client, "target: %s\n", vars->target ? STRING(vars->target) : "");
        DumpPrint(m_client, "model: %s (index %d)\n", vars->model ? STRING(vars->model) : "", vars->modelindex);
        DumpPrint(m_client, "origin: [%.6g %.6g %.6g]\n", vars->origin.x, vars->origin.y, vars->origin.z);
        DumpPrint(m_client, "angles: [%.6g %.6g %.6g]\n", vars->angles.x, vars->angles.y, vars->angles.z);
        DumpPrint(m_client, "velocity: [%.6g %.6g %.6g]\n", vars->velocity.x, vars->velocity.y, vars->velocity.z);
        DumpPrint(m_client, "mins: [%.6g %.6g %.6g]\n", vars->mins.x, vars->mins.y, vars->mins.z);
        DumpPrint(m_client, "maxs: [%.6g %.6g %.6g]\n", vars->maxs.x, vars->maxs.y, vars->maxs.z);
        DumpPrint(m_client, "health: %.6g / %.6g; damage: %.6g\n", vars->health, vars->max_health, vars->dmg);
        DumpPrint(m_client, "movetype: %d; solid: %d; takedamage: %d\n", vars->movetype, vars->solid, vars->takedamage);
        DumpPrint(m_client, "flags: 0x%x; spawnflags: 0x%x\n", vars->flags, vars->spawnflags);
        DumpPrint(m_client, "render: mode=%d fx=%d amount=%.6g color=[%.6g %.6g %.6g]\n",
            vars->rendermode, vars->renderfx, vars->renderamt,
            vars->rendercolor.x, vars->rendercolor.y, vars->rendercolor.z);
        DumpPrint(m_client, "gravity: %.6g; friction: %.6g; nextthink: %+.3fs\n",
            vars->gravity, vars->friction, vars->nextthink - gpGlobals->time);
        DumpPrint(m_client, "owner: %d; aiment: %d; enemy: %d\n",
            vars->owner ? ENTINDEX(vars->owner) : -1,
            vars->aiment ? ENTINDEX(vars->aiment) : -1,
            vars->enemy ? ENTINDEX(vars->enemy) : -1);
        return 1;
    }

    int WriteFields(const char* name, void* base, TYPEDESCRIPTION* fields, int count) override
    {
        if (!m_client || !base || !fields || count < 0)
            return 0;
        if (!m_includeEntvars && name && strcmp(name, "ENTVARS") == 0)
            return 1;

        DumpPrint(m_client, "%s:\n", name ? name : "(unnamed)");
        for (int i = 0; i < count; ++i)
        {
            TYPEDESCRIPTION* field = &fields[i];
            void* value = static_cast<char*>(base) + field->fieldOffset;
            if (!m_includeEmpty && IsFieldEmpty(field, value))
                continue;

            DumpPrint(m_client, "%s : ", field->fieldName ? field->fieldName : "(unnamed)");
            const int size = field->fieldSize;
            switch (field->fieldType)
            {
            case FIELD_FLOAT:
                for (int j = 0; j < size; ++j)
                    DumpPrint(m_client, "%s%.6g", j ? ", " : "", static_cast<float*>(value)[j]);
                DumpPrint(m_client, "\n");
                break;
            case FIELD_TIME:
                for (int j = 0; j < size; ++j)
                    DumpPrint(m_client, "%s%+.3fs", j ? ", " : "", static_cast<float*>(value)[j] - gpGlobals->time);
                DumpPrint(m_client, "\n");
                break;
            case FIELD_STRING:
            case FIELD_MODELNAME:
            case FIELD_SOUNDNAME:
                for (int j = 0; j < size; ++j)
                {
                    const string_t text = static_cast<string_t*>(value)[j];
                    DumpPrint(m_client, "%s%s", j ? ", " : "", text ? UTIL_VarArgs("\"%s\"", STRING(text)) : "null");
                }
                DumpPrint(m_client, "\n");
                break;
            case FIELD_VECTOR:
            case FIELD_POSITION_VECTOR:
                for (int j = 0; j < size; ++j)
                {
                    const float* v = static_cast<float*>(value) + j * 3;
                    DumpPrint(m_client, "[%.6g %.6g %.6g]%s", v[0], v[1], v[2], j + 1 == size ? "\n" : ", ");
                }
                break;
            case FIELD_INTEGER:
                for (int j = 0; j < size; ++j)
                    DumpPrint(m_client, "%s%d", j ? ", " : "", static_cast<int*>(value)[j]);
                DumpPrint(m_client, "\n");
                break;
            case FIELD_BOOLEAN:
                for (int j = 0; j < size; ++j)
                    DumpPrint(m_client, "%s%s", j ? ", " : "", static_cast<bool*>(value)[j] ? "true" : "false");
                DumpPrint(m_client, "\n");
                break;
            case FIELD_CHARACTER:
                for (int j = 0; j < size; ++j)
                {
                    const signed char ch = static_cast<signed char*>(value)[j];
                    if (ch < 32)
                        DumpPrint(m_client, "\\%d", static_cast<int>(ch));
                    else
                        DumpPrint(m_client, "%c", static_cast<char>(ch));
                    if (ch == 0)
                        break;
                }
                DumpPrint(m_client, "\n");
                break;
            case FIELD_SHORT:
                for (int j = 0; j < size; ++j)
                    DumpPrint(m_client, "%s%d", j ? ", " : "", static_cast<short*>(value)[j]);
                DumpPrint(m_client, "\n");
                break;
            case FIELD_INT64:
                for (int j = 0; j < size; ++j)
                    DumpPrint(m_client, "%s%llu", j ? ", " : "", static_cast<unsigned long long>(static_cast<std::uint64_t*>(value)[j]));
                DumpPrint(m_client, "\n");
                break;
            case FIELD_CLASSPTR:
            case FIELD_EVARS:
            case FIELD_EDICT:
            case FIELD_ENTITY:
            case FIELD_EHANDLE:
                for (int j = 0; j < size; ++j)
                {
                    CBaseEntity* entity = nullptr;
                    switch (field->fieldType)
                    {
                    case FIELD_CLASSPTR: entity = static_cast<CBaseEntity**>(value)[j]; break;
                    case FIELD_EVARS: entity = CBaseEntity::Instance(static_cast<entvars_t**>(value)[j]); break;
                    case FIELD_EDICT: entity = CBaseEntity::Instance(static_cast<edict_t**>(value)[j]); break;
                    case FIELD_ENTITY: entity = CBaseEntity::Instance(static_cast<EOFFSET*>(value)[j]); break;
                    case FIELD_EHANDLE: entity = static_cast<CBaseEntity*>(static_cast<EHANDLE*>(value)[j]); break;
                    default: break;
                    }
                    if (entity && entity->edict())
                        DumpPrint(m_client, "%d %s\n", ENTINDEX(entity->edict()), STRING(entity->pev->classname));
                    else
                        DumpPrint(m_client, "null\n");
                }
                break;
            case FIELD_POINTER:
                for (int j = 0; j < size; ++j)
                    DumpPrint(m_client, "%s%p", j ? ", " : "", static_cast<void**>(value)[j]);
                DumpPrint(m_client, "\n");
                break;
            case FIELD_FUNCTION:
                DumpPrint(m_client, "(function pointer; raw representation omitted)\n");
                break;
            default:
                DumpPrint(m_client, "(unsupported field type %d)\n", field->fieldType);
                break;
            }
        }
        return 1;
    }

private:
    edict_t* m_client;
    bool m_includeEmpty;
    bool m_includeEntvars;
};
} // namespace

void GunmodEntTools_SetOwner(CBaseEntity* entity, int state, const char* ownerId)
{
    if (!entity || state < GUNMOD_ENTTOOLS_MAP || state > GUNMOD_ENTTOOLS_IMPORTED)
        return;
    if (state == GUNMOD_ENTTOOLS_MAP)
    {
        entity->m_iEntToolsState = GUNMOD_ENTTOOLS_MAP;
        entity->m_szEntToolsOwner[0] = '\0';
        return;
    }
    if (!IsValidOwnerId(ownerId))
        return;

    entity->m_iEntToolsState = state;
    snprintf(entity->m_szEntToolsOwner, sizeof(entity->m_szEntToolsOwner), "%s", ownerId);
}

bool GunmodEntTools_OwnsEntity(const CBaseEntity* entity, const char* ownerId)
{
    return entity && IsValidOwnerId(ownerId) &&
           entity->m_iEntToolsState != GUNMOD_ENTTOOLS_MAP &&
           strncmp(entity->m_szEntToolsOwner, ownerId, sizeof(entity->m_szEntToolsOwner)) == 0;
}

bool GunmodEntTools_CanFireEntity(const CBaseEntity* target, const char* callerOwnerId,
                                  bool ownerOnline, int checkOwnerMode,
                                  bool lockMapEntities, bool allowPlayerTargets)
{
    // Featureful's edict() accessor is not const-qualified even though this
    // policy helper only reads the entity. Keep the public policy input const.
    CBaseEntity* readableTarget = const_cast<CBaseEntity*>(target);
    if (!readableTarget || !readableTarget->edict() || !readableTarget->pev)
        return false;

    const int entityIndex = ENTINDEX(readableTarget->edict());
    if (!allowPlayerTargets && entityIndex > 0 && entityIndex <= gpGlobals->maxClients)
        return false;

    const int state = target->m_iEntToolsState;
    if (state < GUNMOD_ENTTOOLS_MAP || state > GUNMOD_ENTTOOLS_IMPORTED)
        return false;

    if (lockMapEntities && state == GUNMOD_ENTTOOLS_MAP)
        return false;

    if (checkOwnerMode == 0)
        return true;

    if (checkOwnerMode == 1)
    {
        // Match Gunmod's online-owner rule: online owners require an exact
        // caller match; imported entities with an offline owner are locked.
        if (ownerOnline)
            return GunmodEntTools_OwnsEntity(target, callerOwnerId);
        return state != GUNMOD_ENTTOOLS_IMPORTED;
    }

    if (checkOwnerMode == 2)
        return GunmodEntTools_OwnsEntity(target, callerOwnerId);

    return false;
}

int GunmodEntTools_ChangeOwner(const char* oldOwner, const char* pattern,
                               const char* newOwner, int oldState, int newState)
{
    if (oldState < GUNMOD_ENTTOOLS_MAP || oldState > GUNMOD_ENTTOOLS_IMPORTED ||
        newState < GUNMOD_ENTTOOLS_MAP || newState > GUNMOD_ENTTOOLS_IMPORTED)
        return -1;
    if (newState != GUNMOD_ENTTOOLS_MAP && !IsValidOwnerId(newOwner))
        return -1;
    if (oldOwner && *oldOwner && !IsValidOwnerId(oldOwner))
        return -1;

    int changed = 0;
    for (int index = gpGlobals->maxClients + 5; index < gpGlobals->maxEntities; ++index)
    {
        edict_t* edict = g_engfuncs.pfnPEntityOfEntIndex(index);
        if (!edict || edict->free)
            continue;
        CBaseEntity* entity = CBaseEntity::Instance(edict);
        if (!entity || entity->m_iEntToolsState != oldState ||
            !EntityMatchesPattern(entity, pattern))
            continue;
        if (oldOwner && *oldOwner &&
            strncmp(entity->m_szEntToolsOwner, oldOwner, sizeof(entity->m_szEntToolsOwner)) != 0)
            continue;

        GunmodEntTools_SetOwner(entity, newState, newState == GUNMOD_ENTTOOLS_MAP ? nullptr : newOwner);
        ++changed;
    }
    return changed;
}

int GunmodEntTools_RunGC(const char* ownerId)
{
    if (ownerId && *ownerId && !IsValidOwnerId(ownerId))
        return -1;

    int removed = 0;
    for (int index = gpGlobals->maxClients + 5; index < gpGlobals->maxEntities; ++index)
    {
        edict_t* edict = g_engfuncs.pfnPEntityOfEntIndex(index);
        if (!edict || edict->free || (edict->v.flags & FL_KILLME))
            continue;
        CBaseEntity* entity = CBaseEntity::Instance(edict);
        if (!entity || entity->m_iEntToolsState != GUNMOD_ENTTOOLS_TEMPORARY)
            continue;
        if (ownerId && *ownerId && !GunmodEntTools_OwnsEntity(entity, ownerId))
            continue;

        edict->v.flags |= FL_KILLME;
        ++removed;
    }
    return removed;
}

void GunmodEntTools_RegisterCVars()
{
    CVAR_REGISTER(&mp_enttools_enable);
    CVAR_REGISTER(&mp_enttools_maxfire);
    CVAR_REGISTER(&mp_enttools_players);
    CVAR_REGISTER(&mp_enttools_lockmapentities);
    CVAR_REGISTER(&mp_enttools_checkowner);
    CVAR_REGISTER(&mp_enttools_checkmodels);
    if (g_engfuncs.pfnAddServerCommand)
    {
        g_engfuncs.pfnAddServerCommand("ent_chown", EntChownServerCommand);
        g_engfuncs.pfnAddServerCommand("ent_rungc", EntRunGCServerCommand);
    }
}

bool GunmodEntTools_ClientCommand(edict_t* player)
{
    if (CMD_ARGC() == 0)
        return false;

    const char* command = CMD_ARGV(0);
    if (stricmp(command, "ent_create") == 0)
    {
        if (mp_enttools_enable.value == 0.0f)
            DumpPrint(player, "Entity Tools are disabled; set mp_enttools_enable 1 to enable them.\n");
        else
            EntCreateClientCommand(player);
        return true;
    }
    if (stricmp(command, "ent_fire") == 0)
    {
        if (mp_enttools_enable.value == 0.0f)
            DumpPrint(player, "Entity Tools are disabled; set mp_enttools_enable 1 to enable them.\n");
        else
            EntFireClientCommand(player);
        return true;
    }
    if (stricmp(command, "ent_dump") != 0)
        return false;

    if (mp_enttools_enable.value == 0.0f)
    {
        DumpPrint(player, "Entity Tools are disabled; set mp_enttools_enable 1 to enable them.\n");
        return true;
    }

    if (CMD_ARGC() < 2 || CMD_ARGC() > 4)
    {
        DumpPrint(player, "Usage: ent_dump <index|targetname|classname|!index_serial> [include_empty] [include_entvars]\n");
        return true;
    }

    CBaseEntity* entity = FindDumpEntity(CMD_ARGV(1), player);
    if (!entity)
    {
        DumpPrint(player, "ent_dump: entity '%s' not found\n", CMD_ARGV(1));
        return true;
    }

    const bool includeEmpty = CMD_ARGC() > 2 && atoi(CMD_ARGV(2)) != 0;
    const bool includeEntvars = CMD_ARGC() > 3 && atoi(CMD_ARGV(3)) != 0;
    DumpPrint(player, "Dumping entity %d (%s)\n", ENTINDEX(entity->edict()), STRING(entity->pev->classname));
    DumpPrint(player, "Entity Tools state: %d; owner: %s\n", entity->m_iEntToolsState, entity->m_szEntToolsOwner[0] ? entity->m_szEntToolsOwner : "(none)");
    CGunmodEntityDumper dumper(player, includeEmpty, includeEntvars);
    if (!entity->Save(dumper))
        DumpPrint(player, "ent_dump: entity save descriptor traversal failed\n");
    return true;
}
