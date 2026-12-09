# Gunmod Entity Tools ownership and policy port design

> **Historical audit only — not an active port specification.** The current integration reuses Xash3D FWGS 0.21 native Entity Tools and does not build the duplicate GameDLL ownership/command layer described below. `enttools_dump.cpp` and `enttools_dump.h` have been removed.

Pinned sources:
- Gunmod: `nillerusr/gunmod@efc110d0e90d4dc3cebcfdcc3cdecc399cbdd7d1`
- Xash3D FWGS: `FWGS/xash3d-fwgs@3372becffbaa5ed0cf004c153a3b8f3eca9f3f42`
- Half-Life Featureful: `FreeSlave/halflife-featureful@bd4ef3abccb37023c775439ba73fdcf44c5c1e66`

This document separates the behavior that must be preserved from the integration point that currently prevents a safe GameDLL-only implementation.

## 1. Ownership model

Gunmod's `enttools_data` has two independent fields:
- `enttools`: 0 = ordinary/map entity, 1 = temporary Entity Tools-created entity, 2 = imported/persistent Entity Tools entity.
- `ownerid`: stable owner identity string.

Do not treat Featureful's `CBaseEntity::m_iGravGunOwner` as an account identity. It is a transient player entity index used while the Gravity Gun owns an object and is cleared on release/holster. The integration now adds it to `CBaseEntity::m_SaveData` as `FIELD_INTEGER` so an in-progress grab can survive save/restore; it still is not a stable UID and must not replace the GGM owner ID.

The original owner ID is not simply `GETPLAYERAUTHID`. Gunmod's GGM layer resolves a player to a GGM state and returns its registered `szUID`. `GGM_GetAuthID` is used to locate/create that state, with an IP fallback when the engine auth ID is pending. `ent_import` changes temporary state-1 entities from the session/auth identity to the registered GGM UID and state 2. The current port does not yet contain that GGM registration/account subsystem, so it cannot honestly claim exact imported-owner parity.

A future GameDLL data representation can use:
- integer state (0/1/2);
- a saved `string_t` owner ID (or a bounded fixed string with `FIELD_CHARACTER`);
- explicit save-table entries in Featureful `CBaseEntity::m_SaveData[]`.

A string field should be saved as `FIELD_STRING`; the state should be `FIELD_INTEGER`. Save/restore must be tested, and owner metadata must be cleared when an entity is recycled or reinitialized. The entity's Gravity Gun owner field remains separate.

## 2. `ent_fire` policy semantics

The pinned upstream policy has three independent controls:

### Player targets
`mp_enttools_players = 0` rejects player edicts as targets. A nonzero value allows them. This is independent of owner checks and map-entity locking.

### Map-entity locking
`mp_enttools_lockmapentities != 0` rejects a target whose Entity Tools state is 0. Both temporary state 1 and imported state 2 are marked as Entity Tools entities.

### Owner checks
- `mp_enttools_checkowner = 0`: no owner-based restriction.
- Value 1: if the recorded owner UID resolves to an online player, only that player may operate on the entity. If the entity is state 2 and its owner is offline, deny. A state-1 entity with an offline owner is not denied by this branch.
- Value 2: require exact owner-ID equality regardless of whether the owner is online.

Do not replace these rules with `pev->owner`, `m_iGravGunOwner`, network userid, or a player entity index. Those represent different concepts and have different lifetimes.

## 3. Blacklist and creation-rate semantics

The upstream blacklist entry contains:
- classname wildcard pattern;
- per-minute quota;
- behavior: 0 block, 1 kick, 2 ban;
- optional owner-scoped cleanup.

Only a matching blacklist entry with a positive quota increments the per-player score by `1 / limit`. A zero quota blocks every matching creation. When the score plus the next increment would exceed 1, the configured behavior is applied. Optional cleanup invokes `GC_ENTTOOLS` for the requesting owner. The score/time state is per-player and resets after more than 60 seconds; it is not a global entity count.

The original implementation has defects that must not be copied:
- It checks `flEntScore > 1` before checking whether the 60-second window has expired, so a score pushed above 1 can remain blocked indefinitely.
- `Ent_AddToBlacklist_f` checks for fewer than four arguments but reads argument 4, and writes `pattern[32]` for a 32-byte array (out of bounds).
- `Ent_Chown_f` prints usage on a wrong argument count but does not return before reading the arguments.
- The owner-change pattern filter has null-name edge cases.

A port should use bounded storage, strict argument counts, case-insensitive wildcard matching, a monotonic per-player window, and reset-before-quota-check ordering. It must also reject an unavailable/empty player identity before comparing owner IDs; the upstream `Ent_CheckFire` passes `GGM_GetPlayerID(player)` directly to `strcmp`, even though that helper can return NULL for a player without a registered state. Owner changes must use bounded string assignment rather than upstream `strcpy` into the fixed 33-byte owner buffer.

## 4. Garbage collection and ownership changes

`GC_ENTTOOLS` removes only entities with state 1. If an owner filter is supplied, it removes only temporary entities whose stored owner ID matches. State-2 imported entities are intentionally retained. This is distinct from common GC, which removes out-of-world/dead/temporary gameplay entities.

`ent_chown` changes the state and owner ID for entities matching the old state, optional old owner, and optional classname/targetname pattern. Its argument validation must be fixed in the port. `ent_import` is coupled to the GGM registration system and should remain unavailable until the replacement identity model is decided.

## 5. Engine/GameDLL integration blocker

In the pinned Xash3D 0.21 engine, `ent_create`, `ent_fire`, `ent_getvars`, `ent_info` and `ent_list` are handled in the engine's client-user-command dispatcher (`engine/server/sv_client.c`, `SV_ExecuteClientCommand`, `enttoolscmds[]`). When `sv_enttools_enable` is enabled, the engine finds the matching command and returns before calling `svgame.dllFuncs.pfnClientCommand`.

Consequences:
- A GameDLL `ClientCommand` hook cannot veto or authorize the engine's `ent_fire` target.
- Registering a server console command with `pfnAddServerCommand` does not intercept this client-user-command path.
- The GameDLL cannot mark entities created by the engine's `ent_create` without an additional creation callback/wrapper.
- Merely adding `mp_enttools_checkowner` and `mp_enttools_lockmapentities` cvars would provide no enforcement and would create a false security claim.

Two viable integration designs remain:

1. **Engine callback:** extend the engine/GameDLL interface with a policy callback invoked by `SV_EntFire_f` before any target mutation/use, plus a creation callback for `ent_create`. This requires rebuilding and distributing a matching custom Xash3D engine; it is not compatible with an unmodified installed 0.21 engine.
2. **GameDLL-owned replacement:** disable the engine's `sv_enttools_enable` path and provide a policy-aware GameDLL command implementation for the subset of `ent_fire` / `ent_create` needed. This duplicates engine command behavior and must be treated as a deliberate replacement, not a small hook.

For the current mod-extension target, which builds the Featureful GameDLL but does not build/replace the user's installed Xash3D engine, do not claim owner-policy enforcement until one of these designs is explicitly selected. Keep the engine-provided commands as-is when security policies are not enabled; do not silently override them.

## 6. Current implementation status

### `ent_dump` (implemented; runtime pending)

The unique read-only `ent_dump` command is now ported as `port/gunmod/enttools_dump.cpp` and registered through the Featureful GameDLL's `ClientCommand` path. The source adapter makes the relevant `CSave::WriteEntVars` and `CSave::WriteFields` methods virtual so the dumper can inspect the existing save descriptors without changing the engine ABI.

Usage:

```text
ent_dump <index|targetname|classname|!index_serial|!cross> [include_empty] [include_entvars]
```

- Resolves an entity by index, targetname, classname, stable `!index_serial` instance selector, or the original Gunmod-style crosshair search.
- Prints the entity's registered save-table fields, including time values as offsets from current game time and entity references as index/classname.
- Optional `include_empty` includes zero-valued descriptor fields.
- Optional `include_entvars` prints a bounded summary of key entvars. It does not call the base serializer with the null save buffer used by the dumper.
- `mp_enttools_enable` defaults to 0 and must be enabled before the command responds.

The command has passed source verification and the Android ARM64 native-library build (run `47846313341`, commit `3a7e17f`). In-game output/selector testing is still pending.

### Remaining extensions

- Persistent entity metadata: implemented as saved CBaseEntity fields m_iEntToolsState and m_szEntToolsOwner[33], independent of the Gravity Gun's m_iGravGunOwner field.
- Owner-state primitives: GunmodEntTools_SetOwner and GunmodEntTools_OwnsEntity are implemented; ent_chown supports validated owner/state/pattern transitions.
- Temporary-entity cleanup: GunmodEntTools_RunGC and ent_rungc are implemented; they remove only state-1 entities and can filter by owner UID.
- ent_fire authorization: GunmodEntTools_CanFireEntity implements the upstream policy decision tree, but it is not yet wired into the engine's native SV_EntFire_f dispatch. The helper alone is not enforcement.
- GGM identity and ent_import: still deferred because the Featureful port does not include Gunmod's registered-account store or trusted UID lookup. Do not substitute a client-supplied UID or raw auth ID.
- Blacklist and per-player creation quota: semantics are audited, but the unsafe upstream parser and quota state have not been ported. No claim of rate-limit enforcement is made.
- Creation ownership: preserve the original Gunmod Ent_Create_f ownership semantics as part of entity creation; do not add a separate, redundant ownership workflow. No further work on this item is assigned in the current Entity Tools pass.

Native engine command dispatch remains a distinct integration boundary: the policy helper is not a hook into Xash3D's native ent_fire handler. Any future enforcement must be integrated at the actual command dispatch point, rather than advertised as active through unused cvars.

No policy cvars are presented as enforced until the dispatch integration exists.
