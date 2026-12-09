# 16 — Entity Tools parity

Reference pins: Gunmod `efc110d0e90d4dc3cebcfdcc3cdecc399cbdd7d1`; Featureful `bd4ef3abccb37023c775439ba73fdcf44c5c1e66`; Xash3D FWGS 0.21 `3372becffbaa5ed0cf004c153a3b8f3eca9f3f42`.

## Scope
Port only Gunmod policy/extensions around entity manipulation. Xash3D 0.21 already supplies `ent_create`, `ent_fire`, `ent_info`, `ent_list` and `ent_getvars`; never register duplicate handlers.

## Required Gunmod deltas
- `ent_dump`: inspect/serialize an entity's save fields.
- Per-player create-rate accounting (`m_ggm.flEntScore` / `flEntTime`).
- Classname-pattern blacklist with block/kick/ban and optional owner cleanup.
- `ent_fire` policy: player target restriction, map-entity locking and owner checks.
- Entity-tools ownership metadata and owner-scoped `GC_ENTTOOLS` cleanup.

## Confirmed command-dispatch architecture

The pinned Xash3D 0.21 `engine/server/sv_client.c` implements the five existing commands in its `enttoolscmds[]` table and dispatches them inside `SV_ExecuteClientCommand` before calling the game DLL's `pfnClientCommand`. Therefore:

- A Featureful-only `ClientCommand` hook cannot intercept or secure the existing `ent_create` / `ent_fire` commands; those requests are consumed by the engine first.
- Adding duplicate handlers to Featureful would not override the engine commands and risks creating misleading, unreachable code.
- Rate limiting, blacklist checks, player-target restrictions, ownership tagging, and owner checks must be implemented at the Xash3D server-command layer (or through a deliberate engine-to-DLL callback/API extension). The current Android build script compiles the Featureful game DLL, not the Xash3D engine, so an engine patch also requires an explicit engine build/integration path before it can be claimed as part of the APK.
- `ent_dump` is not in the engine's command table and can be introduced as a DLL command, but its serializer must be adapted to Featureful's actual save-field API. The original Gunmod `CDumper` approach cannot be assumed to work merely by subclassing `CSave`: Featureful's `CSave::WriteFields` is non-virtual, while the original dumper declares a same-signature method. Verify dispatch and field access before porting it.

This dispatch finding is the key implementation boundary for the task.

## Safety corrections

The original `dlls/enttools.cpp` is unsafe to transplant verbatim:
- `Ent_AddToBlacklist_f` prints usage but does not return on insufficient arguments.
- It writes the terminator to `pattern[32]` for a 32-byte array (out of bounds).
- It parses numeric values with `atoi` without validation.
- A zero per-minute limit can reach division by zero in `Ent_CheckCreate`.
- `Ent_ClientPrintf` writes `string[len] = 0` without handling a negative `vsnprintf` result or truncation boundary.

New code must validate exact argument counts and numeric ranges, use bounded string handling, clamp/validate behavior values, and avoid untrusted format strings. Do not silently inherit kick/ban policy without preserving explicit server cvar controls.

## Source paths
- Gunmod: `upstream/gunmod/dlls/enttools.cpp`, `player.h`, `gravgunmod.cpp`.
- Featureful: `upstream/halflife-featureful/dlls/client.cpp`, save/restore interfaces.
- Engine: `upstream/xash3d-fwgs/engine/server/sv_client.c` and `Documentation/extensions/entity-tools.md`.

## Player metadata dependency

The original Gunmod stores Entity Tools rate counters in `GGMData.flEntScore` and `flEntTime`, embedded in `CBasePlayer::m_ggm`. The player-system task (14) has confirmed that this aggregate is absent from Featureful. Task 16 must not independently add duplicate player members. Because the command dispatcher is in the engine, a server-side per-client rate table keyed by a stable connection identity is likely cleaner than adding player DLL state solely for this feature.

Persistent entity ownership also needs a deliberate representation. An edict index alone is unsafe across entity reuse; any engine-side record must pair the index with the edict serial and a stable creator identity. Owner cleanup must validate both before removing an entity.

## Status
- [x] Dedicated branch created from `main`.
- [x] Confirmed engine command overlap; no duplicate command registration planned.
- [x] Traced command dispatch: engine handles existing commands before game DLL `pfnClientCommand`.
- [x] Identified that policy enforcement requires an engine-side patch or an explicit callback/API extension.
- [ ] Select and implement the engine integration route.
- [ ] Implement `ent_dump` against Featureful's save-field API.
- [ ] Android ARM64 engine + game-DLL build and command/security tests.

## Coordination
The engine-side change is outside the current Featureful-only native build path. Do not fake the policy with an unreachable DLL handler. Coordinate the engine build path and shared player/GC ownership design before implementing the security-sensitive behavior.


## Engine command call-sequence trace

The pinned Xash3D 0.21 implementation confirms the exact ownership boundary:

- `SV_EntCreate_f` allocates the entity with `SV_CreateNamedEntity` (or its engine/restore fallback), positions and links it, dispatches user keyvalues, generates a targetname, then calls the game DLL's `pfnSpawn`, `pfnThink` and drop-to-floor routines.
- `SV_EntFire_f` resolves its target and directly edits entvars or calls the game's `pfnKeyValue`, `pfnTouch` and `pfnUse` functions.
- Both commands are dispatched by `SV_ExecuteClientCommand` from the engine's `enttoolscmds[]` table before the game DLL's ordinary `pfnClientCommand` callback.

Consequences:
1. `ent_dump`, `ent_chown`, and `ent_rungc` are valid DLL-side additions because they are new commands and do not shadow engine commands.
2. A DLL-only `ClientCommand` cannot enforce creation-rate policy, blacklist checks, player restrictions or ownership policy for the existing engine commands.
3. Entity ownership assignment cannot be inferred safely inside `pfnSpawn`: the DLL receives the entity, but not the client that issued `ent_create`.
4. The engine's built-in `sv_enttools_enable` gate only enables/disables the command family; it does not provide Gunmod's owner-aware policy.

## Recommended engine/DLL seam

A correct end-to-end port needs an explicit engine-to-game callback seam rather than command shadowing. The minimum callback contract should cover:

- `OnEntToolsCreate(clientEdict, createdEdict)`: called by `SV_EntCreate_f` after successful creation and before returning to the client. The DLL assigns persistent owner metadata only after validating the creator identity.
- `CanEntToolsFire(clientEdict, targetEdict, operation)`: called by `SV_EntFire_f` immediately before each mutation/touch/use operation. The DLL applies `mp_enttools_players`, `mp_enttools_lockmapentities`, and `mp_enttools_checkowner` policy.
- The callback must receive the actual edict pointers (or index plus serial) rather than a bare entity index, so edict reuse cannot transfer ownership accidentally.

The callback must be added to a versioned engine/game interface or another explicit shared interface. Do not smuggle owner identity through `pev->owner`, `targetname`, or arbitrary user keyvalues: those fields already have gameplay semantics and can be supplied by the client. The owner identity source also remains a product decision: the original Gunmod registered UID is not interchangeable with a raw Steam/authentication string.

This is now the implementation gate for the remaining 16号 scope. A DLL-only implementation may expose the inspection and manual owner/GC commands, but must not claim automatic `ent_create` ownership or protected `ent_fire` semantics.

## Cross-branch implementation review (main, 2026-12-08)

The shared `main` branch now contains a DLL-side Entity Tools slice (`port/gunmod/enttools_dump.cpp/.h`) that is not yet present on this task branch:

- `ent_dump` traverses Featureful save descriptors through explicit virtual `CSave::WriteEntVars` / `WriteFields` hooks and can print selected `entvars` fields.
- Entity metadata helpers record state (`MAP`, `TEMPORARY`, `IMPORTED`) and a bounded owner string; `ent_chown` and `ent_rungc` are registered as new server commands.
- `GunmodEntTools_CanFireEntity` contains a DLL-side policy helper for player targets, map locking and owner checks.

Important limitation: a search of the current helper source finds no engine-side caller for `GunmodEntTools_CanFireEntity`, and the existing engine `ent_create`/`ent_fire` dispatch is unchanged. Therefore the helper is policy logic, not an enforced security boundary; automatic creator attribution and protected mutation are still unimplemented until the engine callback contract is wired.

One input-validation issue remains in the main-branch `ent_dump` command: its optional `include_empty` and `include_entvars` flags are parsed with `atoi`, so malformed strings silently become zero and values other than 0/1 are accepted. Replace this with strict parsing (exactly `0` or `1`, or a validated integer range) before treating the command as hardened. The owner ID and state parsing in `ent_chown` are stricter and should remain so.

This is a cross-branch review note only. Do not copy the main-branch files into this branch or duplicate them; coordinate the engine callback and ownership identity work with the session integrating the shared DLL implementation.

### Latest shared-main native build finding

The current `main` ARM64 native build (`48117883741`, job `147660330981`, commit `3bd609c9e73bc63cb1cffb1394d1d010207678d2`) progressed past the earlier Gate of Babylon `EHANDLE` cast, then failed compiling `port/gunmod/enttools_dump.cpp`:

- `enttools_dump.cpp:494:21` and `:497:38`: `GunmodEntTools_CanFireEntity(const CBaseEntity* target, ...)` calls `target->edict()`, but Featureful's `edict()` member is not `const`.
- This is a compile-time const-correctness mismatch in the shared Entity Tools helper, not an engine callback implementation.
- Minimal fix: either make the helper accept `CBaseEntity*` (if mutation is not required but the API can be non-const), or obtain the edict from the public `pev` field without calling the non-const member. Keep the API's const semantics if possible.

The build also emits a non-fatal switch warning in the dumper for unhandled `FIELD_*` values; the default case reports unsupported types, so this is not the current build blocker. The main-branch owner should fix the two hard errors before the next ARM64 compile.

## Scope decision (2026-12-09): intentionally not porting the full subsystem

The project owner has clarified that the original Entity Tools feature set does not need wholesale reproduction because most of its useful commands already exist in Xash3D FWGS 0.21. This task is therefore closed as a low-priority compatibility audit rather than an engine-extension project.

Use the engine's native implementations of `ent_create`, `ent_fire`, `ent_info`, `ent_list` and `ent_getvars`. Do not add duplicate DLL commands, do not add an engine-to-DLL callback ABI solely to reproduce the old owner policy, and do not block the Android game-DLL port on this workstream.

Optional extras such as `ent_dump`, `ent_chown`, `ent_rungc`, custom rate limits and owner-aware `ent_fire` policy are out of scope unless a concrete gameplay feature later depends on them. The main-branch DLL helpers may remain if they are already integrated and compile cleanly, but they are not a requirement for completing the Gunmod port. Any unused or compile-breaking helper should be removed rather than defended as mandatory parity.

Status:
- [x] Confirm native Xash3D command coverage.
- [x] Confirm DLL cannot intercept engine-owned commands.
- [x] Reduce scope per project-owner decision.
- [x] No further 16号 implementation required for the current port.
