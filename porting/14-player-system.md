# 14 — Player system port

Reference pins: Gunmod `efc110d0e90d4dc3cebcfdcc3cdecc399cbdd7d1`; Featureful `bd4ef3abccb37023c775439ba73fdcf44c5c1e66`; Xash3D FWGS 0.21 `3372becffbaa5ed0cf004c153a3b8f3eca9f3f42`.

## Scope
Behavioral comparison of Gunmod player/gameplay changes against Featureful: inventory and weapon ownership, ammo slots/carry rules, weapon selection, damage/death and death packing, movement/PM shared behavior, player save/restore, custom messages and spawn/loadout interactions.

## Known integration boundaries
- Gunmod source of truth: `upstream/gunmod/dlls/player.cpp`, `player.h`, `game.cpp`, `gamerules.cpp`, `pm_shared/pm_shared.c` and related shared headers.
- Featureful baseline: `upstream/halflife-featureful/dlls/player.cpp`, `player.h`, `gamerules.cpp`, inventory/weapon registry and shared movement code.
- Existing `port/gunmod/gunmod_rules.cpp` owns the initial non-Co-op spawn loadout and allow-list. Do not duplicate or overwrite it; coordinate any required hook.
- Co-op remains deferred to the final phase.

## Implementation rules
Port only demonstrable Gunmod deltas. Preserve Featureful's modern inventory/weapon registry interfaces; do not wholesale replace Featureful player.cpp with legacy Gunmod code. Save/restore fields must be registered and initialized consistently. Shared movement changes must be audited on both server and client sides before editing.

## Confirmed player-state differences

- Gunmod's `player.h` embeds `GGMData m_ggm`; Featureful's pinned `player.h` does not.
- `GGMData` includes spawn timestamp/state, menu and loading flags, local confirmation, change-level pointer, Entity Tools rate-limit counters (`flEntScore` / `flEntTime`), and a pointer to external per-player state.
- The rate-limit counters are shared with task 16 (Entity Tools). They should not be reintroduced as duplicate fields by that task.
- The existing Featureful integration already adds the opt-in player `TouchGravGun` hook and the `mp_gravgun_players` policy. Do not add a second hook.
- The Gunmod player source contains additional state/persistence references used by `coop.cpp`, `gravgunmod.cpp`, triggers and both single-/multiplayer game rules. These are not automatically required for the current non-Co-op gameplay slice; each must be mapped to an active feature before implementation.

## Function-level audit result

A symbol comparison of the pinned `player.cpp` files shows that many legacy player methods are absent by name in Featureful because the modern player implementation has expanded/replaced those systems. Gunmod-only method names include `Pain`, `Touch`, `SelectNextItem`, `FlashlightIsOn`, `TabulateAmmo` and `TouchGravGun`. The existing integration already supplies the opt-in `TouchGravGun` behavior. The remaining names need call-site tracing rather than blind copying: inventory/weapon selection and flashlight state have Featureful-specific implementations, and the player touch path is tied to Gravity Gun interaction.

## Status
- [x] Dedicated branch created from `main`.
- [ ] Complete function-level Gunmod/Featureful diff.
- [ ] Implement isolated player adapter/patches.
- [ ] Android ARM64 compile.
- [ ] Runtime verification in Xash3D 0.21.

## Coordination
Avoid `port/gunmod/gravgun.cpp`, `ar2.cpp`, `ar2ball.cpp`, `gunmod_rules.cpp` unless a narrowly-scoped integration hook is required. Record cross-task dependencies before changing shared player or game-rule files.
