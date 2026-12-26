#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "gunmod_entity_registry.h"

#include <cstring>

class CGunmodScriptEntity : public CBaseEntity
{
public:
    void Spawn() override
    {
        const GunmodEntityDefinition* definition =
            GunmodEntityRegistry::Find(m_szDefinition);
        if (!definition) {
            ALERT(at_console, "Gunmod entity: no definition for '%s'\n", m_szDefinition);
            UTIL_Remove(this);
            return;
        }

        if (definition->type != "prop" && definition->type != "entity") {
            ALERT(at_console, "Gunmod entity: type '%s' is not implemented yet\n", definition->type.c_str());
            UTIL_Remove(this);
            return;
        }

        pev->iuser4 = definition->id;
        if (!definition->model.empty()) {
            PRECACHE_MODEL((char*)definition->model.c_str());
            SET_MODEL(edict(), definition->model.c_str());
        }

        // First implementation deliberately supports data-driven physical
        // entities only. Weapon/item/NPC behavior is added by later adapters.
        pev->solid = SOLID_BBOX;
        pev->movetype = MOVETYPE_TOSS;
        if (definition->hasHealth) {
            pev->health = definition->health;
            pev->takedamage = definition->health > 0.0f ? DAMAGE_YES : DAMAGE_NO;
        }
        if (pev->modelindex > 0)
            UTIL_SetSize(pev, pev->mins, pev->maxs);
    }

    int ObjectCaps() override
    {
        // Generic scripted entities do not cross map transitions until their
        // definition key and runtime state have explicit save/restore support.
        return CBaseEntity::ObjectCaps() & ~FCAP_ACROSS_TRANSITION;
    }

    void KeyValue(KeyValueData* pkvd) override
    {
        if (!pkvd || !pkvd->szKeyName || !pkvd->szValue)
            return;
        if (!std::strcmp(pkvd->szKeyName, "gm_classname")) {
            std::strncpy(m_szDefinition, pkvd->szValue, sizeof(m_szDefinition) - 1);
            m_szDefinition[sizeof(m_szDefinition) - 1] = '\0';
            pkvd->fHandled = TRUE;
            return;
        }
        CBaseEntity::KeyValue(pkvd);
    }

private:
    char m_szDefinition[64] = {};
};

LINK_ENTITY_TO_CLASS(gunmod_script_entity, CGunmodScriptEntity);
