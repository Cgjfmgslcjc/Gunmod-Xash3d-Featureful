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
- `GGMData` includes spawn timestamp/state, menu and loading flags, local confirmation, change-level pointer, Entity Tools rate-limit counters (`flEntScore` / `flEntTime`), a `GGM_PlayerMenu` object, a pointer to external per-player state, and a 32-byte `fRegisterInput` buffer. The buffer is used by the account-registration command; it is not merely padding and must not be omitted if the legacy registration flow is retained.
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


## Follow-up function-level trace

The remaining Gunmod-only names have now been mapped to Featureful's replacement systems:

- `FlashlightIsOn` is not missing: Featureful defines it inline in `player.h` and includes both the dim-light effect and its explicit `m_fFlashlightON` state. No port is needed.
- `SelectNextItem` belongs to Gunmod's legacy linked-list weapon-slot cycling. Featureful uses its `CBasePlayerWeapon` inventory/weapon registry and exposes `SelectPrevItem`, `SelectLastItem` and `SelectItem`; copying the old chain-relink implementation would be incorrect. Any required cycle-order parity must be handled in the new registry path, after weapon slot semantics are compared.
- `TabulateAmmo` and the old fixed globals (`ammo_9mm`, `ammo_357`, `ammo_bolts`, etc.) are absent from Featureful's player implementation/header. Featureful reads ammo through `GetAmmoIndex` / `AmmoInventory` and sends registry-driven ammo updates. The old cache function should not be restored.
- Gunmod's `Touch` override is only the `mp_semclip` player-player collision workaround, not a general touch feature. The pinned Featureful player source has no matching `mp_semclip` path. This is an optional legacy multiplayer behavior, not a blocker for the current non-Co-op port; defer it unless the target game mode explicitly requires semiclip.
- Gunmod's `Pain` chooses one of three hard-coded player pain samples. A repository-wide search of the pinned Gunmod source found no call sites for `CBasePlayer::Pain`; it is a dead/legacy method in this snapshot, not a player-damage hook. Featureful's `TakeDamage` path already uses its modern damage/sound framework. Do not add a new player hurt sound path for this method.

These results narrow the player work: no code change is justified yet for flashlight state, ammo tabulation, or old inventory chain rotation. The outstanding work is to trace the pain/damage feedback path, determine whether semiclip is desired, and map any genuinely missing Gunmod player-state consumers (excluding the shared Entity Tools counters owned by task 16).


## Pain method call-site verification

The pinned Gunmod player implementation contains the `CBasePlayer::Pain` definition, but searching the repository for calls to `Pain()` returns no player call sites. Other NPC code uses `PainSound()` independently; that is not the same method. Therefore the old player `Pain` method is not evidence of missing damage feedback and should not be ported. Featureful's player `TakeDamage` path is the authoritative place to investigate only if runtime testing demonstrates missing feedback.

This closes the method-name audit for `Pain`, `FlashlightIsOn`, `SelectNextItem`, `TabulateAmmo`, and `Touch`: none currently justifies copying the legacy implementation into Featureful. The remaining substantive player work is state/consumer mapping and optional `mp_semclip` behavior.


## Semiclip dependency trace

The `mp_semclip` option is not just a player `Touch` override. In the pinned Gunmod snapshot it is declared in `coop.cpp` (default off), exported from `coop_util.h`, and used by:
- server player `Touch` to temporarily set player solids to `SOLID_NOT`;
- server `PostThink` to keep the temporary collision window open for 0.5 seconds;
- server `PostThink` to restore `SOLID_SLIDEBOX` and relink entities on the next pass;
- client `client.cpp` prediction to set local player solid state to `SOLID_NOT` while the option is enabled.

This is therefore a coordinated server + client + cvar behavior, not a safe one-file player patch. Featureful's pinned player class has no `Touch` override, and its client prediction path is structurally different. Keep this feature deferred with the Co-op integration unless semiclip is explicitly required in the non-Co-op target. If enabled later, port the complete prediction/restoration loop and test narrow corridors, player disconnect/death, map transitions, and cvar toggling; a server-only implementation would cause prediction/collision disagreement.

## Function audit status

The legacy method-name audit is complete for the listed symbols:
- `Pain`: definition has no player call sites in pinned Gunmod; do not port.
- `FlashlightIsOn`: replaced by Featureful's inline implementation.
- `SelectNextItem`: replaced by Featureful's registry-driven weapon-selection APIs.
- `TabulateAmmo`: replaced by registry-driven ammo access/update.
- `Touch`: only the optional semiclip behavior, which requires a broader client/server port.
- `TouchGravGun`: already supplied by the shared integration.

No player.cpp wholesale copy or isolated duplicate hook is justified by these differences.

## Complete GGMData layout and consumer classification

The pinned `gravgunmod.h` declaration has these fields in order:

- `flSpawnTime`: set during player spawn and used by Co-op transition/spawn-protection checks to reject players who have been active for less than the required interval.
- `iState`: player lifecycle state (`UNINITIALIZED`, `CONNECTED`, `SPECTATOR_BEGIN`, `SPAWNED`, `SPECTATOR`, `POINT_SELECT`, `LOAD_FIX`); consumed by multiplayer rules, initial menus, reconnect/load paths and client save/restore logic.
- `fTouchMenu`, `menu`, `fTouchLoading`: UI/loading lifecycle state. `GGM_PlayerMenu` itself contains up to five menu entries (256-byte command + 32-byte label), a title, visibility/count state and a player pointer.
- `iLocalConfirm`, `pChangeLevel`: paired local change-level confirmation state; the pointer refers to a live changelevel trigger and must be treated as transient, not blindly serialized across maps.
- `flEntScore`, `flEntTime`: Entity Tools create-rate counters, shared with task 16; do not duplicate them.
- `pState`: pointer to the runtime `GGMPlayerState` record. That record links registered UID, registration/persistence flags and temporary gameplay state (health, battery, frags/deaths, weapon/ammo inventory and map-independent position). It is external account/gameplay state, not a simple scalar player member.
- `fRegisterInput[32]`: bounded scratch buffer used by the account registration command before calling `GGM_Register`. Preserve it only if the legacy registration flow is included; validate length and termination rather than copying the original unchecked behavior.

This completes the struct-field inventory. It does not imply that the whole GGM account/Co-op subsystem belongs in the current non-Co-op port. Each field is gated by its actual consumer: `flSpawnTime`/`iState`/menu/loading/registration belong to the legacy account and Co-op lifecycle; `pChangeLevel`/`iLocalConfirm` are Co-op transition-specific; Entity Tools counters are owned by task 16; and `pState` requires the separate UID/account persistence subsystem. Do not add a monolithic `GGMData` clone to Featureful just to preserve unused fields.
