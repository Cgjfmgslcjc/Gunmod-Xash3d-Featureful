#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "items.h"
#include "player.h"
#include "weapons.h"
#include "gunmod_entity_registry.h"
#include "gunmod_lua_runtime.h"

#include <cstring>

class CGunmodScriptEntity : public CBaseEntity
{
public:
    static TYPEDESCRIPTION m_SaveData[];
    int Save(CSave& save) override;
    int Restore(CRestore& restore) override;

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

        // Physical props and generic entities use this adapter. Items, NPCs
        // and configurable weapons are dispatched to their own adapters below.
        pev->solid = SOLID_BBOX;
        pev->movetype = MOVETYPE_TOSS;
        if (definition->hasHealth) {
            pev->health = definition->health;
            pev->takedamage = definition->health > 0.0f ? DAMAGE_YES : DAMAGE_NO;
        }
        // Studio models do not reliably provide collision bounds through
        // SET_MODEL. Use explicit configured bounds, or a safe prop default.
        Vector mins(-16.0f, -16.0f, 0.0f);
        Vector maxs(16.0f, 16.0f, 32.0f);
        if (definition->hasMins && definition->hasMaxs) {
            mins = Vector(definition->mins[0], definition->mins[1], definition->mins[2]);
            maxs = Vector(definition->maxs[0], definition->maxs[1], definition->maxs[2]);
        }
        UTIL_SetSize(pev, mins, maxs);
        if (GunmodLuaRuntime_HasEntityCallback(m_szDefinition, "think"))
            pev->nextthink = gpGlobals->time + 0.05f;
        GunmodLuaRuntime_CallEntity(m_szDefinition, "spawn", edict(), nullptr, 0.0f, 0);
        GunmodLuaRuntime_EmitHook("OnEntitySpawn", edict(), nullptr, 0.0f);
    }

    TakeDamageResult TakeDamage(entvars_t* inflictor, entvars_t* attacker,
                                  const DamageInfo& damageInfo) override
    {
        GunmodLuaRuntime_EmitHook("OnEntityTakeDamage", edict(),
                                  attacker ? ENT(attacker) : nullptr, damageInfo.damage);
        if (GunmodLuaRuntime_CallEntity(m_szDefinition, "take_damage", edict(),
                                        attacker ? ENT(attacker) : nullptr,
                                        damageInfo.damage, damageInfo.type))
            return TakeDamageResult();
        return CBaseEntity::TakeDamage(inflictor, attacker, damageInfo);
    }

    KilledResult Killed(entvars_t* inflictor, entvars_t* attacker, int gib) override
    {
        GunmodLuaRuntime_CallEntity(m_szDefinition, "killed", edict(), attacker ? ENT(attacker) : nullptr, 0.0f, gib);
        GunmodLuaRuntime_EmitHook("OnEntityKilled", edict(), attacker ? ENT(attacker) : nullptr, 0.0f);
        return CBaseEntity::Killed(inflictor, attacker, gib);
    }

    void Think() override
    {
        if (GunmodLuaRuntime_HasEntityCallback(m_szDefinition, "think"))
        {
            const float dueTime = pev->nextthink;
            GunmodLuaRuntime_CallEntity(m_szDefinition, "think", edict(), nullptr, 0.0f, 0);
            GunmodLuaRuntime_EmitHook("OnEntityThink", edict(), nullptr, 0.0f);
            if (pev->nextthink == dueTime)
                pev->nextthink = gpGlobals->time + 0.05f;
        }
    }

    void Touch(CBaseEntity* other) override
    {
        if (!GunmodLuaRuntime_CallEntity(m_szDefinition, "touch",
                                         edict(), other ? other->edict() : nullptr, 0.0f, 0))
            CBaseEntity::Touch(other);
        GunmodLuaRuntime_EmitHook("OnEntityTouch", edict(),
                                  other ? other->edict() : nullptr, 0.0f);
    }

    void Use(CBaseEntity* activator, CBaseEntity* caller, USE_TYPE useType, float value) override
    {
        if (!GunmodLuaRuntime_CallEntity(m_szDefinition, "use",
                                         edict(), activator ? activator->edict() : nullptr,
                                         value, static_cast<int>(useType)))
            CBaseEntity::Use(activator, caller, useType, value);
        GunmodLuaRuntime_EmitHook("OnEntityUse", edict(),
                                  activator ? activator->edict() : nullptr, value);
    }

    void UpdateOnRemove() override
    {
        GunmodLuaRuntime_CallEntity(m_szDefinition, "remove", edict(), nullptr, 0.0f, 0);
        GunmodLuaRuntime_EmitHook("OnEntityRemoved", edict(), nullptr, 0.0f);
        CBaseEntity::UpdateOnRemove();
    }

    bool SetDefinitionName(const char* classname)
    {
        if (!classname || !classname[0] || std::strlen(classname) >= sizeof(m_szDefinition))
            return false;
        std::strcpy(m_szDefinition, classname);
        return true;
    }

    int ObjectCaps() override
    {
        // Savegames preserve the definition key, but map transitions remain
        // disabled until the dynamic registry/state is transition-safe.
        return CBaseEntity::ObjectCaps() & ~FCAP_ACROSS_TRANSITION;
    }

    void KeyValue(KeyValueData* pkvd) override
    {
        if (!pkvd || !pkvd->szKeyName || !pkvd->szValue)
            return;
        if (!std::strcmp(pkvd->szKeyName, "gm_classname")) {
            std::strncpy(m_szDefinition, pkvd->szValue, sizeof(m_szDefinition) - 1);
            m_szDefinition[sizeof(m_szDefinition) - 1] = '\0';
            pkvd->fHandled = 1;
            return;
        }
        CBaseEntity::KeyValue(pkvd);
    }

public:
    char m_szDefinition[64] = {};
};


TYPEDESCRIPTION CGunmodScriptEntity::m_SaveData[] =
{
    DEFINE_ARRAY(CGunmodScriptEntity, m_szDefinition, FIELD_CHARACTER, 64),
};
IMPLEMENT_SAVERESTORE(CGunmodScriptEntity, CBaseEntity)

class CGunmodDynamicItem : public CItem
{
public:
    static TYPEDESCRIPTION m_SaveData[];
    int Save(CSave& save) override;
    int Restore(CRestore& restore) override;

    void Precache() override
    {
        const GunmodEntityDefinition* definition = GunmodEntityRegistry::Find(m_szDefinition);
        if (definition && !definition->model.empty())
            PRECACHE_MODEL((char*)definition->model.c_str());
    }

    void Spawn() override
    {
        const GunmodEntityDefinition* definition = GunmodEntityRegistry::Find(m_szDefinition);
        if (!definition || definition->type != "item" ||
            definition->model.empty() ||
            (definition->itemEffect == "ammo" && !CBasePlayerWeapon::GetAmmoType(definition->ammoType.c_str())) ||
            (definition->itemEffect == "health" && (!definition->hasPickupHealth || definition->pickupHealth <= 0.0f)) ||
            (definition->itemEffect == "armor" && (!definition->hasPickupArmor || definition->pickupArmor <= 0.0f)) ||
            (definition->itemEffect == "ammo" && (definition->ammoType.empty() || !definition->hasPickupAmmoAmount || definition->pickupAmmoAmount <= 0)) ||
            (definition->itemEffect != "health" && definition->itemEffect != "armor" && definition->itemEffect != "ammo")) {
            ALERT(at_console, "Gunmod item: invalid pickup definition '%s'\n", m_szDefinition);
            UTIL_Remove(this);
            return;
        }

        pev->iuser4 = definition->id;
        Precache();
        SET_MODEL(edict(), definition->model.c_str());
        CItem::Spawn();
        GunmodLuaRuntime_CallEntity(m_szDefinition, "spawn", edict(), nullptr, 0.0f, 0);
        GunmodLuaRuntime_EmitHook("OnEntitySpawn", edict(), nullptr, 0.0f);
    }

    bool MyTouch(CBasePlayer* player) override
    {
        const GunmodEntityDefinition* definition = GunmodEntityRegistry::Find(m_szDefinition);
        if (!player || !definition)
            return false;

        bool pickedUp = false;
        if (definition->itemEffect == "health" && definition->hasPickupHealth) {
            pickedUp = player->TakeHealth(this, definition->pickupHealth, DMG_GENERIC) > 0;
        } else if (definition->itemEffect == "armor" && definition->hasPickupArmor) {
            pickedUp = player->TakeArmor(this, definition->pickupArmor, 0) > 0;
        } else if (definition->itemEffect == "ammo" &&
                   definition->hasPickupAmmoAmount && !definition->ammoType.empty()) {
            const AmmoType* ammoType = CBasePlayerWeapon::GetAmmoType(definition->ammoType.c_str());
            if (ammoType) {
                const int before = player->AmmoInventory(ammoType->id);
                player->GiveAmmo(definition->pickupAmmoAmount, definition->ammoType.c_str());
                pickedUp = player->AmmoInventory(ammoType->id) > before;
            }
        }

        if (!pickedUp)
            return false;
        GunmodLuaRuntime_CallEntity(m_szDefinition, "pickup", edict(), player->edict(), 0.0f, 0);
        GunmodLuaRuntime_EmitHook("OnPlayerPickup", player->edict(), edict(), 0.0f);
        NotifyPickup(player, pev->classname);
        return true;
    }

    void UpdateOnRemove() override
    {
        GunmodLuaRuntime_CallEntity(m_szDefinition, "remove", edict(), nullptr, 0.0f, 0);
        GunmodLuaRuntime_EmitHook("OnEntityRemoved", edict(), nullptr, 0.0f);
        CItem::UpdateOnRemove();
    }

    Vector DefaultMinHullSize() override
    {
        const GunmodEntityDefinition* definition = GunmodEntityRegistry::Find(m_szDefinition);
        if (definition && definition->hasMins)
            return Vector(definition->mins[0], definition->mins[1], definition->mins[2]);
        return CPickup::DefaultMinHullSize();
    }

    Vector DefaultMaxHullSize() override
    {
        const GunmodEntityDefinition* definition = GunmodEntityRegistry::Find(m_szDefinition);
        if (definition && definition->hasMaxs)
            return Vector(definition->maxs[0], definition->maxs[1], definition->maxs[2]);
        return CPickup::DefaultMaxHullSize();
    }

    bool SetDefinitionName(const char* classname)
    {
        if (!classname || !classname[0] || std::strlen(classname) >= sizeof(m_szDefinition))
            return false;
        std::strcpy(m_szDefinition, classname);
        return true;
    }

    int ObjectCaps() override
    {
        return CItem::ObjectCaps() & ~FCAP_ACROSS_TRANSITION;
    }

public:
    char m_szDefinition[64] = {};
};

TYPEDESCRIPTION CGunmodDynamicItem::m_SaveData[] =
{
    DEFINE_ARRAY(CGunmodDynamicItem, m_szDefinition, FIELD_CHARACTER, 64),
};
IMPLEMENT_SAVERESTORE(CGunmodDynamicItem, CItem)

class CGunmodDynamicNPC : public CBaseMonster
{
public:
    static TYPEDESCRIPTION m_SaveData[];
    int Save(CSave& save) override;
    int Restore(CRestore& restore) override;

    void Precache() override
    {
        const GunmodEntityDefinition* definition = GunmodEntityRegistry::Find(m_szDefinition);
        if (definition && !definition->model.empty())
            PRECACHE_MODEL((char*)definition->model.c_str());
    }

    void Spawn() override
    {
        const GunmodEntityDefinition* definition = GunmodEntityRegistry::Find(m_szDefinition);
        if (!definition || definition->type != "npc" || definition->model.empty()) {
            ALERT(at_console, "Gunmod NPC: invalid definition '%s'\n", m_szDefinition);
            UTIL_Remove(this);
            return;
        }

        pev->iuser4 = definition->id;
        Precache();
        SET_MODEL(edict(), definition->model.c_str());
        pev->solid = SOLID_SLIDEBOX;
        pev->movetype = MOVETYPE_STEP;
        pev->takedamage = DAMAGE_YES;
        const float npcHealth = definition->hasHealth ? definition->health : 100.0f;
        pev->health = npcHealth;
        pev->max_health = npcHealth;
        pev->deadflag = DEAD_NO;

        Vector mins(-16.0f, -16.0f, 0.0f);
        Vector maxs(16.0f, 16.0f, 72.0f);
        if (definition->hasMins && definition->hasMaxs) {
            mins = Vector(definition->mins[0], definition->mins[1], definition->mins[2]);
            maxs = Vector(definition->maxs[0], definition->maxs[1], definition->maxs[2]);
        }
        m_minHullSize = mins;
        m_maxHullSize = maxs;
        UTIL_SetSize(pev, mins, maxs);
        MonsterInit();
        GunmodLuaRuntime_CallEntity(m_szDefinition, "spawn", edict(), nullptr, 0.0f, 0);
        GunmodLuaRuntime_EmitHook("OnEntitySpawn", edict(), nullptr, 0.0f);
        if (GunmodLuaRuntime_HasEntityCallback(m_szDefinition, "think"))
            pev->nextthink = gpGlobals->time + 0.05f;
    }

    void MonsterThink() override
    {
        if (GunmodLuaRuntime_HasEntityCallback(m_szDefinition, "think"))
        {
            GunmodLuaRuntime_CallEntity(m_szDefinition, "think", edict(), nullptr, 0.0f, 0);
            GunmodLuaRuntime_EmitHook("OnEntityThink", edict(), nullptr, 0.0f);
        }
        CBaseMonster::MonsterThink();
    }

    TakeDamageResult TakeDamage(entvars_t* inflictor, entvars_t* attacker,
                                  const DamageInfo& damageInfo) override
    {
        GunmodLuaRuntime_EmitHook("OnEntityTakeDamage", edict(),
                                  attacker ? ENT(attacker) : nullptr, damageInfo.damage);
        if (GunmodLuaRuntime_CallEntity(m_szDefinition, "take_damage", edict(),
                                        attacker ? ENT(attacker) : nullptr,
                                        damageInfo.damage, damageInfo.type))
            return TakeDamageResult();
        return CBaseMonster::TakeDamage(inflictor, attacker, damageInfo);
    }

    void Touch(CBaseEntity* other) override
    {
        if (!GunmodLuaRuntime_CallEntity(m_szDefinition, "touch",
                                         edict(), other ? other->edict() : nullptr, 0.0f, 0))
            CBaseMonster::Touch(other);
        GunmodLuaRuntime_EmitHook("OnEntityTouch", edict(),
                                  other ? other->edict() : nullptr, 0.0f);
    }

    void Use(CBaseEntity* activator, CBaseEntity* caller, USE_TYPE useType, float value) override
    {
        if (!GunmodLuaRuntime_CallEntity(m_szDefinition, "use",
                                         edict(), activator ? activator->edict() : nullptr,
                                         value, static_cast<int>(useType)))
            CBaseMonster::Use(activator, caller, useType, value);
        GunmodLuaRuntime_EmitHook("OnEntityUse", edict(),
                                  activator ? activator->edict() : nullptr, value);
    }

    KilledResult Killed(entvars_t* inflictor, entvars_t* attacker, int gib) override
    {
        GunmodLuaRuntime_CallEntity(m_szDefinition, "killed", edict(), attacker ? ENT(attacker) : nullptr, 0.0f, gib);
        GunmodLuaRuntime_EmitHook("OnEntityKilled", edict(), attacker ? ENT(attacker) : nullptr, 0.0f);
        return CBaseMonster::Killed(inflictor, attacker, gib);
    }

    void UpdateOnRemove() override
    {
        GunmodLuaRuntime_CallEntity(m_szDefinition, "remove", edict(), nullptr, 0.0f, 0);
        GunmodLuaRuntime_EmitHook("OnEntityRemoved", edict(), nullptr, 0.0f);
        CBaseMonster::UpdateOnRemove();
    }

    bool SetDefinitionName(const char* classname)
    {
        if (!classname || !classname[0] || std::strlen(classname) >= sizeof(m_szDefinition))
            return false;
        std::strcpy(m_szDefinition, classname);
        return true;
    }

    int ObjectCaps() override
    {
        return CBaseMonster::ObjectCaps() & ~FCAP_ACROSS_TRANSITION;
    }

public:
    char m_szDefinition[64] = {};
};


TYPEDESCRIPTION CGunmodDynamicNPC::m_SaveData[] =
{
    DEFINE_ARRAY(CGunmodDynamicNPC, m_szDefinition, FIELD_CHARACTER, 64),
};
IMPLEMENT_SAVERESTORE(CGunmodDynamicNPC, CBaseMonster)

class CGunmodDynamicWeapon : public CConfigurableWeapon
{
public:
    static TYPEDESCRIPTION m_SaveData[];
    int Save(CSave& save) override;
    int Restore(CRestore& restore) override;

    int WeaponId() const override
    {
        return m_weaponId;
    }

    bool GetItemInfo(ItemInfo* info) override
    {
        if (!info || m_weaponId <= 0)
            return false;
        const WeaponInfo& baseInfo = AccessWeaponInfo(m_weaponId);
        return baseInfo.pWeapon && baseInfo.pWeapon->GetItemInfo(info);
    }

    void PrecacheDefaultModelSounds() override
    {
        if (m_weaponId > 0) {
            const WeaponInfo& baseInfo = AccessWeaponInfo(m_weaponId);
            if (baseInfo.pWeapon)
                baseInfo.pWeapon->PrecacheDefaultModelSounds();
        }
    }

    WeaponParameters GetDefaultParameters() const override
    {
        if (m_weaponId <= 0)
            return WeaponParameters{};
        const WeaponInfo& baseInfo = AccessWeaponInfo(m_weaponId);
        return baseInfo.pWeapon ? baseInfo.pWeapon->GetDefaultParameters() : WeaponParameters{};
    }

    bool SetDefinitionName(const char* classname)
    {
        if (!classname || !classname[0] || std::strlen(classname) >= sizeof(m_szDefinition))
            return false;

        const GunmodEntityDefinition* definition = GunmodEntityRegistry::Find(classname);
        if (!definition || definition->type != "weapon" || definition->weaponBase.empty())
            return false;

        const int weaponId = GetWeaponIdByName(definition->weaponBase.c_str());
        if (weaponId <= 0 || weaponId >= MAX_WEAPONS)
            return false;
        const WeaponInfo& baseInfo = AccessWeaponInfo(weaponId);
        if (!baseInfo.pWeapon || !baseInfo.pWeapon->MyConfigurableWeaponPointer())
            return false;

        const WeaponParameters& params = GetWeaponParameters(weaponId);
        if (params.fire.fireType.Get(false) == WeaponParameters::Fire::NATIVE ||
            params.fire.fireType.Get(true) == WeaponParameters::Fire::NATIVE)
            return false;

        m_weaponId = weaponId;
        std::strcpy(m_szDefinition, classname);
        return true;
    }

    void Spawn() override
    {
        const GunmodEntityDefinition* definition = GunmodEntityRegistry::Find(m_szDefinition);
        if (!definition || definition->type != "weapon" || m_weaponId <= 0) {
            ALERT(at_console, "Gunmod weapon: invalid configurable weapon definition '%s'\n", m_szDefinition);
            UTIL_Remove(this);
            return;
        }
        pev->iuser4 = definition->id;
        CConfigurableWeapon::Spawn();
        GunmodLuaRuntime_CallEntity(m_szDefinition, "spawn", edict(), nullptr, 0.0f, 0);
        GunmodLuaRuntime_EmitHook("OnEntitySpawn", edict(), nullptr, 0.0f);
    }

    void PrimaryAttack() override
    {
        if (GunmodLuaRuntime_CallEntity(m_szDefinition, "primary_attack",
                                        edict(), m_pPlayer ? m_pPlayer->edict() : nullptr,
                                        0.0f, 0))
        {
            GunmodLuaRuntime_EmitHook("OnWeaponFire", edict(),
                                      m_pPlayer ? m_pPlayer->edict() : nullptr, 0.0f);
            return;
        }
        CConfigurableWeapon::PrimaryAttack();
        GunmodLuaRuntime_EmitHook("OnWeaponFire", edict(),
                                  m_pPlayer ? m_pPlayer->edict() : nullptr, 0.0f);
    }

    void SecondaryAttack() override
    {
        if (GunmodLuaRuntime_CallEntity(m_szDefinition, "secondary_attack",
                                        edict(), m_pPlayer ? m_pPlayer->edict() : nullptr,
                                        0.0f, 0))
        {
            GunmodLuaRuntime_EmitHook("OnWeaponFire", edict(),
                                      m_pPlayer ? m_pPlayer->edict() : nullptr, 1.0f);
            return;
        }
        CConfigurableWeapon::SecondaryAttack();
        GunmodLuaRuntime_EmitHook("OnWeaponFire", edict(),
                                  m_pPlayer ? m_pPlayer->edict() : nullptr, 1.0f);
    }

    void Reload() override
    {
        if (GunmodLuaRuntime_CallEntity(m_szDefinition, "reload",
                                        edict(), m_pPlayer ? m_pPlayer->edict() : nullptr,
                                        0.0f, 0))
            return;
        CConfigurableWeapon::Reload();
    }

    void UpdateOnRemove() override
    {
        GunmodLuaRuntime_CallEntity(m_szDefinition, "remove", edict(), nullptr, 0.0f, 0);
        GunmodLuaRuntime_EmitHook("OnEntityRemoved", edict(), nullptr, 0.0f);
        CConfigurableWeapon::UpdateOnRemove();
    }

    int ObjectCaps() override
    {
        return CConfigurableWeapon::ObjectCaps() & ~FCAP_ACROSS_TRANSITION;
    }

public:
    int m_weaponId = 0;
    char m_szDefinition[64] = {};
};


TYPEDESCRIPTION CGunmodDynamicWeapon::m_SaveData[] =
{
    DEFINE_FIELD(CGunmodDynamicWeapon, m_weaponId, FIELD_INTEGER),
    DEFINE_ARRAY(CGunmodDynamicWeapon, m_szDefinition, FIELD_CHARACTER, 64),
};
IMPLEMENT_SAVERESTORE(CGunmodDynamicWeapon, CConfigurableWeapon)

LINK_ENTITY_TO_CLASS(gunmod_script_entity, CGunmodScriptEntity);

/*
 * Xash3D's existing Server_GetPhysicsInterface/SV_CreateEntity extension
 * reaches this function when a classname has no compiled LINK_ENTITY_TO_CLASS
 * export. This creates the one generic server-side private-data object while
 * preserving the requested dynamic classname in pev->classname.
 *
 * Return -1 for names/types not owned by this adapter so native/custom entity
 * resolution can continue unchanged.
 */
extern "C" int GunmodEntityRegistry_AllowGive(const char* classname);

extern "C" int GunmodScriptEntity_CreateDynamic(edict_t* ent, const char* classname)
{
    if (!ent || !classname || !classname[0])
        return -1;

    const GunmodEntityDefinition* definition = GunmodEntityRegistry::Find(classname);
    if (!definition)
        return -1;

    if (definition->type == "item" &&
        definition->itemEffect.length() > 0 &&
        !definition->model.empty() &&
        ((definition->itemEffect == "health" && definition->hasPickupHealth && definition->pickupHealth > 0.0f) ||
         (definition->itemEffect == "armor" && definition->hasPickupArmor && definition->pickupArmor > 0.0f) ||
         (definition->itemEffect == "ammo" && !definition->ammoType.empty() && definition->hasPickupAmmoAmount && definition->pickupAmmoAmount > 0))) {
        CGunmodDynamicItem* item =
            GetClassPtr((CGunmodDynamicItem*)&ent->v);
        return item && item->SetDefinitionName(classname) ? 0 : -1;
    }

    if (definition->type == "weapon" && GunmodEntityRegistry_AllowGive(classname)) {
        CGunmodDynamicWeapon* weapon =
            GetClassPtr((CGunmodDynamicWeapon*)&ent->v);
        return weapon && weapon->SetDefinitionName(classname) ? 0 : -1;
    }

    if (definition->type == "npc") {
        CGunmodDynamicNPC* npc =
            GetClassPtr((CGunmodDynamicNPC*)&ent->v);
        return npc && npc->SetDefinitionName(classname) ? 0 : -1;
    }

    if (definition->type != "prop" && definition->type != "entity")
        return -1;

    CGunmodScriptEntity* entity =
        GetClassPtr((CGunmodScriptEntity*)&ent->v);
    return entity && entity->SetDefinitionName(classname) ? 0 : -1;
}
