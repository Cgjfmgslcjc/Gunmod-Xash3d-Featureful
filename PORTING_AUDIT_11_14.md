# Gunmod migration work log — workers 11–14

This work log records the next uncovered integration areas. It is deliberately separate from the weapon adapter files so parallel workers can continue changing their own source files without merge conflicts.

Pinned references:
- Xash3D FWGS 0.21: `3372becffbaa5ed0cf004c153a3b8f3eca9f3f42`
- Featureful: `bd4ef3abccb37023c775439ba73fdcf44c5c1e66`
- Gunmod: `efc110d0e90d4dc3cebcfdcc3cdecc399cbdd7d1`

## 11 — Client weapon state and prediction audit

### Confirmed source facts
- Gunmod's Android client source list is `upstream/gunmod/cl_dll/Android.mk`.
- That list compiles the stock Half-Life client weapon placeholders and standard HUD/input/event code.
- It does not compile Gunmod's custom server weapon source files (`ar2.cpp`, `big_cock.cpp`, `gateofbabylon.cpp`, `m249.cpp`, `knife.cpp`, `shockrifle.cpp`, `displacer.cpp`, `grapple.cpp`, or `gravgun.cpp`).
- Gunmod's `cl_dll/hl/hl_weapons.cpp` only constructs/predicts the standard Half-Life weapons and its weapon-ID switch contains only those standard weapons.

### Port rule
Do not add every custom weapon to the client prediction table. Preserve server-authoritative behavior for the custom weapons whose Gunmod base class disables prediction. Client work must be driven by real network state, viewmodel, HUD/ammo metadata, event scripts and local visual effects. Displacer/Grapple remain subject to their separate Featureful adapter audit; do not infer prediction behavior solely from the Featureful class defaults.

### Remaining checks
- Compare each custom weapon's `GetItemInfo`, weapon ID, slot/position and ammo types with Featureful's weapon registry.
- Verify custom viewmodel/worldmodel selection and server-sent weapon animation state.
- Check whether any weapon relies on a client-only event handler or prediction-only effect; add only those handlers that have a concrete call site.

### Reproducible audit evidence
At the pinned Gunmod revision, the Android.mk client source list contains the stock Half-Life client weapon files (`glock.cpp`, `crowbar.cpp`, `mp5.cpp`, `gauss.cpp`, etc.) and the shared HUD/input stack. It does not list the custom weapon source files. In `cl_dll/hl/hl_weapons.cpp`, the client placeholder objects and `HUD_WeaponsPostThink` switch cover only the stock Half-Life weapon IDs. This confirms that adding all Gunmod custom weapons to client prediction would change the original architecture rather than preserve it.

Status: source audit started; no client source changes made.

## 12 — HUD, ammo panels and weapon selection

### Scope
- Weapon selection metadata and custom weapon IDs.
- `sprites/weapon_*.txt` definitions and sprite-sheet references.
- Primary and secondary ammo icons, ammo pickup notifications and custom ammo names.
- Any custom crosshair/status indicator required by an actual weapon implementation.

### Guardrails
- Reuse Featureful's existing HUD protocol and metadata loader where compatible.
- Do not create a parallel HUD message protocol without proving a message is missing.
- AR2 already has original `sprites/weapon_ar2.txt` and `sprites/ar2.spr`; runtime verification of the primary/secondary ammo icons is still pending. Do not overwrite AR2 metadata while its independent worker is handling that subsystem.

Status: pending systematic HUD metadata comparison.

## 13 — Weapon events, local effects and input/viewmodel behavior

### Scope
- Audit server `PLAYBACK_EVENT` / event calls for migrated weapons and map them to client event handlers.
- Check muzzle flash, shell ejection, impact/tracer, sounds, beam/particle effects and viewmodel animation.
- Audit special input/view effects for Gravity Gun, Displacer and Grapple.

### Guardrails
- Server-created replicated entities/effects may replace a client event only when the behavior is equivalent and verified.
- Do not duplicate effects already emitted by Featureful or by a replicated entity.
- The AR2 beam and energy sphere lifecycle remain owned by the AR2 workstream; this workstream only records client-facing integration gaps and must not alter AR2 implementation files.

Status: pending event-call inventory.

## 14 — Player, monster, map-entity and Entity Tools parity audit

### Scope
- Compare Gunmod player/gameplay changes with Featureful player and game-rule hooks.
- Inventory monster/NPC damage responses, AI hooks, weapon drops and Gravity Gun interactions.
- Inventory custom map entity classnames, spawnflags, keyvalues and map compatibility.
- Port only Gunmod-specific Entity Tools extensions; Xash3D 0.21 already provides `ent_create`, `ent_fire`, `ent_info`, `ent_list` and `ent_getvars` in the engine. It also provides engine-level `sv_enttools_enable` and `sv_enttools_maxfire` controls; the Gunmod `mp_enttools_*` settings are additional game-DLL policy, not replacements for those engine safeguards.

### Entity Tools safety findings
The original Gunmod `dlls/enttools.cpp` includes ownership checks, map-entity locking, player-target restrictions, per-player creation rate accounting and a classname-pattern blacklist. These are policy extensions around the engine commands, not reasons to register duplicate engine handlers. The original `ent_dump` is the one extra game-DLL command absent from the documented Xash3D command set. The original blacklist parser has unsafe argument/bounds handling (including a write beyond the end of its 32-byte pattern array); do not copy it verbatim. Any port must validate argument count, clamp/copy strings safely, and make owner/player restrictions explicit.

### Guardrails
- Co-op remains deferred to the final phase.
- Do not reimplement engine-provided Entity Tools commands.
- Preserve existing player/death-packing changes and do not overwrite the AR2 disintegration adapter or concurrent weapon patches.
- Treat unclassified resources outside Gunmod's Android PAK as possible base-game/map/runtime dependencies until proven missing.

### Reproducible Entity Tools audit evidence
The original `dlls/enttools.cpp` registers these commands: `ent_list`, `ent_info`, `ent_fire`, `ent_create`, `ent_getvars`, and `ent_dump`. Xash3D 0.21 already provides the first five as engine Entity Tools commands, so `ent_dump` is the only additional command identified so far; the remaining port is policy and metadata:
- `mp_enttools_players`, `mp_enttools_lockmapentities`, `mp_enttools_checkowner`, `mp_enttools_enable`, `mp_enttools_maxfire`, and model validation.
- Per-player create-rate state (`flEntScore`, `flEntTime`) and blacklist behavior.
- Owner metadata and `ent_import` / `ent_chown` workflows.
- Owner-scoped garbage collection (`GC_ENTTOOLS`) and cleanup.

The upstream blacklist parser checks for too few arguments but does not return, then reads argument 4; it also writes `pattern[32]` in a 32-byte array after copying 31 bytes. The port must correct both defects rather than reproduce them.

Status: source comparison corrected; no Entity Tools/player/NPC/map implementation changes made.

## Build and validation gate

- Android ARM64 native compilation is separate from APK packaging.
- Do not run the APK packaging workflow until the complete source, client, resource, map and runtime-readiness checks are satisfied.
- A successful native compile is not proof of runtime behavior or feature parity.

### Xash3D 0.21 engine-side confirmation
The pinned Xash3D 0.21 source documents the five native commands and the `sv_enttools_enable` / `sv_enttools_maxfire` cvars. Keep these engine controls intact; the Gunmod layer must not shadow or re-register the engine command names. The engine documentation also notes that console scripting is needed for callback-driven workflows, which matters for `ent_getvars` and `ent_create` callbacks.

## 15 — Current small integration fix
- Corrected the Gunmod rules adapter's console output strings so `mp_lightstyle` usage, `ent_rungc` usage and GC summary messages emit actual newlines rather than the literal two-character escape sequence.
- Corrected lightstyle range validation to accept indices 0–255, not 256.
- This is a source-level cleanup only; it has not yet been compiled or runtime-tested.

## 16 — Weapon event and replicated-effect audit (partial, pinned Gunmod revision)

### Confirmed event-script reuse
- `dlls/big_cock.cpp` precaches `events/glock1.sc` and `events/glock2.sc`, then calls `PLAYBACK_EVENT_FULL` with those event IDs for its two firing paths.
- The pinned client already declares `EV_FireGlock1` / `EV_FireGlock2` in `cl_dll/ev_hldm.cpp`, implements them there, and registers both script paths in `cl_dll/hl/hl_events.cpp`.
- Therefore Big Cock's event path is covered by the existing Glock client handlers; a duplicate Big Cock client event handler is not justified by the source evidence.

### Server-replicated effects found in the inspected custom weapons
- `dlls/gateofbabylon.cpp`: emits a broadcast `TE_BEAMFOLLOW` temp entity; its pickup notification is a weapon-pickup message.
- `dlls/shockrifle.cpp`: sends `TE_KILLBEAM` and `TE_BEAMENTS` temp-entity messages for its beam lifecycle.
- `dlls/displacer.cpp`: sends `TE_BEAMFOLLOW`, `TE_BEAMCYLINDER`, `TE_KILLBEAM`, and `TE_BEAMENTS` messages.
- `dlls/gravgun.cpp`, `dlls/m249.cpp`, and `dlls/grapple.cpp` contain weapon-pickup notifications; no `PLAYBACK_EVENT` or `PRECACHE_EVENT` call was found in the inspected source files.
- `dlls/knife.cpp` likewise had no event playback/precache or temp-entity event calls in the inspected file.

### Port decision
Do not add client event handlers solely because a weapon has visual effects. The inspected beam/impact visuals are emitted through GoldSrc temp-entity messages and should be handled by the engine's existing temp-entity protocol. Big Cock reuses the existing Glock event scripts. A client-side implementation is only warranted if runtime testing proves a missing handler, unsupported temp-entity type, or a visual effect that was previously local-only.

### Audit limits
This is a source-call-site audit, not a runtime verification. AR2 was intentionally excluded because its energy-ball and beam lifecycle belongs to the separate AR2 workstream. No client event source was modified in this step.

## 17 — Custom weapon HUD metadata inventory (source-level)

The pinned Gunmod `dlls/customweapons.h` reserves custom weapon IDs 17–25:
- 17 `WEAPON_GRAVGUN`
- 18 `WEAPON_BIG_COCK`
- 19 `WEAPON_AR2` (excluded from this workstream)
- 20 `WEAPON_GATEOFBABYLON`
- 21 `WEAPON_M249`
- 22 `WEAPON_KNIFE`
- 23 `WEAPON_SHOCKRIFLE`
- 24 `WEAPON_DISPLACER`
- 25 `WEAPON_GRAPPLE`

### Server-side ItemInfo values confirmed
| Weapon | Ammo / max carry | Clip | Slot / position | Explicit generic sprite precache |
|---|---|---:|---|---|
| Gravity Gun | none | no clip | 0 / 3 | `sprites/weapon_gravgun.txt` |
| Big Cock | `9mm` / five times the normal 9mm cap | 14 | 1 / 3 | `sprites/weapon_big_cock.txt` |
| Gate of Babylon | none | no clip | 0 / 3 | `sprites/weapon_gateofbabylon.txt` |
| M249 | `556` / 250 | 50 | 2 / 4 | no call found in `m249.cpp` |
| Knife | none | no clip | 0 / 1 | no call found in `knife.cpp` |
| Shock Rifle | `Shocks` / 10 | no clip | 4 / 4 | no call found in `shockrifle.cpp` |
| Displacer | `uranium` / normal uranium cap | no clip | 3 / 4 | no call found in `displacer.cpp` |
| Grapple | none | grapple-specific sentinel | 0 / 2 | no call found in `grapple.cpp` |

### Port implications and limits
- Preserve the upstream numeric IDs and ItemInfo metadata when wiring these weapons into the Featureful HUD path; the ID range is part of the network/HUD contract, not merely a display preference.
- Three custom weapons explicitly call `PRECACHE_GENERIC` for their weapon sprite definition. The absence of such a call in the other inspected weapon source files is only a source-level finding; it does not prove their sprite text assets are absent or that their HUD display is broken.
- The repository's upstream source tree does not expose the runtime sprite asset directory through the inspected path, so the actual `weapon_*.txt` contents and referenced `.spr` assets remain unverified. Do not invent replacements until the packaged resource tree is inspected.
- AR2's ID 19, ammo/sprite metadata and HUD implementation remain with its dedicated workstream.

Status: source metadata inventoried; no HUD/client source or sprite resource files modified, and no runtime HUD verification performed.

## 18 — Corrected HUD resource and weapon-ID compatibility findings

This section supersedes the provisional sprite-precache inference in section 17. The earlier check only searched individual server weapon source files for `PRECACHE_GENERIC`; that was not a valid way to determine whether HUD manifests existed or whether the client could load them.

### Featureful HUD protocol confirmed
- The pinned Featureful SDK defines `MAX_WEAPONS = 64` and `WEAPON_SLOTS_HARDLIMIT = 9` in `game_shared/common_limits.h`.
- The client handles the generic `WeaponList`, `CurWeapon`, `AmmoX` and pickup messages in `cl_dll/ammo.cpp`. `MsgFunc_WeaponList` accepts weapon IDs from 0 through 63, validates slot, position and ammo indices, and registers the weapon in `WeaponsResource`.
- `WeaponsResource::LoadWeaponSprites` loads `sprites/<weapon classname>.txt` and resolves the `weapon`, `weapon_s`, `ammo` and `ammo2` entries. Thus Featureful's generic HUD path supports custom weapon manifests and secondary-ammo icons; separate per-weapon client HUD code is not inherently required.
- The pinned Gunmod Android PAK contains all eight custom manifests: `weapon_ar2.txt`, `weapon_big_cock.txt`, `weapon_displacer.txt`, `weapon_grapple.txt`, `weapon_gravgun.txt`, `weapon_knife.txt`, `weapon_m249.txt` and `weapon_shockrifle.txt`. The repository's `scripts/audit-gunmod-hud.py` validates all eight manifests and their referenced sprite sheets (70 manifest entries in total); this remains source validation, not a rendered-device test.

### Weapon-ID collision and current remapping
The upstream Gunmod `customweapons.h` assigns custom IDs 17–25. Those numeric values cannot be copied unchanged into Featureful: its pinned `game_shared/weapon_ids.h` already assigns IDs 16–30 to Grapple, Eagle, Pipewrench, M249, Displacer, Medkit, Shock Rifle, Spore Launcher, Sniper Rifle, Knife, Penguin, Uzi, Flamethrower, Nailgun and Grenade Launcher. Directly importing Gunmod's custom ID macros would collide with existing Featureful weapons and corrupt weapon registration/network HUD state.

The current integration correctly avoids that wholesale import:
- Reuses Featureful's existing compatible weapon IDs/classes for Grapple (16), M249 (19), Displacer (20), Shock Rifle (22) and Knife (25), with Gunmod behavior adapted in their existing Featureful implementations.
- Allocates new non-conflicting IDs 31–34 for Gravity Gun, AR2, Big Cock and Gate of Babylon. Patch `patches/featureful/0003-gate-of-babylon.patch` adds these IDs and registers their feature names; the earlier integration patches/scripts register the corresponding availability.
- The Featureful `WeaponList` message carries the actual Featureful ID and the generic client HUD accepts this range. Do not restore Gunmod's original 17–25 numeric assignments in the ported source.

### Remaining verification
- Verify all eight manifests and sheet dependencies on the pinned PAK with `scripts/audit-gunmod-hud.py` in a checkout with submodules initialized.
- Confirm the live server `WeaponList` messages carry the intended mapped IDs, slot/position and ammo indices for each enabled custom weapon.
- Confirm 320/640 HUD rendering, ammo2 display, selection ordering and weapon history on-device. No client source was modified in this audit step.

Status: Featureful's generic HUD protocol and the ID-remapping design are source-confirmed. No HUD source, weapon IDs or binary assets were modified here.

## 19 — Entity Tools ownership boundary check

The pinned Gunmod code distinguishes two different kinds of ownership that must not be conflated:
- Entity Tools ownership is persistent policy metadata: `enttools_data.enttools` marks an entity as created/imported through Entity Tools, and `enttools_data.ownerid` stores the owning user's stable ID. `Ent_CheckFire`, `Ent_RunGC(GC_ENTTOOLS, ...)`, `Ent_ChangeOwner` and `ent_import` rely on this metadata.
- The current port's `CBaseEntity::m_iGravGunOwner` is a transient Gravity Gun interaction marker containing a player entity index. It is cleared when the Gravity Gun releases/holsters and is not a stable user identity or Entity Tools ownership record. Reusing it for Entity Tools would cause incorrect ownership and cleanup semantics.

The upstream per-player creation-rate state (`m_ggm.flEntScore`, `m_ggm.flEntTime`) is also separate from the target's existing Gravity Gun state and has not been added to the target player class. A correct implementation needs a dedicated bounded per-player state, stable owner-ID acquisition, explicit save/restore policy for the ownership metadata, and cleanup on disconnect/entity removal.

No owner metadata or creation-rate implementation was added in this step. Do not implement owner-scoped cleanup by testing `pev->owner` or `m_iGravGunOwner`: both represent different engine/gameplay relationships and are not substitutes for the original stable owner ID. The pinned engine dispatches `ent_fire` before GameDLL `pfnClientCommand`, so the GameDLL cannot currently enforce this policy on the built-in command; see [PORTING_ENTTOOLS_DESIGN.md](PORTING_ENTTOOLS_DESIGN.md) before selecting an integration path.

## 20 — Entity Tools policy semantics (deeper source trace)

Additional inspection of the pinned `enttools.cpp` and `gravgunmod.cpp` clarifies the original policy behavior:

- `mp_enttools_checkowner = 0`: no owner-based restriction. Value 1: if the entity owner's UID currently resolves to an online player, only that player may operate on it; if the entity is marked imported/persistent state 2 but its owner is offline, operation is denied. Value 2: strict UID equality is required regardless of online status.
- `mp_enttools_lockmapentities`: blocks `ent_fire` on entities whose `enttools_data.enttools` marker is zero. This is distinct from owner matching.
- `mp_enttools_players`: independently controls whether player edicts can be targets of `ent_fire`; it does not grant permission to affect other entities.
- Blacklist entries use a classname wildcard pattern, a per-minute quota, a behavior (0 block, 1 kick, 2 ban) and an optional owner-scoped cleanup flag. The per-player score is only incremented for matching blacklist entries with a positive quota; it is not a global all-entity creation counter. The score/time pair resets after more than 60 seconds.
- New Entity Tools entities are tagged as temporary state 1 with the creator's current auth ID. `ent_import` requires a registered GGM account and changes matching entities owned by the current auth ID from state 1 to persistent state 2, replacing the owner ID with the registered UID.
- `GC_ENTTOOLS` removes only state-1 entities, optionally filtered by owner UID. It intentionally does not remove imported state-2 entities. `ent_chown` can alter the marker and owner ID based on old owner, wildcard pattern and state values.

This trace means the port cannot faithfully implement ownership with only a boolean “created by tools” marker or a single entity owner pointer. It needs the two-state lifecycle, the auth-ID-to-registered-UID import transition, and the exact GC filtering rules. The original `ent_chown` handler also prints usage on an incorrect argument count but fails to return before reading arguments; the port should validate all six arguments and return before parsing when invalid.

Status: policy semantics source-audited; no ownership, blacklist, import, chown or GC_ENTTOOLS implementation was added in this step. The engine/GameDLL dispatch boundary is now confirmed: built-in `ent_fire` bypasses GameDLL `ClientCommand`, so policy enforcement requires either an engine callback/custom engine build or a deliberate GameDLL-owned replacement. See [PORTING_ENTTOOLS_DESIGN.md](PORTING_ENTTOOLS_DESIGN.md).

## 21 — `ent_dump` compatibility blocker in Featureful save API

The upstream Gunmod implementation defines a `CDumper : CSave` and hides `WriteFields` / `WriteEntVars` to print reflected save data to the requesting client. That design does not transparently carry over to the pinned Featureful SDK:
- In Featureful `dlls/saverestore.h`, `CSave::WriteFields` and `CSave::WriteEntVars` are non-virtual member functions.
- `CBaseEntity::Save(CSave&)` in Featureful calls those methods through a `CSave&`; a derived `CDumper` method with the same name would not be dynamically dispatched.
- Therefore copying the original subclass and calling `entity->Save(dumper)` would not reproduce Gunmod's field-printing behavior. It would invoke the base save serializer instead.

A faithful port needs an intentional SDK-side extension (make the two writer hooks virtual and add a matching patch, with all server code rebuilt against the same class definition), or a separate reflection walker that obtains the entity's save descriptors without relying on virtual dispatch. Any SDK patch must be applied consistently to the server build and verified against the pinned source. The command also needs strict argument/entity-index validation rather than copying the original unchecked `CMD_ARGV(2/3)` reads.

Status: blocker identified from pinned Featureful declarations and implementation; `ent_dump` has not been implemented and no SDK ABI/source files were changed.


## 22 — First implementation pass: ent_dump on Featureful

### Implemented in source
- Added port/gunmod/enttools_dump.cpp and .h with a read-only player console command handler for ent_dump.
- The handler validates argument count, supports entity index, targetname/classname lookup and !index_serial instance checks, and avoids the original unconditional CMD_ARGV(2/3) reads.
- Added mp_enttools_enable (default off) and registered it during game initialization. ent_dump reports that Entity Tools must be enabled before dumping.
- The dumper overrides CSave::WriteFields and CSave::WriteEntVars, traversing Featureful's existing save descriptors and printing fields rather than writing a save buffer.
- Added Featureful patch 0004-enttools-dump-virtual-save.patch to make those two CSave methods virtual. This is required because CBaseEntity::Save(CSave&) invokes them through a base reference.
- Updated scripts/apply-gunmod-rules.py to add the dumper to the server target, add the port include directory, register the enable cvar, include the command header, and dispatch ent_dump from ClientCommand.
- Updated scripts/verify-upstreams.sh to apply-check and apply the new SDK patch in the ordered patch series and check the source/registration anchors.

### Important limits
- This is the first implementation pass for ent_dump, not the full Entity Tools port. ent_create, ent_fire, owner metadata, ent_chown, ent_import, blacklist quotas and GC_ENTTOOLS remain separate tasks.
- The dump output handles the Featureful field types currently used by the save descriptors; function fields are printed as addresses rather than demangled names.
- The patch changes the CSave vtable. The server game DLL must be fully rebuilt against the patched Featureful headers and sources; mixing old/new game-DLL objects is unsupported.
- No local compile, Android ARM64 compile, runtime test or APK build has been performed for this implementation pass. The ordered patch and source verification scripts are prepared but have not been executed in this chat environment.

Status: source implementation and build integration committed; compile/runtime verification pending.


## 23 — Entity Tools persistent ownership primitives

### Implemented
- scripts/apply-gunmod-rules.py now adds m_iEntToolsState and m_szEntToolsOwner[33] to CBaseEntity, and adds both to CBaseEntity::m_SaveData through DEFINE_FIELD / DEFINE_ARRAY.
- The Entity Tools metadata is distinct from m_iGravGunOwner. The latter is transient Gravity Gun interaction state and is no longer added to the base save descriptor by the integration transform.
- Added bounded owner-ID validation and independent state values: 0 ordinary/map, 1 temporary Entity Tools, 2 imported/persistent.
- Added GunmodEntTools_SetOwner, GunmodEntTools_OwnsEntity, GunmodEntTools_ChangeOwner, and GunmodEntTools_RunGC.
- ent_chown and ent_rungc are registered as server-console commands and gated by mp_enttools_enable (default off).
- ent_chown validates argument count and state values, supports * wildcard matching for classname/targetname, and bounded owner IDs. State 0 clears owner metadata.
- ent_rungc only marks state-1 entities for removal; state-2 imported entities are preserved. Optional owner filtering uses exact ID comparison.
- scripts/verify-upstreams.sh checks the new data fields, helper functions, and server command registrations.

### Not yet implemented / verified
- GGM account registration and ent_import are not available in the current Featureful integration. We must not silently substitute a raw Steam auth ID and claim it is equivalent to the upstream registered UID.
- Automatic ownership assignment for engine-native ent_create is not wired because the engine command does not currently pass creator identity to this game-DLL layer.
- mp_enttools_checkowner, mp_enttools_lockmapentities, and mp_enttools_players policy enforcement is not yet connected to engine ent_fire; those engine commands already exist and must not be shadow-registered.
- No local compile, Android ARM64 compile, runtime test, or APK build has been performed. The transform and verification scripts have been updated but not executed in this environment.

Status: persistent metadata and server-side ownership/GC primitives committed; end-to-end creation/import/fire ownership remains pending.



## 24 — Upstream GGM identity and ent_import dependency audit

### Confirmed upstream identity model
- The pinned Gunmod implementation does not treat the engine authentication ID as the registered account UID. GGM keeps separate registered-account state (`GGMPlayerState::szUID`, `fRegistered`) and a login mapping (`GGMLogin`) that associates the current authentication identity/name with that account state.
- `GGM_GetAuthID(CBasePlayer*)` supplies the current engine authentication identity; `GGM_GetPlayerID(edict_t*)` supplies the identity used by Entity Tools ownership checks. `GGM_PlayerByID` is used to determine whether an owner is currently online.
- Upstream `ent_import` is accepted only when the player has a GGM state with `fRegistered == true`. It calls `Ent_ChangeOwner(GGM_GetAuthID(player), NULL, pState->szUID, 1, 2)`: only state-1 entities associated with the current auth identity are promoted to state 2 and assigned the registered account UID.
- Upstream `ent_create` first marks a created entity state 1; it promotes it to state 2 only when the creator has a registered GGM account. The owner ID is the GGM player identity, not an arbitrary client-provided string.

### Porting consequence
- The current Featureful port has no GGM account store/login subsystem or `m_ggm` player data. A repository search found no `m_ggm` references in the current integration. Therefore the original `ent_import` semantics cannot be implemented correctly by simply copying the command.
- Do not use a raw Steam/auth ID as a substitute for a registered UID, and do not allow a client to submit an arbitrary UID to promote entities. Either port the GGM account/registration layer as a separate dependency, or introduce a server-controlled identity-provider interface with an explicit authenticated/registered result before implementing import.
- The upstream create ownership block contains a likely typo: `if (plid);` has an empty statement, so the following `strcpy` executes unconditionally. The port must use bounded copying and reject a missing/invalid owner identity.
- The upstream blacklist implementation was also rechecked: its argument-count guard fails to return, and it writes `pattern[32]` into a 32-byte array. These defects must not be copied. Rate accounting is per player and only advances for matching blacklist patterns with a positive per-minute limit; it is not a global entity creation counter.

### Status
Identity dependency is now source-audited. `ent_import`, automatic creator ownership, and blacklist quota enforcement remain unimplemented; no substitute identity semantics have been introduced.


## 25 — Pinned Xash3D 0.21 Entity Tools execution boundary

### Engine call path confirmed at pinned Xash3D commit
- In `engine/server/sv_client.c`, the engine owns the `enttoolscmds[]` table and directly dispatches `ent_fire` to static `SV_EntFire_f` before it calls the game DLL's `pfnClientCommand` fallback.
- The same engine-owned table directly dispatches `ent_create` to `SV_EntCreate_f`. The engine creates the edict, applies keyvalues, assigns a generated targetname when needed, calls spawn/think, and sends the entity information to the client.
- Consequently, adding checks only to Featureful's `CBasePlayer::ClientCommand` / `GunmodEntTools_ClientCommand` cannot protect the native `ent_fire` or observe the native `ent_create` creator. Those commands are consumed by the engine before the game-DLL command dispatcher.
- The native `SV_EntFire_f` loops over matching entities and directly mutates entvars or invokes game-DLL Touch/Use/KeyValue callbacks. There is no existing per-entity GameDLL authorization callback in this loop.
- The native `SV_EntCreate_f` has access to `sv_client_t *cl` and the newly created edict, but no callback exposes the creator identity to the game DLL as Entity Tools metadata.

### Consequence for this mod-only repository
- A pure Featureful game-DLL patch cannot faithfully enforce `mp_enttools_checkowner`, `mp_enttools_lockmapentities`, or `mp_enttools_players` on the existing `ent_fire` command.
- A pure game-DLL patch also cannot automatically tag entities created by the engine-native `ent_create` with state/owner metadata.
- Do not register a duplicate `ent_fire` / `ent_create` command in the game DLL and claim it overrides the engine implementation. Do not overload `pev->owner` or Gravity Gun ownership fields as a shortcut; those fields have unrelated gameplay semantics.
- Correct full parity requires a coordinated Xash3D engine extension (a versioned, optional GameDLL authorization/creator callback, or an engine-side policy implementation) and a Featureful GameDLL implementation compiled against that extension. The runtime engine binary must include the extension; the current mod build alone does not replace the installed Xash3D engine.
- Until that engine extension is deliberately added and the matching runtime is built, the existing safe server-console `ent_chown` / `ent_rungc` primitives remain available, while native client `ent_fire` owner policy and native `ent_create` ownership remain explicitly unsupported.

### Verification evidence
The pinned engine source was inspected at `3372becffbaa5ed0cf004c153a3b8f3eca9f3f42`: `enttoolscmds[]` maps `ent_create` and `ent_fire` directly to `SV_EntCreate_f` / `SV_EntFire_f`; `SV_ExecuteClientCommand` searches that table before the `pfnClientCommand` fallback. This is a source-level call-path audit only; no engine patch, native compile, or runtime test was performed.

Status: native-command boundary confirmed; full policy parity requires coordinated engine work and a rebuilt engine runtime.


## 26 — Entity Tools ent_fire authorization policy core

### Implemented
- Added `GunmodEntTools_CanFireEntity` as a standalone GameDLL policy function, with inputs for caller owner ID, whether the target's recorded owner is online, `mp_enttools_checkowner` mode, map-entity lock, and player-target permission.
- The helper reproduces the upstream policy order: reject player targets when disabled; reject state-0 map entities when map locking is enabled; mode 0 permits remaining targets; mode 1 requires an exact caller/owner match when the owner is online and rejects offline state-2 imported entities; mode 2 requires exact owner equality.
- Invalid target pointers, invalid entity states, and unknown owner modes fail closed.
- Added declarations and static source-verification checks for the helper.

### Important integration boundary
- This helper is deliberately not called by native `ent_fire`: the pinned Xash3D engine consumes that command in `SV_EntFire_f` before GameDLL `pfnClientCommand`. Calling the helper only from Featureful ClientCommand would not protect the native command.
- The helper is a reusable policy core for a future coordinated engine callback/extension. It does not itself make the native command secure or complete.
- No GGM online-owner lookup is available in this port yet; the caller of the helper must supply the result from a trusted server-side identity provider. No client-supplied owner UID is trusted.
- No compile, CI, engine rebuild, or runtime test has been performed for this addition.

Status: policy semantics implemented as a standalone helper; engine callback and trusted identity integration remain pending.


## 27 — Entity Tools policy helper ARM64 compile follow-up

- The shared ARM64 native build recorded in the latest weapon compilation review stopped in `port/gunmod/enttools_dump.cpp` because `GunmodEntTools_CanFireEntity(const CBaseEntity*)` called Featureful's non-const `CBaseEntity::edict()` accessor.
- Updated the helper to obtain the accessor through a local non-const view after receiving the const policy input. The helper still performs read-only policy evaluation; no entity fields are modified.
- The changed source was fetched again after the GitHub commit and the replacement was confirmed in the default branch.
- The subsequent ARM64 native-only workflow for commit e11f62221caf7df955ae94d06ffb423908571fef completed successfully (run 48317726094). Both libhl_android_arm64.so and libclient_android_arm64.so compiled, passed AArch64 ELF verification and were uploaded as artifact 16292009018. No device runtime test was performed.

Status: const-accessor source error corrected and ARM64 compile-verified.


## 28 — Gravity Gun held-entity owner save-state lifecycle

- Rechecked the coordinated save-state work in commit 738d29ea26 and the Gravity Gun implementation. CGravGun saves its held-entity EHANDLE and active grab stage; m_iGravGunOwner on the held CBaseEntity must be saved with them so the restored held-entity relationship remains coherent.
- The field is transient during ordinary gameplay, but it is intentionally serialized as part of an in-progress save/restore transaction. The integration patch comment now describes that lifecycle accurately.
- The CBaseEntity save transform must therefore include m_iGravGunOwner, m_iEntToolsState and m_szEntToolsOwner. Removing m_iGravGunOwner would break the existing Gravity Gun save-state contract and fail the established source-verification assertion.
- Removed the incorrect negative verification guard added during the latest review; the existing positive assertion that m_iGravGunOwner is serialized remains authoritative.

Status: Gravity Gun held-entity owner and persistent Entity Tools metadata are both included in CBaseEntity save data; temporary beam/sprite pointers remain excluded and are recreated after restore.


## 29 — Restore mp_gravgun_players cvar registration

- The pinned Gunmod player implementation overrides CBasePlayer::TouchGravGun: stage 3 always returns the release/push speed (200), while earlier grab stages return 200 only when mp_gravgun_players is nonzero.
- The coordinated Featureful patch 0001 already contains the matching CBasePlayer override and the monster/item/weapon TouchGravGun hooks. No duplicate player method or new override was necessary.
- The original cvar was registered by GGM_RegisterCVars, which is not part of the current port. Added mp_gravgun_players with the original default 0 to port/gunmod/gunmod_rules.cpp and registered it in GunmodRules_RegisterCVars, restoring the control without importing the unrelated GGM subsystem.
- Added source-verification checks for the cvar declaration, registration, and the patched player hook's CVAR_GET_FLOAT lookup.

Status: player-grab permission cvar is now registered; default behavior remains unable to grab players, while stage-3 release interaction remains enabled as in Gunmod.


## 30 — Restore Snark Gravity Gun owner/lifetime interaction

- The pinned Gunmod CSqueakGrenade::TouchGravGun override does more than inherit the small-monster grab speed: on stage 2 it switches to WSQUEAK_IDLE1, refreshes m_flDie to current time + 30 seconds, assigns m_hOwner to the Gravity Gun attacker, and returns 700.
- Featureful's CSqueakGrenade inherits CBaseMonster's generic size-gated hook, which returns 700 for the Snark but does not reproduce the stage-2 sequence, owner assignment, or lifetime reset.
- Added an idempotent source transform for Featureful dlls/squeakgrenade.cpp that restores those Snark-specific effects and safely rejects a null attacker.
- Added static verification for the transform registration and owner/lifetime reset. The ARM64 native-only workflow for commit 8852be916cb2c2769937688b317aa8e3c9beb3c1 completed successfully (run 48318643861); both game libraries were uploaded as artifact 16294250563. Runtime Snark behavior remains untested.

Status: Snark Gravity Gun interaction is source-implemented and ARM64 compile-verified; device interaction remains untested.


## 31 — Complete additional native Gravity Gun entity hooks

- The pinned Gunmod sources define distinct TouchGravGun behavior for CGrenade, CRpgRocket, CWeaponBox and CCrossbowBolt. Featureful previously inherited only CBaseMonster's generic 700-speed hook for grenades/rockets, while weapon boxes and crossbow bolts inherited the no-op CBaseEntity hook.
- Added CGrenade owner assignment and 1000 throw speed; CRpgRocket owner assignment plus attacker-view orientation on release; CWeaponBox bounce/gravity/framerate setup and 200 speed; and CCrossbowBolt flight/touch/think reset plus attacker-view orientation on release and 2000 speed.
- The existing Shock Beam transform already restores the Shock Rifle projectile's owner assignment, release angular velocity and 2000 speed. The existing CBaseMonster, player, item, weapon/ammo, breakable, hornet and prop hooks remain in place; the Snark-specific owner/lifetime hook was added in section 30.
- Added static checks for all four new transform functions and their source registration. The ARM64 native-only workflow for commit 7558314b7441facc038a3f7bf07bb4f232bd057d completed successfully (run 48320320662). Both libhl_android_arm64.so and libclient_android_arm64.so compiled, passed AArch64 ELF verification and were uploaded as artifact 16294456990. Device interaction behavior remains untested.

Status: grenade, RPG rocket, weapon box and crossbow bolt Gravity Gun hooks are source-implemented and ARM64 compile-verified; runtime interaction tests remain.


## 32 — Restore optional player semiclipping and stuck-crouch behavior

- The pinned Gunmod player code uses mp_unduck to detect a blocked standing hull while the player requests duck without jumping, then restores the duck view offset/hull and invokes FixPlayerCrouchStuck.
- Gunmod mp_semclip temporarily changes all player SOLID_SLIDEBOX entities to SOLID_NOT after player contact, keeps the window open for 0.5 seconds, and restores collision boxes in PostThink. The upstream PostThink loop excludes the last client index; the port uses an inclusive maxClients bound.
- Added mp_unduck and mp_semclip as server cvars with original default 0, added the server-only CBasePlayer::Touch override, and transformed Featureful PreThink/PostThink to restore the optional behavior. The Touch declaration is guarded by CLIENT_DLL because the client library does not link the server player.cpp implementation.
- The ARM64 native-only workflow for commit 32f8993a616a6824c22790a2d9ff2b30d1572749 completed successfully (run 48322552592, run number 270). Both game libraries passed AArch64 ELF verification and were uploaded as artifact 16296380488. Runtime collision and crouch tests remain pending.

Status: optional mp_unduck/mp_semclip behavior is source-implemented and ARM64 compile-verified; device gameplay behavior remains untested.


## 33 — Entity dump field-type switch warning cleanup

- The ARM64 compiler warned that the inner FIELD_CLASSPTR/FIELD_EVARS/FIELD_EDICT/FIELD_ENTITY/FIELD_EHANDLE switch did not enumerate unrelated FIELD_TYPE values. Added an explicit default branch; unsupported pointer-like field kinds remain safely ignored rather than being interpreted with the wrong layout.
- Source verification passed, and the ARM64 native-only workflow for commit ddba6e7a0cf9b2c08362fb087be29534e20fccdd completed successfully (run 48323396602, run number 272). Both game libraries passed AArch64 ELF verification and were uploaded as artifact 16295865533.

Status: Entity dump switch warning cleanup is ARM64 compile-verified; device testing remains pending.


## 34 — Port the two remaining active Gunmod map entities

- The exact-classname inventory identified two active Gunmod registrations missing from the Featureful/port tree: `func_megacharge` in `dlls/h_battery.cpp` and `func_teleport_button` in `dlls/buttons.cpp`. Both are now integrated through deterministic Featureful source transforms; no upstream pinned files are modified.
- `func_megacharge` derives from Featureful's `CRecharge`/`CWallCharger`, preserving the native charger spawn, precache, keyvalue and save infrastructure while overriding Use to match Gunmod's custom behavior: suit-only activation, deny-sound throttling, +50 health to 100 before +50 armor to 200, five juice per successful increment, 0.1-second charge cadence and the original startup/loop sounds.
- `func_teleport_button` derives from Featureful's in-file `CBaseButton`, reuses its spawn/precache/keyvalue setup, and restores Gunmod's custom button activation and return semantics. At the top position it resolves the target, calls `UTIL_CleanSpawnPoint`, adjusts player origin by hull mins, clears `FL_ONGROUND`, teleports the activator, applies target angles/view angles and sets `fixangle`.
- Added source-verification assertions for both transforms, their classname registrations and the teleport spawn-point cleanup call. No ARM64 build or runtime map test has yet validated these new transforms.

Status: both previously unmatched active map-entity classes now have source adapters; compile, map keyvalue/spawnflag parity and runtime testing remain pending.
