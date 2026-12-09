# 14 — Player system port

Reference pins: Gunmod `efc110d0e90d4dc3cebcfdcc3cdecc399cbdd7d1`; Featureful `bd4ef3abccb37023c775439ba73fdcf44c5c1e66`; Xash3D FWGS 0.21 `3372becffbaa5ed0cf004c153a3b8f3eca9f3f42`.

## Scope
Behavioral comparison of Gunmod player/gameplay changes against Featureful: inventory and weapon ownership, ammo slots/carry rules, weapon selection, damage/death and death packing, movement/PM shared behavior, player save/restore, custom messages and spawn/loadout interactions.

## Known integration boundaries
- Gunmod source of truth: `upstream/gunmod/dlls/player.cpp`, `player.h`, `game.cpp`, `gamerules.cpp`, `pm_shared/pm_shared.c` and related shared headers.
- Featureful baseline: `upstream/halflife-featureful/dlls/player.cpp`, `player.h`, `gamerules.cpp`, inventory/weapon registry and shared movement code.
- Existing `port/gunmod/gunmod_rules.cpp` owns the initial non-Co-op spawn loadout and allow-list. Do not duplicate or overwrite it; coordinate any required hook.
- Co-op is in scope by explicit owner authorization; reuse Featureful's native Co-op and `keepinventory` framework, porting only Gunmod-specific behavior.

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

## Scope expansion: Co-op is now in scope (2026-12-10)

The project owner has explicitly authorized completing the Co-op subsystem when it is a dependency of the player system. Do not leave Co-op deferred merely to keep task 14 small. The target is a working Gunmod-style Co-op mode integrated with Featureful's existing multiplayer framework, not a blind copy of the legacy code.

### Important baseline finding: Featureful already has a Co-op framework

The pinned Featureful baseline is not a deathmatch-only player system. Its `CHalfLifeMultiplay` already branches on `IsCoOp()`, treats players as teammates in Co-op, supports map-config loadouts, and has `BeforeChangeLevel()` / player-state persistence hooks for `keepinventory`. Therefore, first reuse this framework and identify only Gunmod-specific gaps. Do not add a second independent Co-op game-rules implementation or duplicate native cvars/options.

### Gunmod Co-op-specific layers identified

The pinned Gunmod `dlls/coop.cpp` is a 1,186-line feature module. Its behavior groups are:

1. **Co-op state and checkpoints:** global per-campaign map offsets, per-map checkpoint records, save-slot rotation, autosave/start saves, and custom binary `.coop` metadata.
2. **Cross-map transitions:** landmark tracking, return-map transitions, spawn grace periods, saved player positions, and transition trigger coordination.
3. **Player lifecycle:** spectator/late-join/spawn state, restoring player position, spawn-point cleanup, default weapon lists, and Co-op death/respawn flow.
4. **Menus and commands:** Co-op/checkpoint menus, checkpoint selection, save selection, confirmation flows, and player-facing messages.
5. **Gameplay rules:** friendly-fire policy, NPC anger policy, optional semiclip, checkpoint restrictions, pause/vote behavior.

These features are coupled to `gravgunmod.cpp` / `gravgunmod.h`: `GGMPlayerState` supplies persistent player health/armor/score/inventory/position and registration identity; `GGM_PlayerMenu` drives the menus; voting/changelevel code consumes `iLocalConfirm` and `pChangeLevel`. Co-op also touches `triggers.cpp`, `multiplay_gamerules.cpp`, `player.cpp`, `client.cpp`, and save/restore paths. Copying `coop.cpp` alone will not produce a working mode.

### Port order

- **Phase A — player state foundation:** add only the required lifecycle and menu state to Featureful's player class, with explicit initialization and save/restore rules. Treat raw trigger pointers as transient handles and revalidate them; never persist raw edict pointers.
- **Phase B — player lifecycle integration:** connect client join/disconnect, spawn, spectator, death/respawn, and player-state restore to Featureful's existing game rules. Keep Featureful inventory APIs; translate saved weapon/ammo data through its registry rather than restoring legacy linked lists.
- **Phase C — map transitions and checkpoints:** port landmark/position mapping and checkpoint/autosave behavior using Featureful's existing changelevel and save infrastructure where possible.
- **Phase D — menus, voting and optional extras:** port only after lifecycle and transitions work. Semiclip remains a paired client/server prediction feature and must be implemented as a whole or left disabled.

### First implementation audit

The legacy module's exported entry points include `COOP_PlayerSpawn`, `COOP_PlayerDeath`, `COOP_ServerActivate`, `COOP_GetOrigin`, `COOP_SetDefaultSpawnPosition`, `COOP_ClientCommand`, `COOP_RegisterCVars`, `COOP_SetupLandmarkTransition`, `COOP_ReadState` and `COOP_WriteState`. Its internal helpers also implement checkpoint menus, save rotation, map offsets and landmark transitions. The call graph confirms direct dependencies on the GGM account/player-state subsystem and on changelevel trigger extensions.

Do not implement a placeholder `GGMData` structure and call it done. The next code change must establish the exact player-state lifecycle and save/restore contract needed by Phase A, then build it before adding the larger Co-op module.

### Updated status

- [x] Owner authorized Co-op as part of task 14.
- [x] Confirmed Featureful already supplies a Co-op game-rules baseline; avoid duplicating it.
- [x] Mapped major Gunmod Co-op behavior groups and cross-file dependencies.
- [ ] Implement player-state foundation and compile.
- [ ] Integrate player lifecycle and verify compile.
- [ ] Port checkpoint and map-transition behavior.
- [ ] Port Co-op menus/voting and runtime test.


## Co-op foundation fix — native identity restore

The first Co-op code change is now in `scripts/apply-gunmod-rules.py` (commit `582a9d4b1862febcd9b4b93f5cf4ced902b138a7`).

The pinned Featureful `GetAuthID()` helper built the Steam/authentication or IP fallback identity into its static `uid` buffer, but then returned the literal `"UNKNOWN"` unconditionally. Since native `keepinventory` saves and restores player state by matching both UID and nickname, this collapsed all players without distinct names into the same fallback identity and made the intended identity key ineffective. The integration now returns the computed buffer and explicitly terminates it at byte 32. The no-IP fallback still returns `"UNKNOWN"`.

This deliberately fixes the native persistence foundation rather than introducing Gunmod's separate account/UID subsystem or duplicating Featureful's inventory serializer. The patch is applied by the existing source-aware integration script and is idempotence-checked by its exact anchor.

- [x] Fix Featureful Co-op identity helper used by `keepinventory`.
- [ ] ARM64 native compile of this change (GitHub Actions run `48355399480` in progress).
- [ ] Runtime multi-player map-transition / keepinventory test.


## ARM64 build feedback and integration-script correction

The first CI run for the Co-op identity patch (`48355399480`) reached native compilation but stopped on pre-existing integration-script behavior: `transform_displacer` and `transform_grapple` injected `UseDecrement()` even though the pinned Featureful weapon classes already declared that override, producing duplicate class members in both client translation units.

The same script now checks for the existing override before insertion, so these transforms tolerate the pinned Featureful baseline instead of generating invalid C++. Fix commit: `e21a776286dac5d40779eaee504ae7737f330118`. A fresh ARM64 run is triggered by this script change. The failed run did not reach the Co-op game-rules translation unit, so the UID fix itself is not yet compile-verified.


## ARM64 compile pass after integration-script repairs

Run `48356997526` (commit `2e9cff1`) passed the earlier client translation-unit failures: the Shock Rifle, Displacer and Grapple client objects all compiled after the newline-escaping repair and idempotent prediction-override guards.

The overall native build still stops at the already-assigned task 18–20 file `port/gunmod/gateofbabylon.cpp:450` (`const EHANDLE` cannot be cast directly to `const CBaseEntity *`). This branch intentionally does not modify Gate of Babylon. The server build stopped at that object, so this run does **not** establish that `multiplay_gamerules.cpp` or the Co-op UID fix compiled. A full ARM64 native build and runtime Co-op verification remain outstanding.
