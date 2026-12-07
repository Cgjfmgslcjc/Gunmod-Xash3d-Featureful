# 16 — Entity Tools parity

Reference pins: Gunmod `efc110d0e90d4dc3cebcfdcc3cdecc399cbdd7d1`; Featureful `bd4ef3abccb37023c775439ba73fdcf44c5c1e66`; Xash3D FWGS 0.21 `3372becffbaa5ed0cf004c153a3b8f3eca9f3f42`.

## Scope
Port only Gunmod policy/extensions around entity manipulation. Xash3D 0.21 already supplies `ent_create`, `ent_fire`, `ent_info`, `ent_list` and `ent_getvars`; never register duplicate handlers.

## Required Gunmod deltas
- `ent_dump`: inspect/serialize an entity's save fields (confirm exact output and save-field iteration API).
- Per-player create-rate accounting (`m_ggm.flEntScore` / `flEntTime`).
- Classname-pattern blacklist with block/kick/ban and optional owner cleanup.
- `ent_fire` policy: player target restriction, map-entity locking and owner checks.
- Entity-tools ownership metadata and owner-scoped `GC_ENTTOOLS` cleanup.

## Safety corrections
The original `dlls/enttools.cpp` is unsafe to transplant verbatim: its blacklist argument count check is incomplete, it writes the pattern terminator out of bounds (`pattern[32]` for a 32-byte array), and it can divide by a zero per-minute limit. New code must validate argument count and numeric ranges, use bounded string handling, clamp/validate behavior values, and avoid untrusted format strings. Do not silently inherit kick/ban policy without preserving the explicit server cvar controls.

## Source paths
- Gunmod: `upstream/gunmod/dlls/enttools.cpp`, `player.h`, `gravgunmod.cpp`.
- Featureful: entity base/save-restore interfaces and Xash3D 0.21's `Documentation/extensions/entity-tools.md`.

## Player metadata dependency

The original Gunmod stores the Entity Tools rate counters in `GGMData.flEntScore` and `GGMData.flEntTime`, embedded in `CBasePlayer::m_ggm`. The player-system task (14) has confirmed that this aggregate is absent from Featureful. Task 16 should consume one narrowly-scoped shared player extension or an equivalent server-side per-client table; do not add duplicate members independently. Persistent entity ownership also needs a deliberate representation (stable player ID versus edict index) before implementing owner checks and `ent_chown`.

## Status
- [x] Dedicated branch created from `main`.
- [x] Confirmed engine command overlap; no duplicate command registration planned.
- [ ] Complete engine-vs-Gunmod semantic table.
- [ ] Implement safe, isolated DLL-side extensions.
- [ ] Android ARM64 compile and command/security tests.

## Coordination
This task may need a minimal player metadata hook. Do not edit the main player implementation or GC implementation owned by other tasks without a narrowly scoped integration change.
