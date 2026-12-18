#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "coop_checkpoint_state.h"

namespace
{
constexpr int MAX_GUNMOD_COOP_CHECKPOINTS = 5;
constexpr int MAX_GUNMOD_COOP_DISPLAY_NAME = 32;

class CGunmodCoopCheckpointState : public CPointEntity
{
public:
    void Spawn() override
    {
        pev->solid = SOLID_NOT;
        pev->movetype = MOVETYPE_NONE;
        pev->effects |= EF_NODRAW;
    }

    int ObjectCaps() override
    {
        return CBaseEntity::ObjectCaps() | FCAP_ACROSS_TRANSITION;
    }

    static TYPEDESCRIPTION m_SaveData[];
    int Save(CSave& save) override;
    int Restore(CRestore& restore) override;

    char m_szMapName[32] = {};
    int m_iCount = 0;
    char m_szDisplayNames[MAX_GUNMOD_COOP_CHECKPOINTS * MAX_GUNMOD_COOP_DISPLAY_NAME] = {};
    Vector m_vecOrigins[MAX_GUNMOD_COOP_CHECKPOINTS] = {};
    Vector m_vecAngles[MAX_GUNMOD_COOP_CHECKPOINTS] = {};
    Vector m_vecViewAngles[MAX_GUNMOD_COOP_CHECKPOINTS] = {};
    Vector m_vecVelocities[MAX_GUNMOD_COOP_CHECKPOINTS] = {};
};

TYPEDESCRIPTION CGunmodCoopCheckpointState::m_SaveData[] =
{
    DEFINE_ARRAY(CGunmodCoopCheckpointState, m_szMapName, FIELD_CHARACTER, 32),
    DEFINE_FIELD(CGunmodCoopCheckpointState, m_iCount, FIELD_INTEGER),
    DEFINE_ARRAY(CGunmodCoopCheckpointState, m_szDisplayNames, FIELD_CHARACTER, MAX_GUNMOD_COOP_CHECKPOINTS * MAX_GUNMOD_COOP_DISPLAY_NAME),
    DEFINE_ARRAY(CGunmodCoopCheckpointState, m_vecOrigins, FIELD_VECTOR, MAX_GUNMOD_COOP_CHECKPOINTS),
    DEFINE_ARRAY(CGunmodCoopCheckpointState, m_vecAngles, FIELD_VECTOR, MAX_GUNMOD_COOP_CHECKPOINTS),
    DEFINE_ARRAY(CGunmodCoopCheckpointState, m_vecViewAngles, FIELD_VECTOR, MAX_GUNMOD_COOP_CHECKPOINTS),
    DEFINE_ARRAY(CGunmodCoopCheckpointState, m_vecVelocities, FIELD_VECTOR, MAX_GUNMOD_COOP_CHECKPOINTS),
};

IMPLEMENT_SAVERESTORE(CGunmodCoopCheckpointState, CPointEntity)
LINK_ENTITY_TO_CLASS(gunmod_coop_checkpoint_state, CGunmodCoopCheckpointState)

CGunmodCoopCheckpointState* FindState(const char* mapName, bool create)
{
    if (!mapName || !mapName[0])
        return nullptr;

    CBaseEntity* entity = nullptr;
    while ((entity = UTIL_FindEntityByClassname(entity, "gunmod_coop_checkpoint_state")) != nullptr)
    {
        auto* state = static_cast<CGunmodCoopCheckpointState*>(entity);
        if (strcmp(state->m_szMapName, mapName) == 0)
            return state;
    }

    if (!create)
        return nullptr;

    entity = CBaseEntity::Create(
        "gunmod_coop_checkpoint_state",
        Vector(0.0f, 0.0f, 0.0f),
        Vector(0.0f, 0.0f, 0.0f));
    if (!entity)
        return nullptr;

    auto* state = static_cast<CGunmodCoopCheckpointState*>(entity);
    strncpy(state->m_szMapName, mapName, sizeof(state->m_szMapName) - 1);
    return state;
}
}

void GunmodCoopCheckpoint_PrepareTransition(const Vector& transitionOrigin)
{
    CBaseEntity* entity = nullptr;
    while ((entity = UTIL_FindEntityByClassname(entity, "gunmod_coop_checkpoint_state")) != nullptr)
        UTIL_SetOrigin(entity->pev, transitionOrigin);
}

int GunmodCoopCheckpoint_Count(const char* mapName)
{
    CGunmodCoopCheckpointState* state = FindState(mapName, false);
    if (!state)
        return 0;
    int count = state->m_iCount;
    if (count < 0) count = 0;
    if (count > MAX_GUNMOD_COOP_CHECKPOINTS) count = MAX_GUNMOD_COOP_CHECKPOINTS;
    return count;
}

bool GunmodCoopCheckpoint_Read(const char* mapName, int index, GunmodCoopCheckpointData& out)
{
    CGunmodCoopCheckpointState* state = FindState(mapName, false);
    if (!state || index < 0)
        return false;
    int count = state->m_iCount;
    if (count < 0) count = 0;
    if (count > MAX_GUNMOD_COOP_CHECKPOINTS) count = MAX_GUNMOD_COOP_CHECKPOINTS;
    if (index >= count)
        return false;

    memset(&out, 0, sizeof(out));
    strncpy(out.displayName, state->m_szDisplayNames + index * MAX_GUNMOD_COOP_DISPLAY_NAME, sizeof(out.displayName) - 1);
    out.origin = state->m_vecOrigins[index];
    out.angles = state->m_vecAngles[index];
    out.viewAngles = state->m_vecViewAngles[index];
    out.velocity = state->m_vecVelocities[index];
    return true;
}

bool GunmodCoopCheckpoint_Push(const char* mapName, const GunmodCoopCheckpointData& checkpoint)
{
    CGunmodCoopCheckpointState* state = FindState(mapName, true);
    if (!state)
        return false;

    int count = state->m_iCount;
    if (count < 0) count = 0;
    if (count > MAX_GUNMOD_COOP_CHECKPOINTS) count = MAX_GUNMOD_COOP_CHECKPOINTS;
    state->m_iCount = count;
    const int last = (count < MAX_GUNMOD_COOP_CHECKPOINTS)
        ? count
        : MAX_GUNMOD_COOP_CHECKPOINTS - 1;

    for (int i = last; i > 0; --i)
    {
        memcpy(state->m_szDisplayNames + i * MAX_GUNMOD_COOP_DISPLAY_NAME,
               state->m_szDisplayNames + (i - 1) * MAX_GUNMOD_COOP_DISPLAY_NAME,
               MAX_GUNMOD_COOP_DISPLAY_NAME);
        state->m_vecOrigins[i] = state->m_vecOrigins[i - 1];
        state->m_vecAngles[i] = state->m_vecAngles[i - 1];
        state->m_vecViewAngles[i] = state->m_vecViewAngles[i - 1];
        state->m_vecVelocities[i] = state->m_vecVelocities[i - 1];
    }

    memset(state->m_szDisplayNames, 0, MAX_GUNMOD_COOP_DISPLAY_NAME);
    strncpy(state->m_szDisplayNames, checkpoint.displayName, MAX_GUNMOD_COOP_DISPLAY_NAME - 1);
    state->m_vecOrigins[0] = checkpoint.origin;
    state->m_vecAngles[0] = checkpoint.angles;
    state->m_vecViewAngles[0] = checkpoint.viewAngles;
    state->m_vecVelocities[0] = checkpoint.velocity;
    if (state->m_iCount < MAX_GUNMOD_COOP_CHECKPOINTS)
        ++state->m_iCount;
    return true;
}
