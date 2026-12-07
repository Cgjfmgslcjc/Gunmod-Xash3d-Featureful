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
