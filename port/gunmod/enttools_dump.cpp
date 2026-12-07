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
#include <cstdarg>

namespace
{
cvar_t mp_enttools_enable = {"mp_enttools_enable", "0", FCVAR_SERVER};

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
    case FIELD_FUNCTION: return sizeof(void*) * 2;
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

CBaseEntity* FindDumpEntity(const char* selector)
{
    if (!selector || !*selector)
        return nullptr;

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
        return CSave::WriteEntVars(name, vars);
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
            case FIELD_CHARACTER:
                for (int j = 0; j < size; ++j)
                    DumpPrint(m_client, "%s%d", j ? ", " : "", static_cast<unsigned char*>(value)[j]);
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

void GunmodEntTools_RegisterCVars()
{
    CVAR_REGISTER(&mp_enttools_enable);
}

bool GunmodEntTools_ClientCommand(edict_t* player)
{
    if (CMD_ARGC() == 0 || stricmp(CMD_ARGV(0), "ent_dump") != 0)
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

    CBaseEntity* entity = FindDumpEntity(CMD_ARGV(1));
    if (!entity)
    {
        DumpPrint(player, "ent_dump: entity '%s' not found\n", CMD_ARGV(1));
        return true;
    }

    const bool includeEmpty = CMD_ARGC() > 2 && atoi(CMD_ARGV(2)) != 0;
    const bool includeEntvars = CMD_ARGC() > 3 && atoi(CMD_ARGV(3)) != 0;
    DumpPrint(player, "Dumping entity %d (%s)\n", ENTINDEX(entity->edict()), STRING(entity->pev->classname));
    CGunmodEntityDumper dumper(player, includeEmpty, includeEntvars);
    if (!entity->Save(dumper))
        DumpPrint(player, "ent_dump: entity save descriptor traversal failed\n");
    return true;
}
