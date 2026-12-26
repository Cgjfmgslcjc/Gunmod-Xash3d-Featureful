# Gunmod Dynamic Entity Framework

## Goal

Allow a game-resource addon to define new entity classnames and runtime type IDs without adding one C++ class or one static `LINK_ENTITY_TO_CLASS` registration per addon entity.

Initial supported definition formats:

- CFG: compact key/value definitions for ordinary weapons, items, props and NPC presets.
- JSON: structured definitions suitable for tooling and nested properties.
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

- CFG and JSON describe data: classname, type, model paths, bounds, solidity, health, ammo settings, weapon parameters, sounds, animation names, and named behavior hooks.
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

## Critical GoldSrc integration question

GoldSrc normally resolves map entity classnames through the server DLL's compiled entity dispatch mechanism. A runtime registry alone does not make an arbitrary new classname spawnable.

The implementation must first prove a server-DLL-only route for intercepting and dispatching an unregistered classname using the existing engine/Featureful ABI. No engine patch is permitted.

If the existing ABI cannot route unknown classnames, the safe fallback is a registered generic classname (for example `gunmod_script_entity`) with the desired dynamic classname carried as a KeyValue. This fallback still supports dynamic definitions and behavior, but maps must use the generic factory classname unless an existing server-side dispatch hook is found. Do not claim arbitrary map classname support until tested.

## Current implementation snapshot

The first server-only runtime slice is now present:

- `GunmodEntityRegistry` stores string classnames and dynamic IDs independently of edict indices and Featureful weapon IDs.
- CFG and flat JSON object/array parsers are implemented with strict syntax/value checks and transactional registration.
- Registry storage now uses stable list nodes, so adding definitions does not invalidate previously returned definition pointers.
- `base` inheritance is resolved at registration time, supports parents declared later in the same load, copies inherited type/model/script/health defaults, and rejects missing parents or cycles.
- The server VFS loader reads `cfg/gunmod/entities.cfg` and `cfg/gunmod/entities.json` during the world-precache path.
- The generic adapter can now be instantiated for a registered dynamic classname through Xash3D's existing `SV_CreateEntity` callback. The original dynamic classname is retained in `pev->classname`; `gm_classname` remains an optional override for the legacy generic map classname.
- The factory currently applies a model, physical BBOX/TOSS behavior and optional health. Its dynamic ID is stored in the instance's `pev->iuser4`.
- Example CFG and JSON definitions are packaged from `port/gunmod/assets/cfg/gunmod/entities.cfg` and `entities.json`.

Example map entity using the CFG definition directly:

```
{
    "classname" "gm_example_crate"
    "origin" "0 0 64"
}
```

The same dynamic classname is accepted by the existing creation paths:

```text
give gm_example_crate
ent_create gm_example_crate
```

`give` follows Featureful's existing cheat gate and creates the entity at the player's origin before dispatching Spawn/Touch. `ent_create` is Xash3D's existing entity-tools client command and requires `sv_enttools_enable 1`; it accepts its normal key/value arguments. Both reach the same engine callback and Gunmod registry.

Example config:

```cfg
entity gm_example_crate
{
    type prop
    model models/xash/barrel_brown.mdl
    health 0
}
```

The JSON example can be instantiated with the same generic classname and a different definition key:

```
{
    "classname" "gunmod_script_entity"
    "gm_classname" "gm_example_crate_json"
    "origin" "96 0 64"
}
```

The Xash3D callback is installed by the server DLL's exported `Server_GetPhysicsInterface` implementation. It only claims classnames already present in the Gunmod registry and returns `-1` for all other names, preserving native Featureful entity factories and Xash3D's normal fallback behavior.

Important current limitations:

- CFG/JSON parsing currently recognizes `classname`, `type`, `base`, `model`/`model_world`, `script`, `id` and `health`. Unsupported properties fail instead of being silently ignored.
- The dynamic adapter currently implements `prop` and generic `entity` definitions. Dynamic aliases for `weapon`, `item` and `npc` still need their own behavior adapters. Existing native NPC classnames (for example `monster_scientist`) continue to work with the original `give` path; they do not need the dynamic registry.
- Lua runtime, callbacks, hot reload, and automated parser/runtime tests are not implemented yet.
- JSON currently supports flat scalar objects only; nested objects/arrays and `\\uXXXX` string escapes are intentionally rejected.
- Dynamic classnames are routed through Xash3D FWGS's existing `Server_GetPhysicsInterface` / `SV_CreateEntity` server-DLL callback. No engine source changes are required.
- This is source integration, not a verified Android build or in-game test.

## Delivery phases

1. Audit the existing server DLL lifecycle, entity dispatch and Featureful weapon factory APIs. Document the exact supported interception point.
2. Implement a standalone normalized definition model and registry, with parser unit tests for CFG and JSON.
3. Add server-only generic entity/item dispatch for data-only definitions.
4. Integrate Lua as an optional behavior backend and expose a restricted API.
5. Add generic weapon support only where it can reuse existing Featureful weapon behavior without changing client code or native weapon metadata.
6. Add test definitions and verify classname creation, pickup, weapon use, map transitions and missing/invalid script handling on ARM64.

Do not modify client sources, client CMake target sources, engine sources or upstream submodules during these phases.


## Entity factory audit result (Featureful pinned revision)

The server-DLL-only dispatch audit was performed against the pinned Featureful source revision `5809b709d8d5588a19d13d84e6e67a5d0c8063ca`.

Relevant flow:

1. `CBaseEntity::CreateNoSpawn()` in `dlls/cbase.cpp` calls the engine callback `CREATE_NAMED_ENTITY(MAKE_STRING(szName))`.
2. The engine must resolve the requested classname and create the entity's private data before the server DLL can obtain a `CBaseEntity*`.
3. `DispatchSpawn(edict_t*)` in the server DLL is called only after an entity instance already exists. It is a spawn lifecycle callback, not a fallback factory for unknown classnames.
4. Therefore, the server DLL cannot use `DispatchSpawn` or the Gunmod registry to turn an arbitrary unknown map classname into a C++ entity after the engine has failed to resolve it.

Xash3D FWGS provides a server-DLL-only escape hatch: `Server_GetPhysicsInterface` supplies `SV_CreateEntity`. When the engine cannot find a compiled classname export, `SV_AllocPrivateData` calls this callback before rejecting the entity. Gunmod can therefore instantiate its generic private-data adapter for a registered dynamic classname. This path is used by map entity loading, `give` (through Featureful's `GiveNamedItem` -> `CREATE_NAMED_ENTITY`), and Xash3D's `ent_create` command. It does not require engine modifications. The callback returns `-1` for unknown names, allowing normal native/custom entity resolution to continue.

No Xash3D engine code, engine ABI, Featureful upstream source, or client target is modified by this design.
