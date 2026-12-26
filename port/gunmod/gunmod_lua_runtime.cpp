#include "extdll.h"
#include "enginecallback.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "basemonster.h"
#include "weapons.h"
#include "gunmod_lua_runtime.h"
#include "gunmod_entity_registry.h"

extern "C" {
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
}

#include <algorithm>
#include <cmath>
#include <cctype>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace
{
struct LuaEntityRef
{
    int index;
    int serial;
};

struct LuaVector
{
    float x, y, z;
};

struct LuaTimer
{
    std::string name;
    int callback;
    int nameRef;
    float interval;
    float nextTime;
    int remaining;
    unsigned int generation;
};

struct LuaHook
{
    std::string id;
    int callback;
    unsigned int generation;
};

struct LuaMemoryState
{
    size_t used;
    size_t limit;
};

LuaMemoryState g_luaMemory = {0, 16u * 1024u * 1024u};
struct LuaHookBudgetState
{
    lua_Hook hook;
    int mask;
    int count;
    int remaining;
};
std::vector<LuaHookBudgetState> g_hookBudgetStack;
lua_State* g_lua = nullptr;
bool g_initializing = false;
int g_instructionBudget = 0;
int g_thinkerIndex = 0;
int g_thinkerSerial = -1;
unsigned int g_simpleTimerId = 0;
unsigned int g_nextHookGeneration = 0;
unsigned int g_nextTimerGeneration = 0;
enum DefinitionFieldKey
{
    DEF_CLASSNAME, DEF_TYPE, DEF_BASE, DEF_MODEL, DEF_MODEL_WORLD, DEF_SCRIPT, DEF_ITEM_EFFECT,
    DEF_AMMO_TYPE, DEF_WEAPON_BASE, DEF_ID, DEF_HEALTH, DEF_PICKUP_HEALTH,
    DEF_PICKUP_ARMOR, DEF_AMMO_AMOUNT, DEF_MINS, DEF_MAXS, DEF_FIELD_COUNT
};
int g_definitionFieldRefs[DEF_FIELD_COUNT] = {};

std::map<std::string, int> g_behaviors;
std::map<std::string, bool> g_behaviorHasThink;
std::map<std::string, std::vector<LuaHook> > g_hooks;
std::map<std::string, LuaTimer> g_timers;
std::map<std::string, int> g_commands;
std::set<std::string> g_loadedScripts;
std::set<std::string> g_loadingScripts;
std::string g_currentMapName;
bool g_dispatchingMapEnd = false;

const char* ENTITY_META = "Gunmod.Entity";
const char* VECTOR_META = "Gunmod.Vector";

void* LuaAllocator(void* userData, void* pointer, size_t oldSize, size_t newSize)
{
    LuaMemoryState* memory = static_cast<LuaMemoryState*>(userData);
    if (!pointer) oldSize = 0;
    if (newSize == 0)
    {
        if (pointer) std::free(pointer);
        memory->used = memory->used >= oldSize ? memory->used - oldSize : 0;
        return nullptr;
    }
    if (newSize > oldSize && memory->used + (newSize - oldSize) > memory->limit)
        return nullptr;
    void* replacement = std::realloc(pointer, newSize);
    if (!replacement) return nullptr;
    memory->used = memory->used >= oldSize ? memory->used - oldSize : 0;
    memory->used += newSize;
    return replacement;
}

void LuaInstructionHook(lua_State* L, lua_Debug*)
{
    g_instructionBudget -= 10000;
    if (g_instructionBudget <= 0)
        luaL_error(L, "script instruction budget exceeded");
}

int ProtectedCall(lua_State* L, int argumentCount, int resultCount)
{
    LuaHookBudgetState previous;
    previous.hook = lua_gethook(L);
    previous.mask = lua_gethookmask(L);
    previous.count = lua_gethookcount(L);
    previous.remaining = g_instructionBudget;
    g_hookBudgetStack.push_back(previous);

    g_instructionBudget = 200000;
    lua_sethook(L, LuaInstructionHook, LUA_MASKCOUNT, 10000);
    const int status = lua_pcall(L, argumentCount, resultCount, 0);

    const LuaHookBudgetState restore = g_hookBudgetStack.back();
    g_hookBudgetStack.pop_back();
    g_instructionBudget = restore.remaining;
    lua_sethook(L, restore.hook, restore.mask, restore.count);
    return status;
}

edict_t* ResolveEntityRef(const LuaEntityRef* ref)
{
    if (!ref || ref->index <= 0 || !gpGlobals || ref->index >= gpGlobals->maxEntities)
        return nullptr;

    edict_t* ent = INDEXENT(ref->index);
    if (!ent || ent->free || ent->serialnumber != ref->serial)
        return nullptr;

    return ent;
}

CBaseEntity* CheckEntity(lua_State* L, int index)
{
    LuaEntityRef* ref = static_cast<LuaEntityRef*>(luaL_checkudata(L, index, ENTITY_META));
    edict_t* ent = ResolveEntityRef(ref);
    if (!ent)
        luaL_error(L, "attempt to use an invalid or removed entity");
    CBaseEntity* entity = CBaseEntity::Instance(ent);
    if (!entity)
        luaL_error(L, "entity private data is unavailable");
    return entity;
}

CBasePlayer* CheckPlayer(lua_State* L, int index)
{
    CBaseEntity* entity = CheckEntity(L, index);
    if (!entity->IsPlayer())
        luaL_error(L, "entity is not a player");
    return static_cast<CBasePlayer*>(entity);
}

CBaseMonster* CheckMonster(lua_State* L, int index)
{
    CBaseMonster* monster = CheckEntity(L, index)->MyMonsterPointer();
    if (!monster)
        luaL_error(L, "entity is not a monster");
    return monster;
}

CBasePlayerWeapon* CheckWeapon(lua_State* L, int index)
{
    CBasePlayerWeapon* weapon = CheckEntity(L, index)->MyWeaponPointer();
    if (!weapon)
        luaL_error(L, "entity is not a weapon");
    return weapon;
}

void PushEntity(lua_State* L, CBaseEntity* entity)
{
    if (!entity || !entity->edict() || entity->edict()->free)
    {
        lua_pushnil(L);
        return;
    }

    LuaEntityRef* ref = static_cast<LuaEntityRef*>(lua_newuserdatauv(L, sizeof(LuaEntityRef), 0));
    ref->index = ENTINDEX(entity->edict());
    ref->serial = entity->edict()->serialnumber;
    luaL_getmetatable(L, ENTITY_META);
    lua_setmetatable(L, -2);
}

void PushEntity(lua_State* L, edict_t* ent)
{
    if (!ent || ent->free)
    {
        lua_pushnil(L);
        return;
    }
    PushEntity(L, CBaseEntity::Instance(ent));
}

LuaVector* CheckVector(lua_State* L, int index)
{
    return static_cast<LuaVector*>(luaL_checkudata(L, index, VECTOR_META));
}

Vector ReadVector(lua_State* L, int index, const Vector& fallback = Vector(0, 0, 0))
{
    if (lua_isnoneornil(L, index))
        return fallback;
    LuaVector* value = CheckVector(L, index);
    if (!std::isfinite(value->x) || !std::isfinite(value->y) || !std::isfinite(value->z))
        luaL_error(L, "vector components must be finite numbers");
    return Vector(value->x, value->y, value->z);
}

float CheckFiniteNumber(lua_State* L, int index)
{
    const double value = luaL_checknumber(L, index);
    if (!std::isfinite(value))
        luaL_error(L, "numeric value must be finite");
    return static_cast<float>(value);
}

int CheckInt32(lua_State* L, int index)
{
    const lua_Integer value = luaL_checkinteger(L, index);
    if (value < INT_MIN || value > INT_MAX)
        luaL_error(L, "integer value is outside the 32-bit range");
    return static_cast<int>(value);
}

int CheckOptionalInt32(lua_State* L, int index, int fallback)
{
    if (lua_isnoneornil(L, index)) return fallback;
    return CheckInt32(L, index);
}

void PushVector(lua_State* L, const Vector& value)
{
    LuaVector* out = static_cast<LuaVector*>(lua_newuserdatauv(L, sizeof(LuaVector), 0));
    out->x = value.x;
    out->y = value.y;
    out->z = value.z;
    luaL_getmetatable(L, VECTOR_META);
    lua_setmetatable(L, -2);
}

void PushFiniteVector(lua_State* L, const Vector& value)
{
    if (!std::isfinite(value.x) || !std::isfinite(value.y) || !std::isfinite(value.z))
        luaL_error(L, "vector operation produced a non-finite component");
    PushVector(L, value);
}

int LuaPrint(lua_State* L)
{
    char line[2048] = {};
    size_t used = 0;
    const int count = lua_gettop(L);
    for (int i = 1; i <= count && used + 2 < sizeof(line); ++i)
    {
        if (i > 1) line[used++] = '\t';
        size_t length = 0;
        const char* text = lua_tolstring(L, i, &length);
        if (!text)
        {
            text = lua_typename(L, lua_type(L, i));
            length = std::strlen(text);
        }
        const size_t available = sizeof(line) - used - 1;
        const size_t copyLength = length < available ? length : available;
        std::memcpy(line + used, text, copyLength);
        used += copyLength;
    }
    line[used] = '\0';
    ALERT(at_console, "[Gunmod Lua] %s\n", line);
    return 0;
}

int VectorCreate(lua_State* L)
{
    const float x = static_cast<float>(luaL_optnumber(L, 1, 0));
    const float y = static_cast<float>(luaL_optnumber(L, 2, 0));
    const float z = static_cast<float>(luaL_optnumber(L, 3, 0));
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z))
        return luaL_error(L, "vector components must be finite numbers");
    PushVector(L, Vector(x, y, z));
    return 1;
}

int VectorIndex(lua_State* L)
{
    LuaVector* value = CheckVector(L, 1);
    const char* key = luaL_checkstring(L, 2);
    if (std::strcmp(key, "x") == 0) lua_pushnumber(L, value->x);
    else if (std::strcmp(key, "y") == 0) lua_pushnumber(L, value->y);
    else if (std::strcmp(key, "z") == 0) lua_pushnumber(L, value->z);
    else
    {
        luaL_getmetatable(L, VECTOR_META);
        lua_getfield(L, -1, key);
        lua_remove(L, -2);
    }
    return 1;
}

int VectorNewIndex(lua_State* L)
{
    LuaVector* value = CheckVector(L, 1);
    const char* key = luaL_checkstring(L, 2);
    const float component = CheckFiniteNumber(L, 3);
    if (std::strcmp(key, "x") == 0) value->x = component;
    else if (std::strcmp(key, "y") == 0) value->y = component;
    else if (std::strcmp(key, "z") == 0) value->z = component;
    else return luaL_error(L, "Vector only exposes writable x, y and z components");
    return 0;
}

int VectorLength(lua_State* L)
{
    LuaVector* v = CheckVector(L, 1);
    const float length = std::sqrt(v->x * v->x + v->y * v->y + v->z * v->z);
    if (!std::isfinite(length)) return luaL_error(L, "vector length is not finite");
    lua_pushnumber(L, length);
    return 1;
}

int VectorNormalize(lua_State* L)
{
    LuaVector* v = CheckVector(L, 1);
    const float length = std::sqrt(v->x * v->x + v->y * v->y + v->z * v->z);
    if (!std::isfinite(length)) return luaL_error(L, "vector length is not finite");
    if (length <= 0.000001f)
        PushVector(L, Vector(0, 0, 0));
    else
        PushFiniteVector(L, Vector(v->x / length, v->y / length, v->z / length));
    return 1;
}

int VectorDot(lua_State* L)
{
    LuaVector* a = CheckVector(L, 1);
    LuaVector* b = CheckVector(L, 2);
    const float dot = a->x * b->x + a->y * b->y + a->z * b->z;
    if (!std::isfinite(dot)) return luaL_error(L, "vector dot product is not finite");
    lua_pushnumber(L, dot);
    return 1;
}

int VectorCross(lua_State* L)
{
    LuaVector* a = CheckVector(L, 1);
    LuaVector* b = CheckVector(L, 2);
    PushFiniteVector(L, Vector(a->y * b->z - a->z * b->y,
                               a->z * b->x - a->x * b->z,
                               a->x * b->y - a->y * b->x));
    return 1;
}

int VectorToString(lua_State* L)
{
    LuaVector* v = CheckVector(L, 1);
    char buffer[128];
    std::snprintf(buffer, sizeof(buffer), "Vector(%.3f, %.3f, %.3f)", v->x, v->y, v->z);
    lua_pushstring(L, buffer);
    return 1;
}

int VectorAdd(lua_State* L)
{
    LuaVector* a = CheckVector(L, 1);
    LuaVector* b = CheckVector(L, 2);
    PushFiniteVector(L, Vector(a->x + b->x, a->y + b->y, a->z + b->z));
    return 1;
}

int VectorSub(lua_State* L)
{
    LuaVector* a = CheckVector(L, 1);
    LuaVector* b = CheckVector(L, 2);
    PushFiniteVector(L, Vector(a->x - b->x, a->y - b->y, a->z - b->z));
    return 1;
}

int VectorMul(lua_State* L)
{
    if (lua_isnumber(L, 1))
    {
        const float scale = CheckFiniteNumber(L, 1);
        LuaVector* v = CheckVector(L, 2);
        PushFiniteVector(L, Vector(v->x * scale, v->y * scale, v->z * scale));
    }
    else
    {
        LuaVector* v = CheckVector(L, 1);
        const float scale = CheckFiniteNumber(L, 2);
        PushVector(L, Vector(v->x * scale, v->y * scale, v->z * scale));
    }
    return 1;
}

int VectorDiv(lua_State* L)
{
    LuaVector* v = CheckVector(L, 1);
    const float scale = CheckFiniteNumber(L, 2);
    if (std::fabs(scale) < 0.000001f)
        return luaL_error(L, "division by zero");
    PushFiniteVector(L, Vector(v->x / scale, v->y / scale, v->z / scale));
    return 1;
}

int VectorUnm(lua_State* L)
{
    LuaVector* v = CheckVector(L, 1);
    PushFiniteVector(L, Vector(-v->x, -v->y, -v->z));
    return 1;
}

int VectorEqual(lua_State* L)
{
    LuaVector* a = CheckVector(L, 1);
    LuaVector* b = CheckVector(L, 2);
    lua_pushboolean(L, a->x == b->x && a->y == b->y && a->z == b->z);
    return 1;
}

int EntityIsValid(lua_State* L)
{
    LuaEntityRef* ref = static_cast<LuaEntityRef*>(luaL_checkudata(L, 1, ENTITY_META));
    lua_pushboolean(L, ResolveEntityRef(ref) != nullptr);
    return 1;
}

int EntityGetIndex(lua_State* L)
{
    CBaseEntity* entity = CheckEntity(L, 1);
    lua_pushinteger(L, entity->entindex());
    return 1;
}

int EntityGetClassname(lua_State* L)
{
    CBaseEntity* entity = CheckEntity(L, 1);
    lua_pushstring(L, STRING(entity->pev->classname));
    return 1;
}

int EntityGetModel(lua_State* L)
{
    CBaseEntity* entity = CheckEntity(L, 1);
    lua_pushstring(L, FStringNull(entity->pev->model) ? "" : STRING(entity->pev->model));
    return 1;
}

int EntitySetModel(lua_State* L)
{
    CBaseEntity* entity = CheckEntity(L, 1);
    const char* model = luaL_checkstring(L, 2);
    SET_MODEL(entity->edict(), model);
    return 0;
}

int EntityGetOrigin(lua_State* L)
{
    PushVector(L, CheckEntity(L, 1)->pev->origin);
    return 1;
}

int EntitySetOrigin(lua_State* L)
{
    CBaseEntity* entity = CheckEntity(L, 1);
    UTIL_SetOrigin(entity->pev, ReadVector(L, 2));
    return 0;
}

int EntityGetAngles(lua_State* L)
{
    PushVector(L, CheckEntity(L, 1)->pev->angles);
    return 1;
}

int EntitySetAngles(lua_State* L)
{
    CheckEntity(L, 1)->pev->angles = ReadVector(L, 2);
    return 0;
}

int EntityGetMins(lua_State* L)
{
    PushVector(L, CheckEntity(L, 1)->pev->mins);
    return 1;
}

int EntityGetMaxs(lua_State* L)
{
    PushVector(L, CheckEntity(L, 1)->pev->maxs);
    return 1;
}

int EntitySetSize(lua_State* L)
{
    CBaseEntity* entity = CheckEntity(L, 1);
    const Vector mins = ReadVector(L, 2);
    const Vector maxs = ReadVector(L, 3);
    if (mins.x >= maxs.x || mins.y >= maxs.y || mins.z >= maxs.z)
        return luaL_error(L, "entity mins must be smaller than maxs on every axis");
    UTIL_SetSize(entity->pev, mins, maxs);
    return 0;
}

int EntityGetGravity(lua_State* L)
{
    lua_pushnumber(L, CheckEntity(L, 1)->pev->gravity);
    return 1;
}

int EntitySetGravity(lua_State* L)
{
    CheckEntity(L, 1)->pev->gravity = static_cast<float>(luaL_checknumber(L, 2));
    return 0;
}

int EntityGetFriction(lua_State* L)
{
    lua_pushnumber(L, CheckEntity(L, 1)->pev->friction);
    return 1;
}

int EntitySetFriction(lua_State* L)
{
    CheckEntity(L, 1)->pev->friction = static_cast<float>(luaL_checknumber(L, 2));
    return 0;
}

int EntityGetRenderMode(lua_State* L)
{
    lua_pushinteger(L, CheckEntity(L, 1)->pev->rendermode);
    return 1;
}

int EntitySetRenderMode(lua_State* L)
{
    CheckEntity(L, 1)->pev->rendermode = CheckInt32(L, 2);
    return 0;
}

int EntityGetRenderAmount(lua_State* L)
{
    lua_pushnumber(L, CheckEntity(L, 1)->pev->renderamt);
    return 1;
}

int EntitySetRenderAmount(lua_State* L)
{
    CheckEntity(L, 1)->pev->renderamt = static_cast<float>(luaL_checknumber(L, 2));
    return 0;
}

int EntityGetSequence(lua_State* L)
{
    lua_pushinteger(L, CheckEntity(L, 1)->pev->sequence);
    return 1;
}

int EntitySetSequence(lua_State* L)
{
    CheckEntity(L, 1)->pev->sequence = CheckInt32(L, 2);
    return 0;
}

int EntityGetFrame(lua_State* L)
{
    lua_pushnumber(L, CheckEntity(L, 1)->pev->frame);
    return 1;
}

int EntitySetFrame(lua_State* L)
{
    CheckEntity(L, 1)->pev->frame = CheckFiniteNumber(L, 2);
    return 0;
}

int EntityGetSkin(lua_State* L)
{
    lua_pushinteger(L, CheckEntity(L, 1)->pev->skin);
    return 1;
}

int EntitySetSkin(lua_State* L)
{
    CheckEntity(L, 1)->pev->skin = CheckInt32(L, 2);
    return 0;
}

int EntityGetBody(lua_State* L)
{
    lua_pushinteger(L, CheckEntity(L, 1)->pev->body);
    return 1;
}

int EntitySetBody(lua_State* L)
{
    CheckEntity(L, 1)->pev->body = CheckInt32(L, 2);
    return 0;
}

int EntityGetEffects(lua_State* L)
{
    lua_pushinteger(L, CheckEntity(L, 1)->pev->effects);
    return 1;
}

int EntitySetEffects(lua_State* L)
{
    CheckEntity(L, 1)->pev->effects = CheckInt32(L, 2);
    return 0;
}

int EntityGetRenderFx(lua_State* L)
{
    lua_pushinteger(L, CheckEntity(L, 1)->pev->renderfx);
    return 1;
}

int EntitySetRenderFx(lua_State* L)
{
    CheckEntity(L, 1)->pev->renderfx = CheckInt32(L, 2);
    return 0;
}

int EntityGetRenderColor(lua_State* L)
{
    PushVector(L, CheckEntity(L, 1)->pev->rendercolor);
    return 1;
}

int EntitySetRenderColor(lua_State* L)
{
    CheckEntity(L, 1)->pev->rendercolor = ReadVector(L, 2);
    return 0;
}

int EntityGetVelocity(lua_State* L)
{
    PushVector(L, CheckEntity(L, 1)->pev->velocity);
    return 1;
}

int EntitySetVelocity(lua_State* L)
{
    CheckEntity(L, 1)->pev->velocity = ReadVector(L, 2);
    return 0;
}

int EntityAddVelocity(lua_State* L)
{
    CheckEntity(L, 1)->pev->velocity += ReadVector(L, 2);
    return 0;
}

int EntityGetHealth(lua_State* L)
{
    lua_pushnumber(L, CheckEntity(L, 1)->pev->health);
    return 1;
}

int EntitySetHealth(lua_State* L)
{
    CheckEntity(L, 1)->pev->health = CheckFiniteNumber(L, 2);
    return 0;
}

int EntityTakeHealth(lua_State* L)
{
    CBaseEntity* target = CheckEntity(L, 1);
    const float amount = CheckFiniteNumber(L, 2);
    CBaseEntity* healer = lua_isnoneornil(L, 3) ? target : CheckEntity(L, 3);
    const int healType = CheckOptionalInt32(L, 4, DMG_GENERIC);
    lua_pushinteger(L, target->TakeHealth(healer, amount, healType));
    return 1;
}

bool ReadDamageBoolOption(lua_State* L, int table, const char* key, bool& output)
{
    lua_pushstring(L, key);
    lua_rawget(L, table);
    if (lua_isnil(L, -1))
    {
        lua_pop(L, 1);
        return true;
    }
    if (lua_type(L, -1) != LUA_TBOOLEAN)
    {
        lua_pop(L, 1);
        return false;
    }
    output = lua_toboolean(L, -1) != 0;
    lua_pop(L, 1);
    return true;
}

bool ReadDamageNumberOption(lua_State* L, int table, const char* key, float& output)
{
    lua_pushstring(L, key);
    lua_rawget(L, table);
    if (lua_isnil(L, -1))
    {
        lua_pop(L, 1);
        return true;
    }
    if (lua_type(L, -1) != LUA_TNUMBER || !std::isfinite(lua_tonumber(L, -1)))
    {
        lua_pop(L, 1);
        return false;
    }
    output = static_cast<float>(lua_tonumber(L, -1));
    lua_pop(L, 1);
    return std::isfinite(output);
}

bool ReadDamageIntegerOption(lua_State* L, int table, const char* key, int& output)
{
    lua_pushstring(L, key);
    lua_rawget(L, table);
    if (lua_isnil(L, -1))
    {
        lua_pop(L, 1);
        return true;
    }
    if (!lua_isinteger(L, -1) || lua_tointeger(L, -1) < INT_MIN ||
        lua_tointeger(L, -1) > INT_MAX)
    {
        lua_pop(L, 1);
        return false;
    }
    output = static_cast<int>(lua_tointeger(L, -1));
    lua_pop(L, 1);
    return true;
}

int EntityTakeDamage(lua_State* L)
{
    CBaseEntity* target = CheckEntity(L, 1);
    const float amount = CheckFiniteNumber(L, 2);
    if (amount < 0.0f)
        return luaL_error(L, "damage amount cannot be negative");
    const int damageType = CheckOptionalInt32(L, 3, DMG_GENERIC);
    CBaseEntity* attacker = lua_isnoneornil(L, 4) ? target : CheckEntity(L, 4);
    CBaseEntity* inflictor = lua_isnoneornil(L, 5) ? attacker : CheckEntity(L, 5);
    DamageInfo damageInfo(amount, damageType);

    if (!lua_isnoneornil(L, 6))
    {
        luaL_checktype(L, 6, LUA_TTABLE);
        const int options = lua_absindex(L, 6);
        bool nonLethal = false;
        if (!ReadDamageBoolOption(L, options, "nonLethal", nonLethal) ||
            !ReadDamageBoolOption(L, options, "timedNonLethal", damageInfo.timedNonLethal) ||
            !ReadDamageBoolOption(L, options, "ignoreArmor", damageInfo.ignoreArmor) ||
            !ReadDamageBoolOption(L, options, "timedIgnoreArmor", damageInfo.timedIgnoreArmor) ||
            !ReadDamageBoolOption(L, options, "noPlayerPush", damageInfo.noPlayerPush) ||
            !ReadDamageBoolOption(L, options, "noPunch", damageInfo.noPunch) ||
            !ReadDamageBoolOption(L, options, "noBlood", damageInfo.noBlood) ||
            !ReadDamageBoolOption(L, options, "ignoreTransform", damageInfo.ignoreTransform) ||
            !ReadDamageBoolOption(L, options, "ignorePowerShield", damageInfo.ignorePowerShield) ||
            !ReadDamageBoolOption(L, options, "enforceLightDamage", damageInfo.enforceLightDamage) ||
            !ReadDamageBoolOption(L, options, "gibCorpse", damageInfo.gibCorpse) ||
            !ReadDamageBoolOption(L, options, "mustSkip", damageInfo.mustSkip))
            return luaL_error(L, "damage option flags must be booleans");

        float healthFloor = damageInfo.healthFloor;
        int gibPolicy = damageInfo.gibPolicy;
        if (!ReadDamageNumberOption(L, options, "healthFloor", healthFloor) ||
            !ReadDamageIntegerOption(L, options, "gibPolicy", gibPolicy) ||
            healthFloor < 0.0f || gibPolicy < GIB_NORMAL || gibPolicy > GIB_ALWAYS)
            return luaL_error(L, "invalid damage healthFloor or gibPolicy option");
        damageInfo.healthFloor = healthFloor;
        damageInfo.gibPolicy = gibPolicy;
        if (nonLethal)
            damageInfo.SetNonLethal(true);
    }

    const TakeDamageResult result =
        target->TakeDamage(inflictor->pev, attacker->pev, damageInfo);

    lua_newtable(L);
    lua_pushboolean(L, result.TookDamageToHealth());
    lua_setfield(L, -2, "TookDamage");
    lua_pushboolean(L, result.Killed());
    lua_setfield(L, -2, "Killed");
    lua_pushboolean(L, result.GotLightDamage());
    lua_setfield(L, -2, "LightDamage");
    lua_pushboolean(L, result.GotHeavyDamage());
    lua_setfield(L, -2, "HeavyDamage");
    lua_pushboolean(L, result.WasAlreadyDead());
    lua_setfield(L, -2, "WasAlreadyDead");
    lua_pushboolean(L, result.DeathPrevented());
    lua_setfield(L, -2, "DeathPrevented");
    return 1;
}

int EntityGetMaxHealth(lua_State* L)
{
    lua_pushnumber(L, CheckEntity(L, 1)->pev->max_health);
    return 1;
}

int EntitySetMaxHealth(lua_State* L)
{
    CheckEntity(L, 1)->pev->max_health = static_cast<float>(luaL_checknumber(L, 2));
    return 0;
}

int EntityGetFlags(lua_State* L)
{
    lua_pushinteger(L, CheckEntity(L, 1)->pev->flags);
    return 1;
}

int EntitySetFlags(lua_State* L)
{
    CheckEntity(L, 1)->pev->flags = CheckInt32(L, 2);
    return 0;
}

int EntityGetNextThink(lua_State* L)
{
    lua_pushnumber(L, CheckEntity(L, 1)->pev->nextthink);
    return 1;
}

int EntitySetNextThink(lua_State* L)
{
    CheckEntity(L, 1)->pev->nextthink = CheckFiniteNumber(L, 2);
    return 0;
}

int EntityGetWaterLevel(lua_State* L)
{
    lua_pushinteger(L, CheckEntity(L, 1)->pev->waterlevel);
    return 1;
}

int EntityGetGroundEntity(lua_State* L)
{
    PushEntity(L, CheckEntity(L, 1)->pev->groundentity);
    return 1;
}

int EntityEmitSound(lua_State* L)
{
    CBaseEntity* entity = CheckEntity(L, 1);
    const char* sample = luaL_checkstring(L, 2);
    const int channel = CheckOptionalInt32(L, 3, CHAN_AUTO);
    const float volume = static_cast<float>(luaL_optnumber(L, 4, 1.0f));
    const float attenuation = static_cast<float>(luaL_optnumber(L, 5, ATTN_NORM));
    entity->EmitSound(channel, sample, volume, attenuation);
    return 0;
}

int EntityGetTargetname(lua_State* L)
{
    CBaseEntity* entity = CheckEntity(L, 1);
    lua_pushstring(L, FStringNull(entity->pev->targetname) ? "" : STRING(entity->pev->targetname));
    return 1;
}

int EntitySetTargetname(lua_State* L)
{
    CheckEntity(L, 1)->pev->targetname = ALLOC_STRING(luaL_checkstring(L, 2));
    return 0;
}

int EntityGetOwner(lua_State* L)
{
    PushEntity(L, CheckEntity(L, 1)->pev->owner);
    return 1;
}

int EntitySetOwner(lua_State* L)
{
    CBaseEntity* entity = CheckEntity(L, 1);
    entity->pev->owner = lua_isnoneornil(L, 2) ? nullptr : CheckEntity(L, 2)->edict();
    return 0;
}

int EntityGetMoveType(lua_State* L)
{
    lua_pushinteger(L, CheckEntity(L, 1)->pev->movetype);
    return 1;
}

int EntitySetMoveType(lua_State* L)
{
    CheckEntity(L, 1)->pev->movetype = CheckInt32(L, 2);
    return 0;
}

int EntityGetSolid(lua_State* L)
{
    lua_pushinteger(L, CheckEntity(L, 1)->pev->solid);
    return 1;
}

int EntitySetSolid(lua_State* L)
{
    CheckEntity(L, 1)->pev->solid = CheckInt32(L, 2);
    return 0;
}

int EntityIsPlayer(lua_State* L)
{
    lua_pushboolean(L, CheckEntity(L, 1)->IsPlayer());
    return 1;
}

int EntityIsNPC(lua_State* L)
{
    lua_pushboolean(L, CheckEntity(L, 1)->MyMonsterPointer() != nullptr);
    return 1;
}

int EntityRemove(lua_State* L)
{
    CBaseEntity* entity = CheckEntity(L, 1);
    const char* classname = STRING(entity->pev->classname);
    if (entity->IsPlayer() || FStrEq(classname, "worldspawn") ||
        FStrEq(classname, "gunmod_lua_thinker"))
        return luaL_error(L, "players, worldspawn and the Lua runtime thinker cannot be removed");
    UTIL_Remove(entity);
    return 0;
}

int EntityCreate(lua_State* L)
{
    const char* classname = luaL_checkstring(L, 1);
    const size_t classnameLength = std::strlen(classname);
    if (!classnameLength || classnameLength > 63)
        return luaL_error(L, "entity classname must contain 1 to 63 characters");
    for (size_t i = 0; i < classnameLength; ++i)
    {
        const unsigned char c = static_cast<unsigned char>(classname[i]);
        if (!(std::isalnum(c) || c == '_' || c == '-'))
            return luaL_error(L, "entity classname contains unsupported characters");
    }
    if (FStrEq(classname, "worldspawn") || FStrEq(classname, "player") ||
        FStrEq(classname, "gunmod_lua_thinker"))
        return luaL_error(L, "reserved engine classnames cannot be created through Entity.Create");
    const Vector origin = ReadVector(L, 2);
    const Vector angles = ReadVector(L, 3);
    edict_t* owner = lua_isnoneornil(L, 4) ? nullptr : CheckEntity(L, 4)->edict();
    CBaseEntity* entity = CBaseEntity::Create(classname, origin, angles, owner);
    PushEntity(L, entity);
    return 1;
}

int EntityGetByIndex(lua_State* L)
{
    const int index = CheckInt32(L, 1);
    if (!gpGlobals || index <= 0 || index >= gpGlobals->maxEntities)
    {
        lua_pushnil(L);
        return 1;
    }
    PushEntity(L, INDEXENT(index));
    return 1;
}

int EntityFindByClass(lua_State* L)
{
    const char* classname = luaL_checkstring(L, 1);
    PushEntity(L, FIND_ENTITY_BY_CLASSNAME(nullptr, classname));
    return 1;
}

int EntityFindByTargetname(lua_State* L)
{
    const char* targetname = luaL_checkstring(L, 1);
    PushEntity(L, FIND_ENTITY_BY_TARGETNAME(nullptr, targetname));
    return 1;
}

int EntityFindAllByClass(lua_State* L)
{
    const char* classname = luaL_checkstring(L, 1);
    lua_newtable(L);
    int index = 1;
    edict_t* ent = FIND_ENTITY_BY_CLASSNAME(nullptr, classname);
    while (ent && !FNullEnt(ent))
    {
        PushEntity(L, ent);
        lua_rawseti(L, -2, index++);
        ent = FIND_ENTITY_BY_CLASSNAME(ent, classname);
    }
    return 1;
}

int EntityFindAllByTargetname(lua_State* L)
{
    const char* targetname = luaL_checkstring(L, 1);
    lua_newtable(L);
    int index = 1;
    CBaseEntity* entity = UTIL_FindEntityByString(nullptr, "targetname", targetname);
    while (entity)
    {
        PushEntity(L, entity);
        lua_rawseti(L, -2, index++);
        entity = UTIL_FindEntityByString(entity, "targetname", targetname);
    }
    return 1;
}

int EntityFindInSphere(lua_State* L)
{
    const Vector center = ReadVector(L, 1);
    const float radius = CheckFiniteNumber(L, 2);
    if (radius <= 0.0f || radius > 8192.0f)
        return luaL_error(L, "sphere radius must be greater than zero and no more than 8192 units");
    const char* classname = luaL_optstring(L, 3, nullptr);
    lua_newtable(L);
    int index = 1;
    CBaseEntity* entity = nullptr;
    while ((entity = UTIL_FindEntityInSphere(entity, center, radius)) != nullptr)
    {
        if (!classname || FStrEq(STRING(entity->pev->classname), classname))
        {
            PushEntity(L, entity);
            lua_rawseti(L, -2, index++);
        }
    }
    return 1;
}

void RawGetDefinitionField(lua_State* L, int tableIndex, int fieldRef)
{
    lua_rawgeti(L, LUA_REGISTRYINDEX, fieldRef);
    lua_rawget(L, tableIndex);
}

bool ReadDefinitionString(lua_State* L, int tableIndex, int fieldRef,
                         std::string& output)
{
    RawGetDefinitionField(L, tableIndex, fieldRef);
    const int type = lua_type(L, -1);
    if (type == LUA_TSTRING)
        output = lua_tostring(L, -1);
    lua_pop(L, 1);
    return type == LUA_TNIL || type == LUA_TSTRING;
}

bool ReadDefinitionNumber(lua_State* L, int tableIndex, int fieldRef,
                          float& output, bool& hasValue)
{
    RawGetDefinitionField(L, tableIndex, fieldRef);
    const int type = lua_type(L, -1);
    if (type == LUA_TNUMBER)
    {
        const double value = lua_tonumber(L, -1);
        if (std::isfinite(value))
        {
            output = static_cast<float>(value);
            hasValue = true;
        }
        else
        {
            lua_pop(L, 1);
            return false;
        }
    }
    lua_pop(L, 1);
    return type == LUA_TNIL || type == LUA_TNUMBER;
}

bool IsKnownDefinitionField(const char* name)
{
    static const char* fields[] = {
        "classname", "type", "base", "model", "model_world", "script",
        "item_effect", "ammo_type", "weapon_base", "id", "health",
        "pickup_health", "pickup_armor", "ammo_amount", "mins", "maxs", nullptr
    };
    if (!name) return false;
    for (int i = 0; fields[i]; ++i)
        if (std::strcmp(name, fields[i]) == 0) return true;
    return false;
}

bool BuildAndRegisterDefinition(lua_State* L, int table, const char* forcedType,
                                 char* errorText, size_t errorTextSize,
                                 char* scriptPath, size_t scriptPathSize)
{
    lua_pushnil(L);
    while (lua_next(L, table) != 0)
    {
        const bool known = lua_type(L, -2) == LUA_TSTRING &&
                           IsKnownDefinitionField(lua_tostring(L, -2));
        lua_pop(L, 1);
        if (!known)
        {
            lua_pop(L, 1);
            std::snprintf(errorText, errorTextSize, "%s", "definition contains an unknown or non-string field name");
            return false;
        }
    }

    GunmodEntityDefinition definition;
    std::string modelWorld;
    if (!ReadDefinitionString(L, table, g_definitionFieldRefs[DEF_CLASSNAME], definition.classname) ||
        !ReadDefinitionString(L, table, g_definitionFieldRefs[DEF_TYPE], definition.type) ||
        !ReadDefinitionString(L, table, g_definitionFieldRefs[DEF_BASE], definition.base) ||
        !ReadDefinitionString(L, table, g_definitionFieldRefs[DEF_MODEL], definition.model) ||
        !ReadDefinitionString(L, table, g_definitionFieldRefs[DEF_MODEL_WORLD], modelWorld) ||
        !ReadDefinitionString(L, table, g_definitionFieldRefs[DEF_SCRIPT], definition.script) ||
        !ReadDefinitionString(L, table, g_definitionFieldRefs[DEF_ITEM_EFFECT], definition.itemEffect) ||
        !ReadDefinitionString(L, table, g_definitionFieldRefs[DEF_AMMO_TYPE], definition.ammoType) ||
        !ReadDefinitionString(L, table, g_definitionFieldRefs[DEF_WEAPON_BASE], definition.weaponBase))
    {
        std::snprintf(errorText, errorTextSize, "%s", "definition string fields must be strings");
        return false;
    }

    if (definition.model.empty())
        definition.model = modelWorld;

    if (forcedType)
    {
        if (!definition.type.empty() && definition.type != forcedType)
        {
            std::snprintf(errorText, errorTextSize, "%s",
                          "definition type does not match registration module");
            return false;
        }
        definition.type = forcedType;
    }

    RawGetDefinitionField(L, table, g_definitionFieldRefs[DEF_ID]);
    if (lua_type(L, -1) == LUA_TNUMBER)
    {
        if (!lua_isinteger(L, -1) || lua_tointeger(L, -1) < 0 || lua_tointeger(L, -1) > INT_MAX)
        {
            lua_pop(L, 1);
            std::snprintf(errorText, errorTextSize, "%s", "definition id must be a non-negative 32-bit integer");
            return false;
        }
        definition.id = static_cast<int>(lua_tointeger(L, -1));
    }
    else if (!lua_isnil(L, -1))
    {
        lua_pop(L, 1);
        std::snprintf(errorText, errorTextSize, "%s", "definition id must be an integer");
        return false;
    }
    lua_pop(L, 1);

    if (!ReadDefinitionNumber(L, table, g_definitionFieldRefs[DEF_HEALTH], definition.health, definition.hasHealth) ||
        !ReadDefinitionNumber(L, table, g_definitionFieldRefs[DEF_PICKUP_HEALTH], definition.pickupHealth, definition.hasPickupHealth) ||
        !ReadDefinitionNumber(L, table, g_definitionFieldRefs[DEF_PICKUP_ARMOR], definition.pickupArmor, definition.hasPickupArmor))
    {
        std::snprintf(errorText, errorTextSize, "%s", "definition numeric fields must be finite numbers");
        return false;
    }

    RawGetDefinitionField(L, table, g_definitionFieldRefs[DEF_AMMO_AMOUNT]);
    if (lua_type(L, -1) == LUA_TNUMBER)
    {
        if (!lua_isinteger(L, -1) || lua_tointeger(L, -1) <= 0 || lua_tointeger(L, -1) > INT_MAX)
        {
            lua_pop(L, 1);
            std::snprintf(errorText, errorTextSize, "%s", "ammo_amount must be a positive 32-bit integer");
            return false;
        }
        definition.pickupAmmoAmount = static_cast<int>(lua_tointeger(L, -1));
        definition.hasPickupAmmoAmount = true;
    }
    else if (!lua_isnil(L, -1))
    {
        lua_pop(L, 1);
        std::snprintf(errorText, errorTextSize, "%s", "ammo_amount must be an integer");
        return false;
    }
    lua_pop(L, 1);

    RawGetDefinitionField(L, table, g_definitionFieldRefs[DEF_MINS]);
    if (luaL_testudata(L, -1, VECTOR_META))
    {
        LuaVector* mins = CheckVector(L, -1);
        definition.mins[0] = mins->x; definition.mins[1] = mins->y; definition.mins[2] = mins->z;
        definition.hasMins = true;
    }
    else if (!lua_isnil(L, -1))
    {
        lua_pop(L, 1);
        std::snprintf(errorText, errorTextSize, "%s", "mins must be a Vector");
        return false;
    }
    lua_pop(L, 1);

    RawGetDefinitionField(L, table, g_definitionFieldRefs[DEF_MAXS]);
    if (luaL_testudata(L, -1, VECTOR_META))
    {
        LuaVector* maxs = CheckVector(L, -1);
        definition.maxs[0] = maxs->x; definition.maxs[1] = maxs->y; definition.maxs[2] = maxs->z;
        definition.hasMaxs = true;
    }
    else if (!lua_isnil(L, -1))
    {
        lua_pop(L, 1);
        std::snprintf(errorText, errorTextSize, "%s", "maxs must be a Vector");
        return false;
    }
    lua_pop(L, 1);

    std::string error;
    if (!GunmodEntityRegistry::Register(definition, &error))
    {
        std::snprintf(errorText, errorTextSize, "%s", error.c_str());
        return false;
    }
    if (scriptPath && scriptPathSize)
        std::snprintf(scriptPath, scriptPathSize, "%s", definition.script.c_str());
    return true;
}

int RegisterDefinition(lua_State* L, const char* forcedType)
{
    luaL_checktype(L, 1, LUA_TTABLE);
    if (!lua_checkstack(L, 8))
        return luaL_error(L, "not enough Lua stack space to register entity definition");

    char errorText[256] = {};
    char scriptPath[512] = {};
    if (!BuildAndRegisterDefinition(L, lua_absindex(L, 1), forcedType,
                                    errorText, sizeof(errorText), scriptPath, sizeof(scriptPath)))
    {
        lua_pushboolean(L, 0);
        lua_pushstring(L, errorText);
        return 2;
    }
    if (scriptPath[0])
        GunmodLuaRuntime_LoadScript(scriptPath);
    lua_pushboolean(L, 1);
    return 1;
}

int EntityRegisterDefinition(lua_State* L) { return RegisterDefinition(L, nullptr); }
int ItemRegister(lua_State* L) { return RegisterDefinition(L, "item"); }
int PropRegister(lua_State* L) { return RegisterDefinition(L, "prop"); }
int NPCRegister(lua_State* L) { return RegisterDefinition(L, "npc"); }
int WeaponRegister(lua_State* L) { return RegisterDefinition(L, "weapon"); }

bool IsBehaviorCallbackName(const char* name)
{
    static const char* callbacks[] = {
        "spawn", "think", "touch", "use", "take_damage", "killed", "pickup", "remove",
        "primary_attack", "secondary_attack", "reload", nullptr
    };
    if (!name) return false;
    for (int i = 0; callbacks[i]; ++i)
        if (std::strcmp(name, callbacks[i]) == 0) return true;
    return false;
}

int RegisterBehavior(lua_State* L)
{
    luaL_checktype(L, 1, LUA_TSTRING);
    luaL_checktype(L, 2, LUA_TTABLE);
    if (!lua_checkstack(L, 8))
        return luaL_error(L, "not enough Lua stack space to register behavior");

    size_t classnameLength = 0;
    const char* classname = lua_tolstring(L, 1, &classnameLength);
    if (!classnameLength || classnameLength > 63)
    {
        lua_pushboolean(L, 0);
        lua_pushstring(L, "behavior classname must contain 1 to 63 characters");
        return 2;
    }
    for (size_t i = 0; i < classnameLength; ++i)
    {
        const unsigned char c = static_cast<unsigned char>(classname[i]);
        if (!(std::isalnum(c) || c == '_' || c == '-'))
        {
            lua_pushboolean(L, 0);
            lua_pushstring(L, "behavior classname contains unsupported characters");
            return 2;
        }
    }

    lua_newtable(L);
    const int copiedTable = lua_absindex(L, -1);
    int callbackCount = 0;
    lua_pushnil(L);
    while (lua_next(L, 2) != 0)
    {
        if (lua_type(L, -2) != LUA_TSTRING ||
            !IsBehaviorCallbackName(lua_tostring(L, -2)) ||
            !lua_isfunction(L, -1))
        {
            lua_pop(L, 2);
            lua_pushboolean(L, 0);
            lua_pushstring(L, "behavior tables accept only supported callback names mapped to functions");
            return 2;
        }
        if (++callbackCount > 10)
        {
            lua_pop(L, 2);
            lua_pushboolean(L, 0);
            lua_pushstring(L, "behavior table contains too many callbacks");
            return 2;
        }
        lua_pushvalue(L, -2);
        lua_pushvalue(L, -2);
        lua_rawset(L, copiedTable);
        lua_pop(L, 1);
    }
    const int ref = luaL_ref(L, LUA_REGISTRYINDEX);

    lua_rawgeti(L, LUA_REGISTRYINDEX, ref);
    lua_pushstring(L, "think");
    lua_rawget(L, -2);
    const bool hasThink = lua_isfunction(L, -1);
    lua_pop(L, 2);

    std::map<std::string, int>::iterator old = g_behaviors.find(classname);
    if (old == g_behaviors.end() && g_behaviors.size() >= 512)
    {
        luaL_unref(L, LUA_REGISTRYINDEX, ref);
        lua_pushboolean(L, 0);
        lua_pushstring(L, "dynamic behavior registry reached its 512-class limit");
        return 2;
    }
    if (old != g_behaviors.end())
        luaL_unref(L, LUA_REGISTRYINDEX, old->second);
    g_behaviors[classname] = ref;
    g_behaviorHasThink[classname] = hasThink;
    lua_pushboolean(L, 1);
    return 1;
}

int RemoveBehavior(lua_State* L)
{
    const char* classname = luaL_checkstring(L, 1);
    std::map<std::string, int>::iterator found = g_behaviors.find(classname);
    if (found == g_behaviors.end())
    {
        lua_pushboolean(L, 0);
        return 1;
    }
    luaL_unref(L, LUA_REGISTRYINDEX, found->second);
    g_behaviors.erase(found);
    g_behaviorHasThink.erase(classname);
    lua_pushboolean(L, 1);
    return 1;
}

int PlayerGetByIndex(lua_State* L)
{
    const int index = CheckInt32(L, 1);
    if (!gpGlobals || index < 1 || index > gpGlobals->maxClients)
    {
        lua_pushnil(L);
        return 1;
    }
    edict_t* ent = INDEXENT(index);
    CBaseEntity* entity = ent && !ent->free ? CBaseEntity::Instance(ent) : nullptr;
    if (!entity || !entity->IsPlayer())
        lua_pushnil(L);
    else
        PushEntity(L, entity);
    return 1;
}

int PlayerGetAll(lua_State* L)
{
    lua_newtable(L);
    int output = 1;
    if (gpGlobals)
    {
        for (int i = 1; i <= gpGlobals->maxClients; ++i)
        {
            edict_t* ent = INDEXENT(i);
            CBaseEntity* entity = ent && !ent->free ? CBaseEntity::Instance(ent) : nullptr;
            if (entity && entity->IsPlayer())
            {
                PushEntity(L, entity);
                lua_rawseti(L, -2, output++);
            }
        }
    }
    return 1;
}

int PlayerGetName(lua_State* L)
{
    CBasePlayer* player = CheckPlayer(L, 1);
    lua_pushstring(L, STRING(player->pev->netname));
    return 1;
}

int PlayerGetHealth(lua_State* L)
{
    lua_pushnumber(L, CheckPlayer(L, 1)->pev->health);
    return 1;
}

int PlayerSetHealth(lua_State* L)
{
    CheckPlayer(L, 1)->pev->health = CheckFiniteNumber(L, 2);
    return 0;
}

int PlayerTakeHealth(lua_State* L)
{
    CBasePlayer* player = CheckPlayer(L, 1);
    lua_pushinteger(L, player->TakeHealth(player, CheckFiniteNumber(L, 2), DMG_GENERIC));
    return 1;
}

int PlayerTakeArmor(lua_State* L)
{
    CBasePlayer* player = CheckPlayer(L, 1);
    lua_pushinteger(L, player->TakeArmor(player, CheckFiniteNumber(L, 2), 0));
    return 1;
}

int PlayerGetFrags(lua_State* L)
{
    lua_pushnumber(L, CheckPlayer(L, 1)->pev->frags);
    return 1;
}

int PlayerGetDeaths(lua_State* L)
{
    lua_pushinteger(L, CheckPlayer(L, 1)->m_iDeaths);
    return 1;
}

int PlayerGetTeam(lua_State* L)
{
    CBasePlayer* player = CheckPlayer(L, 1);
    lua_pushstring(L, player->m_szTeamName);
    return 1;
}

int PlayerGetArmor(lua_State* L)
{
    lua_pushnumber(L, CheckPlayer(L, 1)->pev->armorvalue);
    return 1;
}

int PlayerGetMaxArmor(lua_State* L)
{
    lua_pushinteger(L, CheckPlayer(L, 1)->MaxArmor());
    return 1;
}

int PlayerSetMaxArmor(lua_State* L)
{
    const lua_Integer value = luaL_checkinteger(L, 2);
    if (value < 0 || value > 32767)
        return luaL_error(L, "maximum armor must be between 0 and 32767");
    const bool clampValue = lua_isnoneornil(L, 3) ? true : lua_toboolean(L, 3) != 0;
    CheckPlayer(L, 1)->SetMaxArmor(static_cast<int>(value), clampValue);
    return 0;
}

int PlayerGetEyePosition(lua_State* L)
{
    CBasePlayer* player = CheckPlayer(L, 1);
    PushVector(L, player->pev->origin + player->pev->view_ofs);
    return 1;
}

int PlayerGetViewAngles(lua_State* L)
{
    PushVector(L, CheckPlayer(L, 1)->pev->v_angle);
    return 1;
}

int PlayerSetViewAngles(lua_State* L)
{
    CBasePlayer* player = CheckPlayer(L, 1);
    player->pev->v_angle = ReadVector(L, 2);
    player->pev->fixangle = 1;
    return 0;
}

int PlayerIsAlive(lua_State* L)
{
    CBasePlayer* player = CheckPlayer(L, 1);
    lua_pushboolean(L, player->pev->deadflag == DEAD_NO && player->pev->health > 0.0f);
    return 1;
}

int PlayerGetButtons(lua_State* L)
{
    lua_pushinteger(L, CheckPlayer(L, 1)->pev->button);
    return 1;
}

int PlayerGetButtonsPressed(lua_State* L)
{
    lua_pushinteger(L, CheckPlayer(L, 1)->m_afButtonPressed);
    return 1;
}

int PlayerGetButtonsReleased(lua_State* L)
{
    lua_pushinteger(L, CheckPlayer(L, 1)->m_afButtonReleased);
    return 1;
}

int PlayerGetAimVector(lua_State* L)
{
    CBasePlayer* player = CheckPlayer(L, 1);
    UTIL_MakeVectors(player->pev->v_angle + player->pev->punchangle);
    PushVector(L, Vector(gpGlobals->v_forward[0], gpGlobals->v_forward[1], gpGlobals->v_forward[2]));
    return 1;
}

int PlayerGetActiveWeapon(lua_State* L)
{
    PushEntity(L, CheckPlayer(L, 1)->m_pActiveItem);
    return 1;
}

int PlayerGetAmmo(lua_State* L)
{
    CBasePlayer* player = CheckPlayer(L, 1);
    const char* ammoName = luaL_checkstring(L, 2);
    const AmmoType* ammoType = CBasePlayerWeapon::GetAmmoType(ammoName);
    lua_pushinteger(L, ammoType ? player->AmmoInventory(ammoType->id) : 0);
    return 1;
}

int PlayerSetArmor(lua_State* L)
{
    CheckPlayer(L, 1)->pev->armorvalue = static_cast<float>(luaL_checknumber(L, 2));
    return 0;
}

int PlayerGive(lua_State* L)
{
    CBasePlayer* player = CheckPlayer(L, 1);
    player->GiveNamedItem(luaL_checkstring(L, 2));
    lua_pushboolean(L, 1);
    return 1;
}

int PlayerGiveAmmo(lua_State* L)
{
    CBasePlayer* player = CheckPlayer(L, 1);
    const lua_Integer requestedAmount = luaL_checkinteger(L, 2);
    if (requestedAmount < 0 || requestedAmount > 32767)
        return luaL_error(L, "ammo amount must be between 0 and 32767");
    const char* ammo = luaL_checkstring(L, 3);
    lua_pushinteger(L, player->GiveAmmo(static_cast<int>(requestedAmount), ammo));
    return 1;
}

int PlayerPrintMessage(lua_State* L)
{
    CBasePlayer* player = CheckPlayer(L, 1);
    CLIENT_PRINTF(player->edict(), print_chat, luaL_checkstring(L, 2));
    return 0;
}

int PlayerPlaySound(lua_State* L)
{
    CBasePlayer* player = CheckPlayer(L, 1);
    player->EmitSound(CHAN_AUTO, luaL_checkstring(L, 2), 1.0f, ATTN_NORM);
    return 0;
}

int NPCGetEnemy(lua_State* L)
{
    CBaseMonster* monster = CheckMonster(L, 1);
    PushEntity(L, static_cast<CBaseEntity*>(monster->m_hEnemy));
    return 1;
}

int NPCSetEnemy(lua_State* L)
{
    CBaseMonster* monster = CheckMonster(L, 1);
    monster->m_hEnemy = lua_isnoneornil(L, 2) ? nullptr : CheckEntity(L, 2);
    return 0;
}

int NPCGetState(lua_State* L)
{
    lua_pushinteger(L, static_cast<int>(CheckMonster(L, 1)->m_MonsterState));
    return 1;
}

int NPCSetState(lua_State* L)
{
    CBaseMonster* monster = CheckMonster(L, 1);
    const MONSTERSTATE state = static_cast<MONSTERSTATE>(CheckInt32(L, 2));
    monster->m_IdealMonsterState = state;
    return 0;
}

int NPCSetActivity(lua_State* L)
{
    CBaseMonster* monster = CheckMonster(L, 1);
    monster->m_IdealActivity = static_cast<Activity>(CheckInt32(L, 2));
    return 0;
}

int NPCGetTarget(lua_State* L)
{
    PushEntity(L, static_cast<CBaseEntity*>(CheckMonster(L, 1)->m_hTargetEnt));
    return 1;
}

int NPCSetTarget(lua_State* L)
{
    CBaseMonster* monster = CheckMonster(L, 1);
    monster->m_hTargetEnt = lua_isnoneornil(L, 2) ? nullptr : CheckEntity(L, 2);
    return 0;
}

int NPCGetMoveGoal(lua_State* L)
{
    PushEntity(L, static_cast<CBaseEntity*>(CheckMonster(L, 1)->m_hMoveGoalEnt));
    return 1;
}

int NPCSetMoveGoal(lua_State* L)
{
    CBaseMonster* monster = CheckMonster(L, 1);
    monster->m_hMoveGoalEnt = lua_isnoneornil(L, 2) ? nullptr : CheckEntity(L, 2);
    return 0;
}

int NPCSetSchedule(lua_State* L)
{
    CBaseMonster* monster = CheckMonster(L, 1);
    const char* scheduleName = luaL_checkstring(L, 2);
    Schedule_t* schedule = monster->ScheduleFromName(scheduleName);
    if (!schedule)
    {
        lua_pushboolean(L, 0);
        return 1;
    }
    monster->ChangeSchedule(schedule);
    lua_pushboolean(L, 1);
    return 1;
}

int NPCGetActivity(lua_State* L)
{
    lua_pushinteger(L, static_cast<int>(CheckMonster(L, 1)->m_Activity));
    return 1;
}

int WeaponGetId(lua_State* L)
{
    lua_pushinteger(L, GetWeaponIdByName(luaL_checkstring(L, 1)));
    return 1;
}

int WeaponGetClassname(lua_State* L)
{
    const int id = CheckInt32(L, 1);
    if (id <= 0 || id >= MAX_WEAPONS || !AccessWeaponInfo(id).classname)
        lua_pushnil(L);
    else
        lua_pushstring(L, AccessWeaponInfo(id).classname);
    return 1;
}

int WeaponGetPlayer(lua_State* L)
{
    PushEntity(L, CheckWeapon(L, 1)->m_pPlayer);
    return 1;
}

int WeaponGetPrimaryAmmoName(lua_State* L)
{
    const char* name = CheckWeapon(L, 1)->pszAmmo1();
    if (name) lua_pushstring(L, name);
    else lua_pushnil(L);
    return 1;
}

int WeaponGetSecondaryAmmoName(lua_State* L)
{
    const char* name = CheckWeapon(L, 1)->pszAmmo2();
    if (name) lua_pushstring(L, name);
    else lua_pushnil(L);
    return 1;
}

int WeaponGetMaxClip(lua_State* L)
{
    lua_pushinteger(L, CheckWeapon(L, 1)->iMaxClip());
    return 1;
}

int WeaponGetWeight(lua_State* L)
{
    lua_pushinteger(L, CheckWeapon(L, 1)->iWeight());
    return 1;
}

int WeaponGetSlot(lua_State* L)
{
    lua_pushinteger(L, CheckWeapon(L, 1)->iItemPosition());
    return 1;
}

int WeaponGetClip(lua_State* L)
{
    lua_pushinteger(L, CheckWeapon(L, 1)->m_iClip);
    return 1;
}

int WeaponSetClip(lua_State* L)
{
    const lua_Integer clip = luaL_checkinteger(L, 2);
    if (clip < -1 || clip > 32767)
        return luaL_error(L, "weapon clip must be between -1 and 32767");
    CheckWeapon(L, 1)->m_iClip = static_cast<int>(clip);
    return 0;
}

int WeaponSendAnimation(lua_State* L)
{
    CBasePlayerWeapon* weapon = CheckWeapon(L, 1);
    const int animation = CheckInt32(L, 2);
    if (lua_isnoneornil(L, 3))
        weapon->SendWeaponAnim(animation);
    else
        weapon->SendWeaponAnim(animation, CheckInt32(L, 3));
    return 0;
}

int WeaponGetTimeWeaponIdle(lua_State* L)
{
    lua_pushnumber(L, CheckWeapon(L, 1)->m_flTimeWeaponIdle);
    return 1;
}

int WeaponSetTimeWeaponIdle(lua_State* L)
{
    CheckWeapon(L, 1)->m_flTimeWeaponIdle = CheckFiniteNumber(L, 2);
    return 0;
}

int WeaponGetNextPrimaryAttack(lua_State* L)
{
    lua_pushnumber(L, CheckWeapon(L, 1)->m_flNextPrimaryAttack);
    return 1;
}

int WeaponSetNextPrimaryAttack(lua_State* L)
{
    CheckWeapon(L, 1)->m_flNextPrimaryAttack = static_cast<float>(luaL_checknumber(L, 2));
    return 0;
}

int WeaponGetNextSecondaryAttack(lua_State* L)
{
    lua_pushnumber(L, CheckWeapon(L, 1)->m_flNextSecondaryAttack);
    return 1;
}

int WeaponSetNextSecondaryAttack(lua_State* L)
{
    CheckWeapon(L, 1)->m_flNextSecondaryAttack = static_cast<float>(luaL_checknumber(L, 2));
    return 0;
}

int WeaponFireBullets(lua_State* L)
{
    CBaseEntity* shooter = CheckEntity(L, 1);
    const lua_Integer requestedCount = luaL_checkinteger(L, 2);
    if (requestedCount < 1 || requestedCount > 32)
        return luaL_error(L, "bullet count must be between 1 and 32");
    const Vector source = ReadVector(L, 3);
    const Vector direction = ReadVector(L, 4);
    const Vector spread = ReadVector(L, 5);
    const float distance = static_cast<float>(luaL_checknumber(L, 6));
    const float damage = static_cast<float>(luaL_checknumber(L, 7));
    if (!std::isfinite(distance) || distance <= 0.0f ||
        !std::isfinite(damage) || damage < 0.0f)
        return luaL_error(L, "bullet distance must be positive and damage must be finite and non-negative");
    shooter->FireBullets(static_cast<unsigned int>(requestedCount), source, direction, spread,
                         distance, damage, 4, shooter->pev);
    return 0;
}

void PushTraceResult(lua_State* L, const TraceResult& trace)
{
    lua_newtable(L);
    lua_pushboolean(L, trace.flFraction < 1.0f || trace.fAllSolid || trace.fStartSolid);
    lua_setfield(L, -2, "Hit");
    lua_pushnumber(L, trace.flFraction);
    lua_setfield(L, -2, "Fraction");
    lua_pushboolean(L, trace.fStartSolid != 0);
    lua_setfield(L, -2, "StartSolid");
    lua_pushboolean(L, trace.fAllSolid != 0);
    lua_setfield(L, -2, "AllSolid");
    PushVector(L, trace.vecEndPos);
    lua_setfield(L, -2, "EndPos");
    PushVector(L, trace.vecPlaneNormal);
    lua_setfield(L, -2, "Normal");
    PushEntity(L, trace.pHit);
    lua_setfield(L, -2, "Entity");
}

int TraceLine(lua_State* L)
{
    const Vector start = ReadVector(L, 1);
    const Vector end = ReadVector(L, 2);
    edict_t* ignore = lua_isnoneornil(L, 3) ? nullptr : CheckEntity(L, 3)->edict();
    TraceResult trace;
    TRACE_LINE(start, end, 0, ignore, &trace);
    PushTraceResult(L, trace);
    return 1;
}

int TraceHull(lua_State* L)
{
    const Vector start = ReadVector(L, 1);
    const Vector end = ReadVector(L, 2);
    const int hull = CheckInt32(L, 3);
    if (hull < 0 || hull > 3)
        return luaL_error(L, "hull number must be between 0 and 3");
    edict_t* ignore = lua_isnoneornil(L, 4) ? nullptr : CheckEntity(L, 4)->edict();
    TraceResult trace;
    TRACE_HULL(start, end, 0, hull, ignore, &trace);
    PushTraceResult(L, trace);
    return 1;
}

void AddHook(const std::string& name, const std::string& id, int callback)
{
    std::map<std::string, std::vector<LuaHook> >::iterator existing = g_hooks.find(name);
    if (existing == g_hooks.end() && g_hooks.size() >= 512)
    {
        luaL_unref(g_lua, LUA_REGISTRYINDEX, callback);
        ALERT(at_console, "[Gunmod Lua] hook registry reached its 512-name limit\n");
        return;
    }
    std::vector<LuaHook>& list = g_hooks[name];
    for (std::vector<LuaHook>::iterator it = list.begin(); it != list.end(); ++it)
    {
        if (it->id == id)
        {
            luaL_unref(g_lua, LUA_REGISTRYINDEX, it->callback);
            it->callback = callback;
            it->generation = ++g_nextHookGeneration;
            return;
        }
    }
    if (list.size() >= 256)
    {
        luaL_unref(g_lua, LUA_REGISTRYINDEX, callback);
        ALERT(at_console, "[Gunmod Lua] hook '%s' reached the 256-listener limit\n", name.c_str());
        return;
    }
    LuaHook hook;
    hook.id = id;
    hook.callback = callback;
    hook.generation = ++g_nextHookGeneration;
    list.push_back(hook);
}

bool IsHookReferenceActive(const char* name, const std::string& id, unsigned int generation)
{
    std::map<std::string, std::vector<LuaHook> >::const_iterator found = g_hooks.find(name);
    if (found == g_hooks.end()) return false;
    for (std::vector<LuaHook>::const_iterator it = found->second.begin(); it != found->second.end(); ++it)
        if (it->id == id && it->generation == generation) return true;
    return false;
}

int HookAdd(lua_State* L)
{
    luaL_checktype(L, 1, LUA_TSTRING);
    luaL_checktype(L, 2, LUA_TSTRING);
    luaL_checktype(L, 3, LUA_TFUNCTION);
    lua_pushvalue(L, 3);
    const char* nameValue = lua_tostring(L, 1);
    const char* idValue = lua_tostring(L, 2);
    if (!nameValue[0] || std::strlen(nameValue) > 63 || !idValue[0] || std::strlen(idValue) > 63)
        return luaL_error(L, "hook names and ids must contain 1 to 63 characters");
    const int callback = luaL_ref(L, LUA_REGISTRYINDEX);
    const std::string name = nameValue;
    const std::string id = idValue;
    AddHook(name, id, callback);
    return 0;
}

int HookRemove(lua_State* L)
{
    luaL_checktype(L, 1, LUA_TSTRING);
    luaL_checktype(L, 2, LUA_TSTRING);
    const std::string name = lua_tostring(L, 1);
    const std::string id = lua_tostring(L, 2);
    std::map<std::string, std::vector<LuaHook> >::iterator found = g_hooks.find(name);
    if (found == g_hooks.end()) return 0;
    std::vector<LuaHook>& list = found->second;
    for (std::vector<LuaHook>::iterator it = list.begin(); it != list.end(); ++it)
    {
        if (it->id == id)
        {
            luaL_unref(L, LUA_REGISTRYINDEX, it->callback);
            list.erase(it);
            break;
        }
    }
    return 0;
}

int HookRun(lua_State* L)
{
    luaL_checktype(L, 1, LUA_TSTRING);
    if (!lua_checkstack(L, lua_gettop(L) + 4))
        return luaL_error(L, "not enough Lua stack space to run hooks");
    const std::string name = lua_tostring(L, 1);
    std::map<std::string, std::vector<LuaHook> >::iterator found = g_hooks.find(name);
    if (found == g_hooks.end())
    {
        lua_pushnil(L);
        return 1;
    }

    const std::vector<LuaHook> callbacks = found->second;

    const int argumentCount = lua_gettop(L) - 1;
    for (std::vector<LuaHook>::const_iterator it = callbacks.begin(); it != callbacks.end(); ++it)
    {
        if (!IsHookReferenceActive(name.c_str(), it->id, it->generation)) continue;
        lua_rawgeti(L, LUA_REGISTRYINDEX, it->callback);
        for (int arg = 0; arg < argumentCount; ++arg)
            lua_pushvalue(L, arg + 2);
        if (ProtectedCall(L, argumentCount, 1) != LUA_OK)
        {
            ALERT(at_console, "[Gunmod Lua] hook '%s': %s\n", name.c_str(), lua_tostring(L, -1));
            lua_pop(L, 1);
            continue;
        }
        if (!lua_isnil(L, -1))
            return 1;
        lua_pop(L, 1);
    }
    lua_pushnil(L);
    return 1;
}

int EventAddListener(lua_State* L)
{
    luaL_checktype(L, 1, LUA_TSTRING);
    luaL_checktype(L, 2, LUA_TSTRING);
    luaL_checktype(L, 3, LUA_TFUNCTION);
    lua_pushvalue(L, 3);
    const char* eventName = lua_tostring(L, 1);
    const char* idValue = lua_tostring(L, 2);
    if (!eventName[0] || std::strlen(eventName) > 57 || !idValue[0] || std::strlen(idValue) > 63)
        return luaL_error(L, "event names and listener ids must contain 1 to 63 characters");
    const int callback = luaL_ref(L, LUA_REGISTRYINDEX);
    const std::string name = std::string("event:") + eventName;
    const std::string id = idValue;
    AddHook(name, id, callback);
    return 0;
}

int EventRemoveListener(lua_State* L)
{
    luaL_checktype(L, 1, LUA_TSTRING);
    luaL_checktype(L, 2, LUA_TSTRING);
    const std::string name = std::string("event:") + lua_tostring(L, 1);
    const std::string id = lua_tostring(L, 2);
    std::map<std::string, std::vector<LuaHook> >::iterator found = g_hooks.find(name);
    if (found == g_hooks.end()) return 0;
    std::vector<LuaHook>& list = found->second;
    for (std::vector<LuaHook>::iterator it = list.begin(); it != list.end(); ++it)
    {
        if (it->id == id)
        {
            luaL_unref(L, LUA_REGISTRYINDEX, it->callback);
            list.erase(it);
            break;
        }
    }
    return 0;
}

int EventEmit(lua_State* L)
{
    luaL_checktype(L, 1, LUA_TSTRING);
    if (!lua_checkstack(L, 4))
        return luaL_error(L, "not enough Lua stack space to emit event");
    const std::string name = std::string("event:") + lua_tostring(L, 1);
    std::map<std::string, std::vector<LuaHook> >::iterator found = g_hooks.find(name);
    if (found == g_hooks.end()) return 0;
    const std::vector<LuaHook> callbacks = found->second;
    for (std::vector<LuaHook>::const_iterator it = callbacks.begin(); it != callbacks.end(); ++it)
    {
        if (!IsHookReferenceActive(name.c_str(), it->id, it->generation)) continue;
        lua_rawgeti(L, LUA_REGISTRYINDEX, it->callback);
        if (lua_isnoneornil(L, 2)) lua_pushnil(L); else lua_pushvalue(L, 2);
        if (ProtectedCall(L, 1, 0) != LUA_OK)
        {
            ALERT(at_console, "[Gunmod Lua] event '%s': %s\n", name.c_str(), lua_tostring(L, -1));
            lua_pop(L, 1);
        }
    }
    return 0;
}

int TimerRemove(lua_State* L)
{
    luaL_checktype(L, 1, LUA_TSTRING);
    const std::string name = lua_tostring(L, 1);
    std::map<std::string, LuaTimer>::iterator found = g_timers.find(name);
    if (found != g_timers.end())
    {
        luaL_unref(L, LUA_REGISTRYINDEX, found->second.callback);
        luaL_unref(L, LUA_REGISTRYINDEX, found->second.nameRef);
        g_timers.erase(found);
    }
    return 0;
}

int TimerCreate(lua_State* L)
{
    luaL_checktype(L, 1, LUA_TSTRING);
    luaL_checktype(L, 2, LUA_TNUMBER);
    luaL_checktype(L, 3, LUA_TNUMBER);
    luaL_checktype(L, 4, LUA_TFUNCTION);
    const float requestedDelay = static_cast<float>(lua_tonumber(L, 2));
    const lua_Integer requestedRepetitions = luaL_checkinteger(L, 3);
    if (!std::isfinite(requestedDelay) || requestedDelay <= 0.0f)
    {
        lua_pushboolean(L, 0);
        lua_pushstring(L, "timer interval must be finite and greater than zero");
        return 2;
    }
    if (requestedRepetitions < 0 || requestedRepetitions > INT_MAX)
    {
        lua_pushboolean(L, 0);
        lua_pushstring(L, "timer repetitions must be between 0 and INT_MAX");
        return 2;
    }
    const float delay = std::max(0.01f, requestedDelay);
    const int repetitions = static_cast<int>(requestedRepetitions);
    const char* nameValue = lua_tostring(L, 1);
    if (!nameValue[0] || std::strlen(nameValue) > 63)
    {
        lua_pushboolean(L, 0);
        lua_pushstring(L, "timer names must contain 1 to 63 characters");
        return 2;
    }
    lua_pushvalue(L, 1);
    const int nameRef = luaL_ref(L, LUA_REGISTRYINDEX);
    lua_pushvalue(L, 4);
    const int callback = luaL_ref(L, LUA_REGISTRYINDEX);
    const std::string name = nameValue;

    std::map<std::string, LuaTimer>::iterator old = g_timers.find(name);
    if (old == g_timers.end() && g_timers.size() >= 256)
    {
        luaL_unref(L, LUA_REGISTRYINDEX, callback);
        luaL_unref(L, LUA_REGISTRYINDEX, nameRef);
        lua_pushboolean(L, 0);
        return 1;
    }
    if (old != g_timers.end())
    {
        luaL_unref(L, LUA_REGISTRYINDEX, old->second.callback);
        luaL_unref(L, LUA_REGISTRYINDEX, old->second.nameRef);
        g_timers.erase(old);
    }

    LuaTimer timer;
    timer.name = name;
    timer.callback = callback;
    timer.nameRef = nameRef;
    timer.interval = delay;
    timer.nextTime = gpGlobals ? gpGlobals->time + delay : delay;
    timer.remaining = repetitions;
    timer.generation = ++g_nextTimerGeneration;
    g_timers[name] = timer;
    lua_pushboolean(L, 1);
    return 1;
}

int TimerSimple(lua_State* L)
{
    luaL_checktype(L, 1, LUA_TNUMBER);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    const float requestedDelay = static_cast<float>(lua_tonumber(L, 1));
    if (!std::isfinite(requestedDelay) || requestedDelay <= 0.0f)
        return luaL_error(L, "timer delay must be finite and greater than zero");
    const float delay = std::max(0.01f, requestedDelay);
    lua_pushfstring(L, "__simple_%d", static_cast<int>(++g_simpleTimerId));
    const int nameRef = luaL_ref(L, LUA_REGISTRYINDEX);
    lua_pushvalue(L, 2);
    const int callback = luaL_ref(L, LUA_REGISTRYINDEX);
    lua_rawgeti(L, LUA_REGISTRYINDEX, nameRef);
    const std::string name = lua_tostring(L, -1);
    lua_pop(L, 1);
    if (g_timers.size() >= 256)
    {
        luaL_unref(L, LUA_REGISTRYINDEX, callback);
        luaL_unref(L, LUA_REGISTRYINDEX, nameRef);
        lua_pushboolean(L, 0);
        return 1;
    }
    LuaTimer timer;
    timer.name = name;
    timer.callback = callback;
    timer.nameRef = nameRef;
    timer.interval = delay;
    timer.nextTime = gpGlobals ? gpGlobals->time + delay : delay;
    timer.remaining = 1;
    timer.generation = ++g_nextTimerGeneration;
    g_timers[name] = timer;
    lua_pushboolean(L, 1);
    return 1;
}

int ConfigGet(lua_State* L)
{
    const char* value = CVAR_GET_STRING(luaL_checkstring(L, 1));
    lua_pushstring(L, value ? value : "");
    return 1;
}

int ConfigGetNumber(lua_State* L)
{
    lua_pushnumber(L, CVAR_GET_FLOAT(luaL_checkstring(L, 1)));
    return 1;
}

int ConfigSet(lua_State* L)
{
    CVAR_SET_STRING(luaL_checkstring(L, 1), luaL_checkstring(L, 2));
    return 0;
}

int ScriptLoad(lua_State* L)
{
    luaL_checktype(L, 1, LUA_TSTRING);
    size_t length = 0;
    const char* relativePath = lua_tolstring(L, 1, &length);
    if (length > 255 || std::strlen(relativePath) != length)
        return luaL_error(L, "script path must be at most 255 bytes and contain no embedded NUL");
    lua_pushboolean(L, GunmodLuaRuntime_LoadScript(relativePath));
    return 1;
}

int ResourcePrecacheModel(lua_State* L)
{
    lua_pushinteger(L, PRECACHE_MODEL(const_cast<char*>(luaL_checkstring(L, 1))));
    return 1;
}

int ResourcePrecacheSound(lua_State* L)
{
    lua_pushinteger(L, PRECACHE_SOUND(const_cast<char*>(luaL_checkstring(L, 1))));
    return 1;
}

int GameGetMapName(lua_State* L)
{
    if (g_dispatchingMapEnd)
        lua_pushstring(L, g_currentMapName.c_str());
    else
        lua_pushstring(L, gpGlobals ? STRING(gpGlobals->mapname) : "");
    return 1;
}

int GameGetTime(lua_State* L)
{
    lua_pushnumber(L, gpGlobals ? gpGlobals->time : 0.0f);
    return 1;
}

int GameGetMaxPlayers(lua_State* L)
{
    lua_pushinteger(L, gpGlobals ? gpGlobals->maxClients : 0);
    return 1;
}

int GameIsDedicated(lua_State* L)
{
    lua_pushboolean(L, IS_DEDICATED_SERVER());
    return 1;
}

int CommandRegister(lua_State* L);

struct LuaCommandInvocation
{
    int callback;
    int argc;
    const char* rawArgs;
    const char* argv[64];
};

int LuaDispatchCommand(lua_State* L)
{
    LuaCommandInvocation* invocation =
        static_cast<LuaCommandInvocation*>(lua_touserdata(L, 1));
    if (!invocation) return 0;

    lua_rawgeti(L, LUA_REGISTRYINDEX, invocation->callback);
    lua_newtable(L);
    for (int i = 1; i < invocation->argc; ++i)
    {
        lua_pushstring(L, invocation->argv[i] ? invocation->argv[i] : "");
        lua_rawseti(L, -2, i);
    }
    lua_pushstring(L, invocation->rawArgs ? invocation->rawArgs : "");
    lua_call(L, 2, 0);
    return 0;
}

void GunmodLua_CommandDispatch(void)
{
    if (!g_lua || !g_engfuncs.pfnCmd_Argv || !g_engfuncs.pfnCmd_Argc ||
        !lua_checkstack(g_lua, 4))
        return;

    const char* commandName = CMD_ARGV(0);
    std::map<std::string, int>::iterator found = g_commands.find(commandName ? commandName : "");
    if (found == g_commands.end())
        return;

    LuaCommandInvocation invocation = {};
    invocation.callback = found->second;
    invocation.argc = CMD_ARGC();
    if (invocation.argc > 64) invocation.argc = 64;
    invocation.rawArgs = CMD_ARGS();
    for (int i = 1; i < invocation.argc; ++i)
        invocation.argv[i] = CMD_ARGV(i);

    lua_pushcfunction(g_lua, LuaDispatchCommand);
    lua_pushlightuserdata(g_lua, &invocation);
    if (ProtectedCall(g_lua, 1, 0) != LUA_OK)
    {
        ALERT(at_console, "[Gunmod Lua] command '%s': %s\n",
              commandName ? commandName : "", lua_tostring(g_lua, -1));
        lua_pop(g_lua, 1);
    }
}

int CommandRegister(lua_State* L)
{
    luaL_checktype(L, 1, LUA_TSTRING);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    const char* nameValue = lua_tostring(L, 1);
    if (std::strlen(nameValue) > 63)
    {
        lua_pushboolean(L, 0);
        lua_pushstring(L, "Lua command names cannot exceed 63 characters");
        return 2;
    }
    if (std::strncmp(nameValue, "gm_", 3) != 0 && std::strncmp(nameValue, "gunmod_", 7) != 0)
    {
        lua_pushboolean(L, 0);
        lua_pushstring(L, "Lua commands must start with gm_ or gunmod_");
        return 2;
    }
    if (std::strpbrk(nameValue, " \t\r\n;") != nullptr)
    {
        lua_pushboolean(L, 0);
        lua_pushstring(L, "invalid console command name");
        return 2;
    }

    const std::string name = nameValue;
    std::map<std::string, int>::iterator old = g_commands.find(name);
    if (old == g_commands.end() && g_commands.size() >= 256)
    {
        lua_pushboolean(L, 0);
        lua_pushstring(L, "Lua command registry reached its 256-command limit");
        return 2;
    }
    lua_pushvalue(L, 2);
    const int callback = luaL_ref(L, LUA_REGISTRYINDEX);
    if (old != g_commands.end())
        luaL_unref(L, LUA_REGISTRYINDEX, old->second);

    g_commands[name] = callback;
    if (g_engfuncs.pfnAddServerCommand)
        g_engfuncs.pfnAddServerCommand(name.c_str(), GunmodLua_CommandDispatch);
    lua_pushboolean(L, 1);
    return 1;
}

int CommandRemove(lua_State* L)
{
    const char* name = luaL_checkstring(L, 1);
    std::map<std::string, int>::iterator found = g_commands.find(name);
    if (found == g_commands.end())
    {
        lua_pushboolean(L, 0);
        return 1;
    }
    luaL_unref(L, LUA_REGISTRYINDEX, found->second);
    g_commands.erase(found);
    lua_pushboolean(L, 1);
    return 1;
}

int PhysicsIsAvailable(lua_State* L)
{
    lua_pushboolean(L, 0);
    return 1;
}

void RegisterMetatables(lua_State* L)
{
    if (luaL_newmetatable(L, VECTOR_META))
    {
        static const luaL_Reg methods[] = {
            {"Length", VectorLength}, {"Normalize", VectorNormalize},
            {"Dot", VectorDot}, {"Cross", VectorCross}, {nullptr, nullptr}
        };
        luaL_setfuncs(L, methods, 0);
        lua_pushcfunction(L, VectorIndex); lua_setfield(L, -2, "__index");
        lua_pushcfunction(L, VectorNewIndex); lua_setfield(L, -2, "__newindex");
        lua_pushstring(L, "protected"); lua_setfield(L, -2, "__metatable");
        lua_pushcfunction(L, VectorToString); lua_setfield(L, -2, "__tostring");
        lua_pushcfunction(L, VectorAdd); lua_setfield(L, -2, "__add");
        lua_pushcfunction(L, VectorSub); lua_setfield(L, -2, "__sub");
        lua_pushcfunction(L, VectorMul); lua_setfield(L, -2, "__mul");
        lua_pushcfunction(L, VectorDiv); lua_setfield(L, -2, "__div");
        lua_pushcfunction(L, VectorUnm); lua_setfield(L, -2, "__unm");
        lua_pushcfunction(L, VectorEqual); lua_setfield(L, -2, "__eq");
    }
    lua_pop(L, 1);

    if (luaL_newmetatable(L, ENTITY_META))
    {
        static const luaL_Reg methods[] = {
            {"IsValid", EntityIsValid}, {"GetIndex", EntityGetIndex},
            {"GetClassname", EntityGetClassname}, {"GetModel", EntityGetModel},
            {"SetModel", EntitySetModel}, {"GetOrigin", EntityGetOrigin},
            {"SetOrigin", EntitySetOrigin}, {"GetAngles", EntityGetAngles},
            {"SetAngles", EntitySetAngles},
            {"GetMins", EntityGetMins}, {"GetMaxs", EntityGetMaxs}, {"SetSize", EntitySetSize},
            {"GetVelocity", EntityGetVelocity},
            {"SetVelocity", EntitySetVelocity}, {"AddVelocity", EntityAddVelocity},
            {"GetGravity", EntityGetGravity}, {"SetGravity", EntitySetGravity},
            {"GetFriction", EntityGetFriction}, {"SetFriction", EntitySetFriction},
            {"GetRenderMode", EntityGetRenderMode}, {"SetRenderMode", EntitySetRenderMode},
            {"GetRenderAmount", EntityGetRenderAmount}, {"SetRenderAmount", EntitySetRenderAmount},
            {"GetRenderColor", EntityGetRenderColor}, {"SetRenderColor", EntitySetRenderColor},
            {"GetSequence", EntityGetSequence}, {"SetSequence", EntitySetSequence},
            {"GetFrame", EntityGetFrame}, {"SetFrame", EntitySetFrame},
            {"GetSkin", EntityGetSkin}, {"SetSkin", EntitySetSkin},
            {"GetBody", EntityGetBody}, {"SetBody", EntitySetBody},
            {"GetEffects", EntityGetEffects}, {"SetEffects", EntitySetEffects},
            {"GetRenderFx", EntityGetRenderFx}, {"SetRenderFx", EntitySetRenderFx},
            {"GetHealth", EntityGetHealth}, {"SetHealth", EntitySetHealth},
            {"TakeHealth", EntityTakeHealth}, {"TakeDamage", EntityTakeDamage},
            {"GetMaxHealth", EntityGetMaxHealth}, {"SetMaxHealth", EntitySetMaxHealth},
            {"GetFlags", EntityGetFlags}, {"SetFlags", EntitySetFlags},
            {"GetNextThink", EntityGetNextThink}, {"SetNextThink", EntitySetNextThink},
            {"GetWaterLevel", EntityGetWaterLevel}, {"GetGroundEntity", EntityGetGroundEntity},
            {"EmitSound", EntityEmitSound},
            {"GetTargetname", EntityGetTargetname}, {"SetTargetname", EntitySetTargetname},
            {"GetOwner", EntityGetOwner}, {"SetOwner", EntitySetOwner},
            {"GetMoveType", EntityGetMoveType}, {"SetMoveType", EntitySetMoveType},
            {"GetSolid", EntityGetSolid}, {"SetSolid", EntitySetSolid},
            {"IsPlayer", EntityIsPlayer}, {"IsNPC", EntityIsNPC},
            {"Remove", EntityRemove}, {nullptr, nullptr}
        };
        luaL_setfuncs(L, methods, 0);
        lua_pushvalue(L, -1);
        lua_setfield(L, -2, "__index");
    }
    lua_pop(L, 1);
}

void SetModule(lua_State* L, const char* name, const luaL_Reg* functions)
{
    lua_newtable(L);
    luaL_setfuncs(L, functions, 0);
    lua_setglobal(L, name);
}

struct LuaIntegerConstant
{
    const char* name;
    lua_Integer value;
};

void SetIntegerConstants(lua_State* L, const char* module,
                         const LuaIntegerConstant* constants)
{
    lua_newtable(L);
    for (const LuaIntegerConstant* item = constants; item->name; ++item)
    {
        lua_pushinteger(L, item->value);
        lua_setfield(L, -2, item->name);
    }
    lua_setglobal(L, module);
}

void RegisterAPI(lua_State* L)
{
    static const LuaIntegerConstant damageConstants[] = {
        {"Generic", DMG_GENERIC}, {"Crush", DMG_CRUSH}, {"Bullet", DMG_BULLET},
        {"Slash", DMG_SLASH}, {"Burn", DMG_BURN}, {"Freeze", DMG_FREEZE},
        {"Fall", DMG_FALL}, {"Blast", DMG_BLAST}, {"Club", DMG_CLUB},
        {"Shock", DMG_SHOCK}, {"Sonic", DMG_SONIC}, {"EnergyBeam", DMG_ENERGYBEAM},
        {"Drown", DMG_DROWN}, {"Paralyze", DMG_PARALYZE}, {"NerveGas", DMG_NERVEGAS},
        {"Poison", DMG_POISON}, {"Radiation", DMG_RADIATION},
        {"DrownRecover", DMG_DROWNRECOVER}, {"Acid", DMG_ACID},
        {"SlowBurn", DMG_SLOWBURN}, {"SlowFreeze", DMG_SLOWFREEZE},
        {"Mortar", DMG_MORTAR}, {"TimedNonLethal", DMG_TIMED_MOD_NONLETHAL},
        {"TimedIgnoreArmor", DMG_TIMED_MOD_IGNORE_ARMOR},
        {"HealGeneric", HEAL_GENERIC}, {"HealCharge", HEAL_CHARGE},
        {"HealAllowOverflow", HEAL_ALLOW_OVERFLOW}, {"HealFromCharger", HEAL_FROM_CHARGER},
        {"GiveArmorGeneric", GIVEARMOR_GENERIC},
        {"GiveArmorAllowOverflow", GIVEARMOR_ALLOW_OVERFLOW},
        {"GibNormal", GIB_NORMAL}, {"GibNever", GIB_NEVER}, {"GibAlways", GIB_ALWAYS},
        {nullptr, 0}
    };
    SetIntegerConstants(L, "Damage", damageConstants);

    static const LuaIntegerConstant useTypeConstants[] = {
        {"Off", USE_OFF}, {"On", USE_ON}, {"Set", USE_SET}, {"Toggle", USE_TOGGLE},
        {nullptr, 0}
    };
    SetIntegerConstants(L, "UseType", useTypeConstants);

    static const LuaIntegerConstant moveTypeConstants[] = {
        {"None", MOVETYPE_NONE}, {"Walk", MOVETYPE_WALK}, {"Step", MOVETYPE_STEP},
        {"Fly", MOVETYPE_FLY}, {"Toss", MOVETYPE_TOSS}, {"Push", MOVETYPE_PUSH},
        {"NoClip", MOVETYPE_NOCLIP}, {"FlyMissile", MOVETYPE_FLYMISSILE},
        {"Bounce", MOVETYPE_BOUNCE}, {"BounceMissile", MOVETYPE_BOUNCEMISSILE},
        {"Follow", MOVETYPE_FOLLOW}, {"PushStep", MOVETYPE_PUSHSTEP},
        {"Compound", MOVETYPE_COMPOUND}, {nullptr, 0}
    };
    SetIntegerConstants(L, "MoveType", moveTypeConstants);

    static const LuaIntegerConstant solidConstants[] = {
        {"Not", SOLID_NOT}, {"Trigger", SOLID_TRIGGER}, {"BBox", SOLID_BBOX},
        {"SlideBox", SOLID_SLIDEBOX}, {"BSP", SOLID_BSP}, {"Custom", SOLID_CUSTOM},
        {nullptr, 0}
    };
    SetIntegerConstants(L, "Solid", solidConstants);

    static const char* definitionFields[DEF_FIELD_COUNT] = {
        "classname", "type", "base", "model", "model_world", "script", "item_effect",
        "ammo_type", "weapon_base", "id", "health", "pickup_health",
        "pickup_armor", "ammo_amount", "mins", "maxs"
    };
    for (int i = 0; i < DEF_FIELD_COUNT; ++i)
    {
        lua_pushstring(L, definitionFields[i]);
        g_definitionFieldRefs[i] = luaL_ref(L, LUA_REGISTRYINDEX);
    }

    RegisterMetatables(L);

    lua_pushcfunction(L, VectorCreate);
    lua_setglobal(L, "Vector");

    static const luaL_Reg entityApi[] = {
        {"Create", EntityCreate}, {"GetByIndex", EntityGetByIndex},
        {"FindByClass", EntityFindByClass}, {"FindAllByClass", EntityFindAllByClass},
        {"FindByTargetname", EntityFindByTargetname}, {"FindAllByTargetname", EntityFindAllByTargetname},
        {"FindInSphere", EntityFindInSphere}, {"RegisterBehavior", RegisterBehavior},
        {"RemoveBehavior", RemoveBehavior},
        {"RegisterDefinition", EntityRegisterDefinition},
        {nullptr, nullptr}
    };
    SetModule(L, "Entity", entityApi);

    lua_getglobal(L, "Entity");
    lua_pushcfunction(L, RegisterBehavior);
    lua_setfield(L, -2, "register_behavior");
    lua_pushvalue(L, -1);
    lua_setglobal(L, "entity");
    lua_pop(L, 1);

    static const luaL_Reg playerApi[] = {
        {"GetByIndex", PlayerGetByIndex}, {"GetAll", PlayerGetAll},
        {"GetName", PlayerGetName}, {"GetHealth", PlayerGetHealth},
        {"SetHealth", PlayerSetHealth}, {"TakeHealth", PlayerTakeHealth}, {"TakeArmor", PlayerTakeArmor},
        {"GetFrags", PlayerGetFrags},
        {"GetDeaths", PlayerGetDeaths}, {"GetTeam", PlayerGetTeam},
        {"GetArmor", PlayerGetArmor}, {"GetMaxArmor", PlayerGetMaxArmor},
        {"SetMaxArmor", PlayerSetMaxArmor},
        {"GetEyePosition", PlayerGetEyePosition}, {"GetViewAngles", PlayerGetViewAngles},
        {"SetViewAngles", PlayerSetViewAngles}, {"GetAimVector", PlayerGetAimVector},
        {"IsAlive", PlayerIsAlive}, {"GetButtons", PlayerGetButtons},
        {"GetButtonsPressed", PlayerGetButtonsPressed}, {"GetButtonsReleased", PlayerGetButtonsReleased},
        {"GetActiveWeapon", PlayerGetActiveWeapon}, {"GetAmmo", PlayerGetAmmo},
        {"SetArmor", PlayerSetArmor}, {"Give", PlayerGive},
        {"GiveAmmo", PlayerGiveAmmo}, {"PrintMessage", PlayerPrintMessage},
        {"PlaySound", PlayerPlaySound}, {nullptr, nullptr}
    };
    SetModule(L, "Player", playerApi);

    static const luaL_Reg itemApi[] = { {"Register", ItemRegister}, {nullptr, nullptr} };
    SetModule(L, "Item", itemApi);
    static const luaL_Reg propApi[] = { {"Register", PropRegister}, {nullptr, nullptr} };
    SetModule(L, "Prop", propApi);

    static const luaL_Reg npcApi[] = {
        {"Register", NPCRegister},
        {"GetEnemy", NPCGetEnemy}, {"SetEnemy", NPCSetEnemy},
        {"GetTarget", NPCGetTarget}, {"SetTarget", NPCSetTarget},
        {"GetMoveGoal", NPCGetMoveGoal}, {"SetMoveGoal", NPCSetMoveGoal},
        {"GetState", NPCGetState}, {"SetState", NPCSetState},
        {"GetActivity", NPCGetActivity}, {"SetActivity", NPCSetActivity},
        {"SetSchedule", NPCSetSchedule}, {nullptr, nullptr}
    };
    SetModule(L, "NPC", npcApi);

    static const luaL_Reg weaponApi[] = {
        {"Register", WeaponRegister}, {"GetId", WeaponGetId}, {"GetClassname", WeaponGetClassname},
        {"GetPlayer", WeaponGetPlayer}, {"GetPrimaryAmmoName", WeaponGetPrimaryAmmoName},
        {"GetSecondaryAmmoName", WeaponGetSecondaryAmmoName}, {"GetMaxClip", WeaponGetMaxClip},
        {"GetWeight", WeaponGetWeight}, {"GetSlot", WeaponGetSlot},
        {"GetClip", WeaponGetClip}, {"SetClip", WeaponSetClip},
        {"SendAnimation", WeaponSendAnimation},
        {"GetTimeWeaponIdle", WeaponGetTimeWeaponIdle}, {"SetTimeWeaponIdle", WeaponSetTimeWeaponIdle},
        {"GetNextPrimaryAttack", WeaponGetNextPrimaryAttack},
        {"SetNextPrimaryAttack", WeaponSetNextPrimaryAttack},
        {"GetNextSecondaryAttack", WeaponGetNextSecondaryAttack},
        {"SetNextSecondaryAttack", WeaponSetNextSecondaryAttack},
        {"FireBullets", WeaponFireBullets}, {nullptr, nullptr}
    };
    SetModule(L, "Weapon", weaponApi);

    static const luaL_Reg traceApi[] = {
        {"Line", TraceLine}, {"Hull", TraceHull}, {nullptr, nullptr}
    };
    SetModule(L, "Trace", traceApi);

    static const luaL_Reg hookApi[] = {
        {"Add", HookAdd}, {"Remove", HookRemove}, {"Run", HookRun}, {nullptr, nullptr}
    };
    SetModule(L, "Hook", hookApi);

    static const luaL_Reg eventApi[] = {
        {"AddListener", EventAddListener}, {"RemoveListener", EventRemoveListener},
        {"Emit", EventEmit}, {nullptr, nullptr}
    };
    SetModule(L, "Event", eventApi);

    static const luaL_Reg timerApi[] = {
        {"Simple", TimerSimple}, {"Create", TimerCreate},
        {"Remove", TimerRemove}, {nullptr, nullptr}
    };
    SetModule(L, "Timer", timerApi);

    static const luaL_Reg configApi[] = {
        {"Get", ConfigGet}, {"GetNumber", ConfigGetNumber},
        {"Set", ConfigSet}, {nullptr, nullptr}
    };
    SetModule(L, "Config", configApi);

    static const luaL_Reg scriptApi[] = {
        {"Load", ScriptLoad}, {nullptr, nullptr}
    };
    SetModule(L, "Script", scriptApi);

    static const luaL_Reg resourceApi[] = {
        {"PrecacheModel", ResourcePrecacheModel},
        {"PrecacheSound", ResourcePrecacheSound}, {nullptr, nullptr}
    };
    SetModule(L, "Resource", resourceApi);

    static const luaL_Reg gameApi[] = {
        {"GetMapName", GameGetMapName}, {"GetTime", GameGetTime},
        {"GetMaxPlayers", GameGetMaxPlayers}, {"IsDedicated", GameIsDedicated},
        {nullptr, nullptr}
    };
    SetModule(L, "Game", gameApi);

    static const luaL_Reg commandApi[] = {
        {"Register", CommandRegister}, {"Remove", CommandRemove}, {nullptr, nullptr}
    };
    SetModule(L, "Command", commandApi);

    static const luaL_Reg physicsApi[] = {
        {"IsAvailable", PhysicsIsAvailable}, {nullptr, nullptr}
    };
    SetModule(L, "Physics", physicsApi);

    lua_newtable(L);
    const char* modules[] = {"Entity", "Player", "Item", "Prop", "NPC", "Weapon", "Trace",
                             "Hook", "Event", "Timer", "Config", "Script", "Resource",
                             "Game", "Command", "Physics", "Damage", "UseType", "MoveType", "Solid", "Vector", nullptr};
    for (int i = 0; modules[i]; ++i)
    {
        lua_getglobal(L, modules[i]);
        lua_setfield(L, -2, modules[i]);
    }
    lua_setglobal(L, "gunmod");

    lua_pushcfunction(L, LuaPrint);
    lua_setglobal(L, "print");

    const char* disabled[] = {"io", "os", "package", "require", "debug", "coroutine", "pcall", "xpcall", "dofile",
                              "loadfile", "load", "collectgarbage", nullptr};
    for (int i = 0; disabled[i]; ++i)
    {
        lua_pushnil(L);
        lua_setglobal(L, disabled[i]);
    }
}

int LuaInitializeState(lua_State* L)
{
    // Open only deterministic gameplay libraries. Keep all setup allocations
    // inside a protected Lua call so an exhausted allocator cannot longjmp
    // across the C++ initialization frame.
    luaL_requiref(L, LUA_GNAME, luaopen_base, 1);
    lua_pop(L, 1);
    luaL_requiref(L, LUA_TABLIBNAME, luaopen_table, 1);
    lua_pop(L, 1);
    luaL_requiref(L, LUA_STRLIBNAME, luaopen_string, 1);
    lua_pop(L, 1);
    luaL_requiref(L, LUA_MATHLIBNAME, luaopen_math, 1);
    lua_pop(L, 1);
    luaL_requiref(L, LUA_UTF8LIBNAME, luaopen_utf8, 1);
    lua_pop(L, 1);
    RegisterAPI(L);
    return 0;
}

void EnsureThinker();

class CGunmodLuaThinker : public CBaseEntity
{
public:
    void Spawn() override
    {
        pev->solid = SOLID_NOT;
        pev->movetype = MOVETYPE_NONE;
        pev->effects |= EF_NODRAW;
        pev->nextthink = gpGlobals->time + 0.05f;
    }

    void Think() override
    {
        GunmodLuaRuntime_Tick();
        pev->nextthink = gpGlobals->time + 0.05f;
    }

    int ObjectCaps() override { return FCAP_DONT_SAVE; }
};

LINK_ENTITY_TO_CLASS(gunmod_lua_thinker, CGunmodLuaThinker);

void EnsureThinker()
{
    if (!g_lua || !gpGlobals) return;
    if (g_thinkerIndex > 0 && g_thinkerIndex < gpGlobals->maxEntities)
    {
        edict_t* current = INDEXENT(g_thinkerIndex);
        if (current && !current->free && current->serialnumber == g_thinkerSerial)
            return;
    }

    CBaseEntity* thinker = CBaseEntity::Create("gunmod_lua_thinker",
                                                Vector(0, 0, 0), Vector(0, 0, 0));
    if (!thinker)
    {
        ALERT(at_console, "[Gunmod Lua] failed to create runtime thinker\n");
        g_thinkerIndex = 0;
        g_thinkerSerial = -1;
        return;
    }
    g_thinkerIndex = thinker->entindex();
    g_thinkerSerial = thinker->edict()->serialnumber;
}

void ClearTimers()
{
    if (g_lua)
    {
        for (std::map<std::string, LuaTimer>::const_iterator it = g_timers.begin(); it != g_timers.end(); ++it)
        {
            luaL_unref(g_lua, LUA_REGISTRYINDEX, it->second.callback);
            luaL_unref(g_lua, LUA_REGISTRYINDEX, it->second.nameRef);
        }
    }
    g_timers.clear();
}

void TickTimers()
{
    if (!g_lua || !gpGlobals || g_timers.empty()) return;
    if (!lua_checkstack(g_lua, 4)) return;
    std::vector<std::string> names;
    for (std::map<std::string, LuaTimer>::const_iterator it = g_timers.begin(); it != g_timers.end(); ++it)
        names.push_back(it->first);

    for (std::vector<std::string>::const_iterator name = names.begin(); name != names.end(); ++name)
    {
        std::map<std::string, LuaTimer>::iterator it = g_timers.find(*name);
        if (it == g_timers.end() || gpGlobals->time < it->second.nextTime)
            continue;

        const int callback = it->second.callback;
        const unsigned int generation = it->second.generation;
        const std::string timerName = it->second.name;
        lua_rawgeti(g_lua, LUA_REGISTRYINDEX, callback);
        lua_rawgeti(g_lua, LUA_REGISTRYINDEX, it->second.nameRef);
        if (ProtectedCall(g_lua, 1, 0) != LUA_OK)
        {
            ALERT(at_console, "[Gunmod Lua] timer '%s': %s\n",
                  timerName.c_str(), lua_tostring(g_lua, -1));
            lua_pop(g_lua, 1);
            it = g_timers.find(*name);
            if (it != g_timers.end() && it->second.generation == generation)
            {
                luaL_unref(g_lua, LUA_REGISTRYINDEX, it->second.callback);
                luaL_unref(g_lua, LUA_REGISTRYINDEX, it->second.nameRef);
                g_timers.erase(it);
            }
            continue;
        }

        it = g_timers.find(*name);
        if (it == g_timers.end() || it->second.generation != generation) continue;
        if (it->second.remaining > 0)
        {
            --it->second.remaining;
            if (it->second.remaining == 0)
            {
                luaL_unref(g_lua, LUA_REGISTRYINDEX, it->second.callback);
                luaL_unref(g_lua, LUA_REGISTRYINDEX, it->second.nameRef);
                g_timers.erase(it);
                continue;
            }
        }
        it->second.nextTime = gpGlobals->time + it->second.interval;
    }
}

} // namespace

extern "C" int GunmodLuaRuntime_Initialize(void)
{
    if (g_lua)
    {
        EnsureThinker();
        return 1;
    }
    if (g_initializing) return 0;
    g_initializing = true;

    g_luaMemory.used = 0;
    g_lua = lua_newstate(LuaAllocator, &g_luaMemory);
    if (!g_lua)
    {
        ALERT(at_console, "[Gunmod Lua] failed to allocate Lua state\n");
        g_initializing = false;
        return 0;
    }

    lua_pushcfunction(g_lua, LuaInitializeState);
    if (ProtectedCall(g_lua, 0, 0) != LUA_OK)
    {
        ALERT(at_console, "[Gunmod Lua] API initialization failed: %s\n", lua_tostring(g_lua, -1));
        lua_pop(g_lua, 1);
        lua_close(g_lua);
        g_lua = nullptr;
        for (int i = 0; i < DEF_FIELD_COUNT; ++i) g_definitionFieldRefs[i] = 0;
        g_initializing = false;
        return 0;
    }
    EnsureThinker();

    ALERT(at_console, "[Gunmod Lua] Lua 5.4 runtime initialized (server only)\n");
    g_initializing = false;
    return 1;
}

extern "C" void GunmodLuaRuntime_Shutdown(void)
{
    if (g_lua)
        lua_close(g_lua);
    g_lua = nullptr;
    g_behaviors.clear();
    g_behaviorHasThink.clear();
    for (int i = 0; i < DEF_FIELD_COUNT; ++i) g_definitionFieldRefs[i] = 0;
    g_hooks.clear();
    g_timers.clear();
    g_commands.clear();
    g_loadedScripts.clear();
    g_loadingScripts.clear();
    g_currentMapName.clear();
    g_dispatchingMapEnd = false;
    g_hookBudgetStack.clear();
    g_nextHookGeneration = 0;
    g_nextTimerGeneration = 0;
    g_instructionBudget = 0;
    g_thinkerIndex = 0;
    g_thinkerSerial = -1;
}

extern "C" int GunmodLuaRuntime_LoadScript(const char* relativePath)
{
    if (!g_lua && !GunmodLuaRuntime_Initialize())
        return 0;
    if (!relativePath || !relativePath[0] || std::strlen(relativePath) > 255)
        return 0;

    std::string path(relativePath);
    if (path.find("..") != std::string::npos ||
        path.find(':') != std::string::npos ||
        path.find('\\') != std::string::npos ||
        path.find("//") != std::string::npos ||
        path[0] == '/')
    {
        ALERT(at_console, "[Gunmod Lua] rejected unsafe script path '%s'\n", relativePath);
        return 0;
    }
    if (path.compare(0, 15, "scripts/gunmod/") != 0)
        path = std::string("scripts/gunmod/") + path;
    if (path.size() > 255)
        return 0;
    for (size_t i = 0; i < path.size(); ++i)
    {
        const unsigned char c = static_cast<unsigned char>(path[i]);
        if (!(std::isalnum(c) || c == '_' || c == '-' || c == '.' || c == '/'))
        {
            ALERT(at_console, "[Gunmod Lua] rejected invalid script path '%s'\n", path.c_str());
            return 0;
        }
    }
    if (path.size() <= 19 || path.compare(path.size() - 4, 4, ".lua") != 0)
    {
        ALERT(at_console, "[Gunmod Lua] only .lua scripts may be loaded: '%s'\n", path.c_str());
        return 0;
    }

    if (g_loadedScripts.find(path) != g_loadedScripts.end())
        return 1;
    if (g_loadingScripts.find(path) != g_loadingScripts.end())
    {
        ALERT(at_console, "[Gunmod Lua] recursive script load rejected: %s\n", path.c_str());
        return 0;
    }
    if (g_loadedScripts.size() + g_loadingScripts.size() >= 512)
    {
        ALERT(at_console, "[Gunmod Lua] script registry reached its 512-file limit\n");
        return 0;
    }
    g_loadingScripts.insert(path);

    int length = 0;
    byte* raw = LOAD_FILE_FOR_ME(const_cast<char*>(path.c_str()), &length);
    if (!raw || length <= 0)
    {
        if (raw) FREE_FILE(raw);
        g_loadingScripts.erase(path);
        ALERT(at_console, "[Gunmod Lua] script not found: %s\n", path.c_str());
        return 0;
    }

    if (length > 1024 * 1024)
    {
        FREE_FILE(raw);
        g_loadingScripts.erase(path);
        ALERT(at_console, "[Gunmod Lua] script exceeds the 1 MiB source limit: %s\n", path.c_str());
        return 0;
    }

    const std::string source(reinterpret_cast<const char*>(raw), static_cast<size_t>(length));
    FREE_FILE(raw);

    if (luaL_loadbufferx(g_lua, source.c_str(), source.size(), path.c_str(), "t") != LUA_OK)
    {
        ALERT(at_console, "[Gunmod Lua] compile error in %s: %s\n",
              path.c_str(), lua_tostring(g_lua, -1));
        lua_pop(g_lua, 1);
        g_loadingScripts.erase(path);
        return 0;
    }
    if (ProtectedCall(g_lua, 0, 0) != LUA_OK)
    {
        ALERT(at_console, "[Gunmod Lua] runtime error in %s: %s\n",
              path.c_str(), lua_tostring(g_lua, -1));
        lua_pop(g_lua, 1);
        g_loadingScripts.erase(path);
        return 0;
    }

    g_loadingScripts.erase(path);
    g_loadedScripts.insert(path);
    ALERT(at_console, "[Gunmod Lua] loaded %s\n", path.c_str());
    return 1;
}

extern "C" int GunmodLuaRuntime_HasEntityCallback(const char* classname, const char* callback)
{
    if (!g_lua || !classname || !callback || std::strcmp(callback, "think") != 0)
        return 0;
    std::map<std::string, bool>::const_iterator found = g_behaviorHasThink.find(classname);
    return found != g_behaviorHasThink.end() && found->second ? 1 : 0;
}

namespace
{
void PushEntityHandleParts(lua_State* L, edict_t* entity)
{
    if (entity && !entity->free)
    {
        lua_pushinteger(L, ENTINDEX(entity));
        lua_pushinteger(L, entity->serialnumber);
    }
    else
    {
        lua_pushinteger(L, 0);
        lua_pushinteger(L, -1);
    }
}

int LuaDispatchEntity(lua_State* L)
{
    const int behaviorRef = static_cast<int>(lua_tointeger(L, 1));
    const char* callback = static_cast<const char*>(lua_touserdata(L, 2));
    LuaEntityRef selfRef;
    selfRef.index = static_cast<int>(lua_tointeger(L, 3));
    selfRef.serial = static_cast<int>(lua_tointeger(L, 4));
    LuaEntityRef otherRef;
    otherRef.index = static_cast<int>(lua_tointeger(L, 5));
    otherRef.serial = static_cast<int>(lua_tointeger(L, 6));

    lua_rawgeti(L, LUA_REGISTRYINDEX, behaviorRef);
    lua_getfield(L, -1, callback ? callback : "");
    lua_remove(L, -2);
    if (!lua_isfunction(L, -1))
    {
        lua_pop(L, 1);
        lua_pushboolean(L, 0);
        return 1;
    }

    PushEntity(L, ResolveEntityRef(&selfRef));
    PushEntity(L, ResolveEntityRef(&otherRef));
    lua_pushnumber(L, lua_tonumber(L, 7));
    lua_pushinteger(L, lua_tointeger(L, 8));
    lua_call(L, 4, 1);
    const bool handled = !(lua_isboolean(L, -1) && !lua_toboolean(L, -1));
    lua_pop(L, 1);
    lua_pushboolean(L, handled ? 1 : 0);
    return 1;
}

int LuaDispatchHook(lua_State* L)
{
    const int callbackRef = static_cast<int>(lua_tointeger(L, 1));
    LuaEntityRef selfRef;
    selfRef.index = static_cast<int>(lua_tointeger(L, 2));
    selfRef.serial = static_cast<int>(lua_tointeger(L, 3));
    LuaEntityRef otherRef;
    otherRef.index = static_cast<int>(lua_tointeger(L, 4));
    otherRef.serial = static_cast<int>(lua_tointeger(L, 5));

    lua_rawgeti(L, LUA_REGISTRYINDEX, callbackRef);
    PushEntity(L, ResolveEntityRef(&selfRef));
    PushEntity(L, ResolveEntityRef(&otherRef));
    lua_pushnumber(L, lua_tonumber(L, 6));
    lua_call(L, 3, 0);
    return 0;
}
} // namespace

extern "C" int GunmodLuaRuntime_CallEntity(const char* classname, const char* callback,
                                           edict_t* self, edict_t* other,
                                           float value, int mode)
{
    if (!g_lua || !classname || !callback) return 0;
    std::map<std::string, int>::const_iterator found = g_behaviors.find(classname);
    if (found == g_behaviors.end()) return 0;
    if (!lua_checkstack(g_lua, 12)) return 0;

    lua_pushcfunction(g_lua, LuaDispatchEntity);
    lua_pushinteger(g_lua, found->second);
    lua_pushlightuserdata(g_lua, const_cast<char*>(callback));
    PushEntityHandleParts(g_lua, self);
    PushEntityHandleParts(g_lua, other);
    lua_pushnumber(g_lua, value);
    lua_pushinteger(g_lua, mode);

    if (ProtectedCall(g_lua, 8, 1) != LUA_OK)
    {
        ALERT(at_console, "[Gunmod Lua] %s.%s: %s\n",
              classname, callback, lua_tostring(g_lua, -1));
        lua_pop(g_lua, 1);
        return 0;
    }
    const bool handled = lua_toboolean(g_lua, -1) != 0;
    lua_pop(g_lua, 1);
    return handled ? 1 : 0;
}

extern "C" void GunmodLuaRuntime_EmitHook(const char* name, edict_t* self,
                                          edict_t* other, float value)
{
    if (!g_lua || !name) return;
    std::map<std::string, std::vector<LuaHook> >::const_iterator found = g_hooks.find(name);
    if (found == g_hooks.end()) return;
    if (!lua_checkstack(g_lua, 12)) return;

    const std::vector<LuaHook> callbacks = found->second;
    for (std::vector<LuaHook>::const_iterator it = callbacks.begin(); it != callbacks.end(); ++it)
    {
        if (!IsHookReferenceActive(name, it->id, it->generation)) continue;
        lua_pushcfunction(g_lua, LuaDispatchHook);
        lua_pushinteger(g_lua, it->callback);
        PushEntityHandleParts(g_lua, self);
        PushEntityHandleParts(g_lua, other);
        lua_pushnumber(g_lua, value);
        if (ProtectedCall(g_lua, 6, 0) != LUA_OK)
        {
            ALERT(at_console, "[Gunmod Lua] hook %s: %s\n", name, lua_tostring(g_lua, -1));
            lua_pop(g_lua, 1);
        }
    }
}

extern "C" void GunmodLuaRuntime_OnMapPrecache(void)
{
    if (!g_lua) return;
    if (!g_currentMapName.empty())
    {
        g_dispatchingMapEnd = true;
        GunmodLuaRuntime_EmitHook("OnMapEnd", nullptr, nullptr, 0.0f);
        g_dispatchingMapEnd = false;
    }
    ClearTimers();
    g_currentMapName.clear();
    GunmodLuaRuntime_EmitHook("OnMapPrecache", nullptr, nullptr, 0.0f);
}

extern "C" void GunmodLuaRuntime_Tick(void)
{
    if (!g_lua) return;
    if (gpGlobals)
    {
        const char* current = STRING(gpGlobals->mapname);
        const std::string mapName = current ? current : "";
        if (!mapName.empty() && mapName != g_currentMapName)
        {
            if (!g_currentMapName.empty())
            {
                g_dispatchingMapEnd = true;
                GunmodLuaRuntime_EmitHook("OnMapEnd", nullptr, nullptr, 0.0f);
                g_dispatchingMapEnd = false;
            }
            ClearTimers();
            g_currentMapName = mapName;
            GunmodLuaRuntime_EmitHook("OnMapStart", nullptr, nullptr, 0.0f);
        }
    }
    TickTimers();
}
