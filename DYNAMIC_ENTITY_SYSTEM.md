# Gunmod Dynamic Entity Framework

> **使用指南：** CFG / JSON 的完整配置语法、字段参考、继承方式、地图实体示例、控制台命令和限制说明，请阅读 [DYNAMIC_ENTITY_GUIDE.md](DYNAMIC_ENTITY_GUIDE.md)。本文主要记录系统架构、实现边界和开发状态。

## Goal

Allow a game-resource addon to define new entity classnames and runtime type IDs without adding one C++ class or one static `LINK_ENTITY_TO_CLASS` registration per addon entity.

Initial supported definition formats:

- CFG: compact key/value definitions for supported props, items, generic NPCs and configurable weapon aliases.
- JSON: flat scalar definitions suitable for tooling. Nested properties are not implemented yet.
- Lua: optional executable behavior callbacks for entities that need custom logic.

All formats must feed one shared, validated runtime registry. File format adapters must not implement entity behavior independently.

## Hard boundaries

- Runtime implementation belongs to `port/gunmod` and the server target only.
- Do not modify Xash3D FWGS engine sources.
- Do not modify `client.so` sources or target composition.
- Do not modify the pinned Featureful SDK or its submodule contents.
- Do not renumber native Featureful weapon IDs or existing Gunmod IDs.
- Existing Gunmod weapons and behavior must remain intact.
- A successful parser test is not proof that an arbitrary classname can be spawned by GoldSrc; the entity-factory routing path must be demonstrated separately.

## Core concepts

Keep these identifiers separate:

1. `classname`: public string used by maps, commands and scripts, e.g. `weapon_m82`.
2. `type_id`: dynamic definition identifier allocated by the Gunmod registry. It is not an edict index or a Featureful ItemInfo slot.
3. `edict index`: the engine-managed runtime instance slot. It remains subject to GoldSrc limits.
4. `weapon_id`: the existing finite Featureful weapon metadata/prediction slot. It is not interchangeable with `type_id`.

The dynamic registry should use string-keyed lookup and dynamically sized storage, with validation for duplicate classnames, duplicate explicit IDs, invalid inheritance, missing parents and unsupported fields. Auto IDs should be stable within a loaded registry but must not be presented as persistent network IDs.

## Runtime architecture

```
resource files
  CFG / JSON / Lua
        |
        v
format adapters
        |
        v
normalized EntityDefinition
        |
        v
validation + inheritance resolution
        |
        v
DynamicEntityRegistry
        |
        v
server-side generic entity / weapon / item adapters
        |
        v
existing Featureful + GoldSrc server APIs
```

The registry is initialized on server DLL startup and loads definitions before map entity spawning. Reloading definitions during a live map is a separate feature and must not be assumed for the first implementation.

### Format responsibilities

- CFG and JSON describe data: classname, type, model paths, bounds, health, item effects, ammo settings and references to existing configurable weapon bases. Full weapon parameter authoring and named behavior hooks remain future work.
- Lua describes behavior: event callbacks such as spawn, think, touch, use, primary attack, secondary attack, reload and removal.
- Lua is optional. A data-only definition must work without a Lua runtime.
- Lua must only access a deliberately exposed server API. It must not receive raw engine pointers or unrestricted native access.
- If Lua cannot be built for a supported target, CFG/JSON data definitions must still compile and function.

### Example CFG

```cfg
entity "weapon_m82"
{
    type "weapon"
    id 10001
    base "weapon_base_configurable"

    model_view "models/v_m82.mdl"
    model_player "models/p_m82.mdl"
    model_world "models/w_m82.mdl"

    damage 100
    clip_size 10
    max_ammo 50
    fire_rate 1.5

    script "entities/weapon_m82.lua"
}
```

### Example JSON

```json
{
  "classname": "item_medkit",
  "id": 10002,
  "type": "item",
  "base": "item_base",
  "model": "models/w_medkit.mdl",
  "health": 25,
  "events": {
    "touch": "medkit_on_touch"
  }
}
```

### Example Lua

```lua
entity.register_behavior("weapon_m82", {
    primary_attack = function(self, player)
        self:fire_bullets({
            damage = self.damage,
            count = 1
        })
    end
})
```

These examples define the intended public API; they are not claims that these functions already exist.

## Dynamic classname dispatch

GoldSrc's ordinary entity dispatch resolves classnames through compiled server-DLL exports. Xash3D FWGS adds a server-DLL extension point that handles the missing-factory case without modifying engine code:

1. The engine looks for the requested classname's exported `LINK_ENTITY_TO_CLASS` function.
2. If it is absent, Xash3D calls `SV_CreateEntity(edict_t*, const char*)` from the server DLL's `Server_GetPhysicsInterface` interface.
3. Gunmod checks the dynamic registry. For a supported definition, it constructs the generic server-side private-data adapter on the supplied edict and stores the requested classname as the definition key.
4. The engine then continues its normal KeyValue and Spawn lifecycle.

This callback is used by map entity loading and by runtime creation paths that call `CREATE_NAMED_ENTITY`. In particular, Featureful's existing `give` command calls `CBasePlayer::GiveNamedItem`, which calls `CREATE_NAMED_ENTITY`; Xash3D's existing `ent_create` command also calls `SV_CreateNamedEntity`. Both can therefore create registered dynamic classnames directly.

The callback must return `-1` for unknown or unsupported definitions so native Featureful entity factories and Xash3D fallback handling remain unchanged. This is an Xash3D FWGS extension, not a portable GoldSrc ABI; the legacy `gunmod_script_entity` + `gm_classname` route remains available where needed.

## Current implementation snapshot

The first server-only runtime slice is now present:

- `GunmodEntityRegistry` stores string classnames and dynamic IDs independently of edict indices and Featureful weapon IDs.
- CFG and flat JSON object/array parsers are implemented with strict syntax/value checks and transactional registration.
- Registry storage now uses stable list nodes, so adding definitions does not invalidate previously returned definition pointers.
- `base` inheritance is resolved at registration time, supports parents declared later in the same load, copies inherited type/model/script/health, bounds, prop movement/solid/gravity/friction values, item-effect values, ammo type/amount and weapon-base references, and rejects missing parents or cycles.
- The server VFS loader reads `cfg/gunmod/entities.cfg` and `cfg/gunmod/entities.json` during the world-precache path.
- The generic adapter can now be instantiated for a registered dynamic classname through Xash3D's existing `SV_CreateEntity` callback. The original dynamic classname is retained in `pev->classname`; `gm_classname` remains an optional override for the legacy generic map classname.
- The factory dispatches registered definitions to server-side adapters: physical BBOX/TOSS props, Featureful CItem pickups, a generic CBaseMonster NPC, and aliases backed by existing parameter-driven CConfigurableWeapon implementations. The dynamic ID is stored in the instance's `pev->iuser4`; each adapter saves/restores its definition classname, and weapon aliases also save/restore their base weapon ID.
- Example CFG and JSON definitions are packaged from `port/gunmod/assets/cfg/gunmod/entities.cfg` and `entities.json`.

Example map entity using the CFG definition directly:

```
{
    "classname" "gm_example_crate"
    "origin" "0 0 64"
}
```

A prop can opt into bounce movement and tune its gravity/friction without writing a new C++ class:

```cfg
entity gm_bouncy_crate
{
    type prop
    model models/xash/barrel_brown.mdl
    mins "-16 -16 0"
    maxs "16 16 32"
    move_type bounce
    solid bbox
    gravity 0.8
    friction 0.6
}
```

The dynamic prop classname is accepted by the map loader and Xash3D's existing entity-tools command:

```text
ent_create gm_example_crate
```

`ent_create` requires `sv_enttools_enable 1` and accepts its normal key/value arguments. It reaches the same engine callback and Gunmod registry as map entity creation.

The inventory `GiveNamedItem` path has a separate type guard: registered definitions of type `prop`, generic `entity` or `npc` are rejected, so `give gm_example_crate` cannot create a crate at the player's origin or pretend that a prop is an inventory item. Dynamic `item` definitions support `item_effect health`, `armor`, and `ammo`. Health uses `pickup_health`; armor uses `pickup_armor`; ammo uses `ammo_type` and `ammo_amount`. Each effect only consumes the pickup when the player actually receives something (for example, a full-health player cannot consume a health pickup). `give gm_healthkit` uses Featureful's normal `GiveNamedItem` spawn-and-touch/use flow, so it immediately applies the effect. `ent_create gm_healthkit` instead leaves a normal touch/use pickup in the world. Dynamic `npc` definitions instantiate a server-side `CBaseMonster` adapter using the configured monster model, health and optional hull bounds. Dynamic `weapon` definitions can alias an existing Featureful `CConfigurableWeapon` through `weapon_base`. The alias reuses that base weapon's finite `weapon_id`, ItemInfo, world/view/player models, parameters, sounds and client HUD/prediction metadata; it does not create a new client weapon ID or replace custom native attack implementations. The alias currently cannot override the base weapon's model or parameter set. Bases using `NATIVE` fire types are rejected because the generic adapter cannot reproduce a concrete class's custom `NativeAttack`. Native Featureful classnames remain unaffected.

Example config:

```cfg
entity gm_example_crate
{
    type prop
    model models/xash/barrel_brown.mdl
    mins "-16 -16 0"
    maxs "16 16 32"
    health 0
}

entity gm_healthkit
{
    type item
    item_effect health
    model models/w_battery.mdl
    pickup_health 25
}

entity gm_armor_pickup
{
    type item
    item_effect armor
    model models/w_battery.mdl
    pickup_armor 25
}

entity gm_9mm_ammo
{
    type item
    item_effect ammo
    model models/w_9mmclip.mdl
    ammo_type 9mm
    ammo_amount 17
}

entity gm_mp5_alias
{
    type weapon
    weapon_base weapon_9mmAR
}

entity gm_generic_scientist
{
    type npc
    model models/scientist.mdl
    health 50
}
```

The other supported examples can be exercised with `give gm_armor_pickup`, `give gm_9mm_ammo`, and `give gm_mp5_alias`, or spawned in the world with `ent_create gm_armor_pickup`, `ent_create gm_9mm_ammo`, and `ent_create gm_mp5_alias`. After pickup, `use gm_mp5_alias` selects the alias by its dynamic classname. Aliases that share one `weapon_base` also share its finite weapon slot, so they cannot be carried as separate weapon instances. Generic NPCs are world entities and use `ent_create`, not `give`.

The JSON example can be instantiated with the same generic classname and a different definition key:

```
{
    "classname" "gunmod_script_entity"
    "gm_classname" "gm_example_crate_json"
    "origin" "96 0 64"
}
```

The callback is attached to Featureful's existing `Server_GetPhysicsInterface` export by the build-time adapter script. Gunmod does not define a second export, avoiding a duplicate-symbol conflict. It only claims classnames already present in the Gunmod registry and returns `-1` for all other names, preserving native Featureful entity factories and Xash3D's normal fallback behavior. The registry is loaded from the callback before map entity parsing; world-precache reloads it again for map transitions.

Important current limitations:

- CFG/JSON parsing currently recognizes `classname`, `type`, `base`, `model`/`model_world`, `script`, `id`, `health`, `mins`, `maxs`, `move_type`, `solid`, `gravity`, `friction`, `item_effect`, `pickup_health`, `pickup_armor`, `ammo_type`, `ammo_amount` and `weapon_base`. Bounds are three-component local-space vectors; both `mins` and `maxs` must be supplied together and each minimum must be smaller than its maximum. Health, armor and ammo items require their corresponding positive effect values and a model. NPCs require a monster model. Unsupported properties and unsupported entity types fail instead of being silently ignored.
- CFG and JSON entity objects reject duplicate property names rather than silently accepting the last value. In CFG, `classname` is declared by the `entity <classname>` header and cannot be overridden inside the block.
- The prop adapter applies explicit collision bounds after setting the model and supports configured move_type, solid, gravity and friction values. JSON string parsing supports standard escapes, Unicode escapes and valid UTF-16 surrogate pairs. See the usage guide for the exact accepted values and examples. Props can additionally configure `move_type` (`none`, `toss`, `bounce`, `fly`, `noclip`), `solid` (`not` or `bbox`), `gravity` and `friction`. Gravity and friction are finite GoldSrc entity values constrained to 0–10; inherited values follow the same validation. These physics properties are deliberately restricted to `prop` definitions; trigger solids and brush-only movement modes are not exposed because the generic adapter does not provide the corresponding touch/brush behavior. If a definition omits bounds, it uses a default box from `(-16, -16, 0)` to `(16, 16, 32)`, avoiding zero-sized collision hulls for studio models.
- The dynamic adapter implements `prop`, generic `entity`, `item` effects for health/armor/ammo, a generic `npc` based on Featureful's `CBaseMonster`, and configurable weapon aliases. Definition identity is serialized through Featureful save/restore; map transitions remain disabled for these dynamic instances until transition-safe registry/state restoration is implemented. Item pickups use Featureful's normal touch/use, pickup, respawn and no-respawn-on-give behavior; health and armor use `TakeHealth` / `TakeArmor`, while ammo uses the native ammo registry and `GiveAmmo`. A generic dynamic NPC gets the base monster AI lifecycle but does not inherit the specialized behavior of `monster_scientist`, guards or other concrete NPC classes. Dynamic weapon aliases reuse an existing parameter-driven configurable weapon's finite Featureful weapon ID and behavior parameters. They cannot introduce a new weapon ID, HUD slot or custom native attack. Existing native NPC classnames continue to use the original native path.
- New independent dynamic weapon IDs, custom native weapon attack implementations, Lua runtime/callbacks, hot reload, and automated parser/runtime tests are not implemented yet.
- JSON currently supports flat scalar objects only; nested objects/arrays are intentionally rejected. Standard JSON string escapes, including `\\uXXXX` Unicode escapes and valid UTF-16 surrogate pairs, are decoded to UTF-8.
- Dynamic classnames are routed through Xash3D FWGS's existing `Server_GetPhysicsInterface` / `SV_CreateEntity` server-DLL callback. No engine source changes are required.
- This is source integration, not a verified Android build or in-game test.

## Delivery phases

1. Audit the existing server DLL lifecycle, entity dispatch and Featureful weapon factory APIs. **Completed:** use Xash3D FWGS `Server_GetPhysicsInterface` / `SV_CreateEntity` for unknown dynamic classnames.
2. Implement a standalone normalized definition model and registry, with parser unit tests for CFG and JSON.
3. Add server-only generic entity dispatch for data-only definitions and route map creation, `give`, and `ent_create` through it. **Prop/entity, health/armor/ammo item effects, a generic CBaseMonster NPC adapter, and parameter-driven configurable weapon aliases are implemented.**
4. Integrate Lua as an optional behavior backend and expose a restricted API.
5. Add generic weapon support only where it can reuse existing Featureful weapon behavior without changing client code or native weapon metadata. **Initial configurable-weapon alias adapter implemented; independent weapon IDs and custom NativeAttack behaviors remain out of scope.**
6. Add test definitions and verify classname creation, pickup, weapon use, map transitions and missing/invalid script handling on ARM64.

Do not modify client sources, client CMake target sources, engine sources or upstream submodules during these phases.


## Entity factory audit result (Featureful pinned revision)

The server-DLL-only dispatch audit was performed against the pinned Featureful source revision `5809b709d8d5588a19d13d84e6e67a5d0c8063ca`.

Relevant flow:

1. `CBaseEntity::CreateNoSpawn()` in `dlls/cbase.cpp` calls the engine callback `CREATE_NAMED_ENTITY(MAKE_STRING(szName))`.
2. The engine must resolve the requested classname and create the entity's private data before the server DLL can obtain a `CBaseEntity*`.
3. `DispatchSpawn(edict_t*)` in the server DLL is called only after an entity instance already exists. It is a spawn lifecycle callback, not a fallback factory for unknown classnames.
4. Therefore, the server DLL cannot use `DispatchSpawn` or the Gunmod registry to turn an arbitrary unknown map classname into a C++ entity after the engine has failed to resolve it.

Xash3D FWGS provides a server-DLL-only escape hatch: Featureful's existing `Server_GetPhysicsInterface` export supplies `SV_CreateEntity` through a build-time adapter. When the engine cannot find a compiled classname export, `SV_AllocPrivateData` calls this callback before rejecting the entity. Gunmod can therefore instantiate its generic private-data adapter for a registered dynamic classname. This path is used by map entity loading, `give` (through Featureful's `GiveNamedItem` -> `CREATE_NAMED_ENTITY`), and Xash3D's `ent_create` command. It does not require engine modifications. The callback returns `-1` for unknown names, allowing normal native/custom entity resolution to continue.

No Xash3D engine code, engine ABI, Featureful upstream source, or client target is modified by this design.
