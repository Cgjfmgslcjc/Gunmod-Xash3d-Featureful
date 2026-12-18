# Gunmod porting coverage matrix

This document tracks **feature/source coverage**, not APK packaging. The reference is the pinned Gunmod snapshot `nillerusr/gunmod@efc110d0e90d4dc3cebcfdcc3cdecc399cbdd7d1`. The inventory below is cross-checked against its Android server/client source lists, custom weapon IDs, and Gunmod's weapon/ammo allow-list.

Legend:
- **Ported (partial)**: an adapted implementation exists, but parity or client integration is not yet proven.
- **Not ported**: no corresponding integration implementation has been identified in this repository.
- **Needs audit**: Featureful may already provide an equivalent; it still needs a behavior-by-behavior comparison against Gunmod rather than assuming equivalence.

## Latest shared ARM64 validation

**Latest validated source commit:** `fcf4b97c3064dc7e72bb11e772e15669754d149e` on `main`.

- [Android port source verification](https://github.com/Cgjfmgslcjc/Gunmod-Xash3d-Featureful/actions/runs/50269083595): passed.
- [ARM64 native libraries](https://github.com/Cgjfmgslcjc/Gunmod-Xash3d-Featureful/actions/runs/50269083579): passed; both server and client libraries were collected and verified as AArch64 ELF.
- [ARM64 APK packaging](https://github.com/Cgjfmgslcjc/Gunmod-Xash3d-Featureful/actions/runs/50269083774): passed; APK artifact uploaded.

The APK archive and its two native libraries were independently inspected after download. The APK ZIP integrity check passed; `libhl_android_arm64.so` and `libclient_android_arm64.so` are both ELF64/AArch64 shared libraries targeting Android 21. This is a successful build/package validation, **not** an on-device gameplay test. Co-op pickup synchronization, checkpoint Save/Restore, map transitions, Semiclip and NPC behavior remain unverified in live multiplayer.

The APK intentionally does **not** bundle `extra.pak`. Runtime resource installation was removed from the launcher workflow; the APK contains the native libraries and launcher application only. Base-game and Gunmod assets therefore remain external runtime dependencies and must be supplied separately where required.

## Custom weapons

| Gunmod weapon | Source / class | Current status | Missing work |
|---|---|---|---|
| Gravity Gun | `port/gunmod/gravgun.cpp` | Gunmod-exclusive weapon compiled through the external extension overlay; custom interaction dispatch is implemented inside Gunmod code, with no `CBaseEntity::TouchGravGun` virtual hook or Featureful player/base-class edits. Held-entity owner marker uses `pev->iuser4`. | Explicit extension handlers cover `prop`, `ar2grenade` and `gateofbabylon_bolt`, plus generic physics/player/monster handling. The Gate bolt bridge calls its existing `TouchGravGun` method without adding SDK virtual hooks. Native Featureful projectiles and other entity classes do not yet have full original Gunmod-specific behavior. No AddToFullPack prediction patch; verify grab/push, release, save/load and multiplayer behavior. |
| AR2 | `port/gunmod/ar2.cpp`, `ar2ball.cpp`, `ar2ball.h` | Original `weapon_ar2`, `ar2grenade`, `ammo_ar2` and `ammo_ar2_altfire` classnames are preserved. The weapon, energy-ball and ammo implementations are compiled into the server DLL only; the Featureful client target is not extended. AR2 direct hits now reproduce Gunmod's short-lived glow-shell gib treatment by styling only the gibs created by that hit, entirely in the extension layer. Direct-hit damage attribution also matches the original split: player owner as TraceAttack inflictor/attacker, energy sphere as multi-damage inflictor. | ARM64 server/client build passed after the client registration and disintegration changes. Primary/secondary fire, ammo pickup, fuse, blast, gravgun interactions and disintegration visuals still require in-game device validation. Player death inventory behavior and the optional `mp_ar2_mp5` ammo mode are not yet ported. |
| Big Cock | `port/gunmod/big_cock.cpp` | Gunmod-exclusive configurable weapon compiled into the server DLL only. Custom ID is defined in the extension header; no Gunmod source is attached to the client target. | Featureful's generic configurable event path is reused. Verify stock-client weapon selection, HUD, firing, tracer count, viewmodel body, shell presentation and reload cadence in-game. |
| Gate of Babylon | `port/gunmod/gateofbabylon.cpp` | Gunmod-exclusive weapon and portal/projectile entities. The original classname `weapon_gateofbabylon` is preserved; its runtime slot is 35 because original Gunmod slot 20 collides with Featureful's native Displacer; no Featureful weapon registry patch is applied. | Seven portal entities, following/hide behavior, bolt collision/damage/effects and save/restore remain subject to runtime verification. Gate bolt Gravity Gun special handling is now connected through the extension dispatcher; native Featureful projectile coverage and multiplayer client visibility remain incomplete. |
| M249 | `upstream/halflife-featureful/dlls/m249.cpp` | Reuse the native Featureful implementation. No duplicate file under `port/gunmod/`; no Gunmod source adapter or SDK modification. | Featureful behavior is intentionally retained, including its ammo, recoil, timing and animation values. Verify map pickup, HUD, firing and reload in-game. Gunmod-only balance differences are not reintroduced under the immutable-SDK rule. |
| Knife | `upstream/halflife-featureful/dlls/knife.cpp` | Reuse the native Featureful implementation unchanged; no duplicate weapon source and no SDK patch. | Verify hit hull, damage, attack timing, animations and decals in-game. Gunmod-only differences are intentionally not overlaid. |
| Shock Rifle | `upstream/halflife-featureful/dlls/shockrifle.cpp`, `shockbeam.cpp` | Reuse native Featureful weapon and projectile sources unchanged; no duplicate or Gunmod adapter. | Verify water behavior, multiplayer, save/restore, projectile collision and visual timing in-game. Gunmod-only differences are intentionally not overlaid. |
| Displacer | `upstream/halflife-featureful/dlls/displacer.cpp`, `displacerball.cpp` | Reuse native Featureful implementation unchanged. No Gunmod-specific source transformation, owner hook, speed override or trail injection is applied. | Verify teleport, projectile behavior, damage/effects and client event playback in-game. Gunmod-only differences are intentionally not overlaid. |
| Grapple | `upstream/halflife-featureful/dlls/grapple.cpp`, `grapple_tonguetip.h` | Reuse native Featureful implementation unchanged; no duplicate or SDK adapter. | Verify target categories, hook attachment, pull/release, multiplayer and save/load in-game. Gunmod-only target-list differences are intentionally not overlaid. |

## Other Gunmod-specific server/shared systems

| System / source | Current status | Missing work |
|---|---|---|
| Physics props | Gunmod-owned `CProp` implementation is compiled from the extension layer. It keeps its own save table and property/impact behavior. | Verify map keyvalues, shape/material handling, break/respawn, damage, save/load and collisions in-game. Gravity Gun calls the prop's extension method directly; no base-class virtual hook is added. |
| Gunmod weapon/ammo rules | `gunmod_rules.cpp` remains extension-owned. A narrow generic `GameDLL_ExtensionImpulse101(CBasePlayer*)` callback now runs inside Featureful's `impulse 101` path and supplies the Gunmod-exclusive Gravity Gun, AR2 and Big Cock plus their ammo. The build applies this callback through a temporary `player.cpp` edit and restores the exact pinned SDK file before the integrity check. | Verify weapon pickup, client WeaponList/HUD and ammo on-device. The non-Co-op multiplayer spawn hook now invokes the existing Gunmod weapon/ammo allow-list helper and suppresses Featureful's duplicate default loadout. Verify the starting inventory in-game; allow-list entries for Featureful-native weapons still depend on Featureful's own weapon-enable settings. |
| Co-op rules | Implemented on `main`: weapon, item and ammo pickups are shared with connected living teammates through temporary Featureful server callbacks. A bounded shared-weapon list is restored on Co-op spawn and after Featureful's native `keepinventory` transition restore. Added configurable `mp_coop_checkpoints` (default `1`), plus `coop_checkpoint`, `coop_checkpoint_list` and `coop_loadcheckpoint <index>`; dead players can queue a checkpoint for their next spawn. Checkpoints are stored in a server entity with native save/restore fields and across-transition handling. `mp_semclip` now uses Featureful's server collision callback; the stock client receives no Gunmod source additions. | Checkpoint save/load and landmark transition behavior still need runtime tests. No checkpoint selection menu or vote/pause subsystem yet. The server-side `mp_coop_noangry` option suppresses talk-monster provocation from player damage. Featureful's native `keepinventory` remains responsible for player weapons, clips, ammo, health and armor across map transitions; death respawns currently restore the shared weapon set and checkpoint position, not consumable ammo. |
| Entity Tools | Reuse Xash3D FWGS 0.21 native Entity Tools. | No duplicate GameDLL command handlers or ownership system will be added. |
| Unpredicted weapon base | No duplicate base class. Unique Gunmod weapons opt out of decrement/prediction in their own extension classes; native Featureful weapons keep upstream behavior. | Verify client/server state and weapon switching for the custom weapons. |
| Flying crowbar | The Gunmod projectile entity is extension-owned and compiled. | The native Featureful crowbar is not patched; the original secondary-attack input that creates the projectile is therefore not yet connected. |
| Bottle | Gunmod bottle entity is compiled. Sitting state is stored in the player's `pev->iuser3`, avoiding a new member in Featureful's player class. | Verify sit detection, physics, breakage, effects and map behavior. |
| Timed Gunmod grenade | `gmgrenade.cpp` / `gmgrenade.h` are extension-owned. | Verify fuse, bounce, damage, explosion, water behavior, save/restore and Gravity Gun handling. |
| Player/gameplay changes | No Featureful player header or implementation is modified. | Gunmod-specific stuck-crouch recovery, semiclipping, spawn inventory and death-packing behavior remain unported unless they can be expressed entirely through extension-owned entities or existing callbacks. |
| Monster/NPC changes | No Featureful monster/player class hooks are injected. | Gunmod-specific NPC ownership, special Gravity Gun handling, AI and death effects remain incomplete. |
| Map entities and keyvalues | Only Gunmod-exclusive entities in the extension directory are added. Existing Featureful map entities are reused unchanged. | Complete the classname/keyvalue inventory and add missing entities only where they are not already supplied by Featureful or Xash3D. |

## Featureful SDK immutability and weapon reuse

The following weapons are provided by the pinned Featureful SDK and are used directly: M249, Knife, Shock Rifle, Displacer and Grapple. Their original Featureful source files are not copied, patched or parameter-transformed. Their Gunmod-specific differences are intentionally not applied.

Gunmod-exclusive weapons are compiled as extension sources: Gravity Gun, AR2, Big Cock and Gate of Babylon. Their original `weapon_...` classnames are preserved. Runtime weapon-info slots are allocated from Featureful's unused 32-47 range in `port/gunmod/gunmod_weapon_ids.h`, not in Featureful's `game_shared/weapon_ids.h`; original Gunmod numeric IDs 17-20 collide with Featureful's native Eagle, Pipewrench, M249 and Displacer, while slot 31 is reserved for the suit. The CMake overlay attaches extension translation units after Featureful has created its native targets.

## Client DLL, prediction and HUD

| Area | Current status | Missing work |
|---|---|---|
| Native weapon client code | The pinned Featureful client library and its source target remain unchanged. | Verify the stock client can display and operate Gunmod weapons using server-side weapon registration and standard network state. |
| Custom weapon client code | No Gunmod client translation units are compiled. Custom weapon gameplay, entity registration and input handling are server-side. | Verify stock-client weapon selection, HUD, viewmodel and firing behavior; any gaps must be solved through server-side protocol-compatible behavior. |
| AR2 / Gravity Gun / Gate client effects | Projectiles, portal entities, damage and gameplay effects are created by the server; no Gunmod client effects are injected. | Verify standard replicated effects and HUD/ammo display with the untouched Featureful client. |
| Prediction | Jump Kit movement and Semiclip rules are server-authoritative; the client DLL and shared client prediction code remain unchanged. | Verify server correction, latency and collision behavior on-device. |
| HUD assets | Custom Gunmod HUD manifests and sprite sheets are audited and packaged from the pinned Gunmod Android asset set. | Verify actual icon and ammo rendering on-device. |

## Asset and packaging coverage

| Area | Current status | Missing work |
|---|---|---|
| Original Gunmod asset source | Present as pinned submodule | Source is `upstream/gunmod/android/pak/` at the pinned Gunmod commit; keep binary assets out of the public integration repo |
| Gunmod Android asset inventory | Initial inventory and HUD manifest validation verified | The pinned source contains 103 files (about 9.89 MB). `scripts/audit-gunmod-assets.py` scans literal model/sound/sprite/map-style references and classifies non-PAK references as unclassified; `scripts/audit-gunmod-hud.py` validates all nine custom weapon HUD manifests and sprite-sheet dependencies |
| Runtime asset delivery | APK packaging intentionally excludes `extra.pak`; launcher no longer installs a data pack or blocks startup on resource installation | Gunmod runtime assets remain an external dependency and are not present in the current APK. If a future distribution requires a self-contained resource bundle, it must be designed as a separate optional delivery path rather than restoring a mandatory launcher install step |
| Base-game assets | External dependency | Valve/Half-Life base-game assets are not part of Gunmod's Android PAK and must be supplied by the installed base game |
| Map/config assets | Pinned repository inventory completed; no map/config bundle found | The pinned Gunmod tree contains no shipped `.bsp`, `.res`, `.wad`, `.nav` or standalone map/config payloads. Maps and map-specific configs are external inputs; continue auditing entity classnames, spawnflags, keyvalues and runtime dependencies for separately supplied maps |

## Source-list finding

The pinned Gunmod Android source includes both weapons and gameplay systems that are already implemented by Featureful. The integration now classifies the shared weapons as upstream-native rather than porting them a second time:

- Featureful-native and reused unchanged: M249, Knife, Shock Rifle, Displacer and Grapple.
- Gunmod-exclusive weapons retained in the extension layer: Gravity Gun, AR2, Big Cock and Gate of Babylon.
- Gunmod-exclusive entities/systems retained in the extension layer: physics prop, bottle, flying-crowbar projectile and timed Gunmod grenade.

The old broad build-time patch series and weapon-specific source-rewriting adapters have been removed. The external CMake overlay attaches Gunmod gameplay translation units to the Featureful server target only; it does not add sources, include paths or compile definitions to the client target. The client-facing portions of shared SDK files are excluded with `#ifndef CLIENT_DLL`, leaving the stock client's compiled gameplay path unchanged. Server callbacks for weapon registration, Co-op, world precache, player restore, Semiclip and NPC provocation are inserted temporarily during the build, then the exact upstream files are restored before the SDK cleanliness check. No persistent Featureful submodule change is retained.

## Completion criteria

A feature is only marked complete when all applicable items are verified:
1. Server gameplay and entity registration match the pinned Gunmod behavior.
2. Client weapon state, prediction, events and visual effects are implemented or deliberately replaced with a tested Featureful equivalent.
3. HUD, ammo, weapon selection, input and viewmodel behavior are covered.
4. Every required asset/config/map dependency is inventoried and has a reproducible delivery path.
5. Save/restore, multiplayer/co-op, death/respawn and edge cases are checked where relevant.
6. Co-op-specific checks are required only in the final Co-op phase; they are not a prerequisite for completing the preceding port stages.
7. Source-level checks and native compilation pass; runtime testing is recorded separately.

The current staged server/client slice—including prop/Gravity Gun, AR2, M249, Knife, Shock Rifle, Displacer/Beam Gravity Gun hooks, Gunmod rules, Big Cock shared configurable-weapon parameters, Flying Crowbar and Bottle implementations—passed Android arm64-v8a native compilation in run `47841437566` (commit `d116ab7a`). The workflow verified both `libhl_android_arm64.so` and `libclient_android_arm64.so` as AArch64 and uploaded them as artifact `16069176986`. This is only a native compile result, not proof of runtime behavior or full Gunmod parity. The supplied `engine.log` records missing Gunmod models and sounds and a SIGSEGV at address 0x0 during renderer setup; it does not contain a native backtrace, so the exact crash site is not established. The game-directory warning is expected: Xash3D automatically falls back to `valve`, so it is not treated as a fault or crash cause. The original pinned Gunmod Android PAK has now been inventoried and a build-time `extras.pak` packaging/extraction path has been implemented, but it has not yet been built into an APK or runtime-tested. **APK packaging is paused**: the Android workflow is manual-only and must not be run until the porting matrix and runtime checks are ready. A successful native build alone is not a feature-completion signal.


## Latest validation update — 2026-12-08

The latest ARM64 native-only build passed for code commit `42a9fe1384fbdc74cde01847a512ac927ed2bff1` (GitHub Actions run `48112579875`, run 196). ARM64 native compilation, collection/ELF verification and artifact upload all succeeded. The downloaded artifact was independently inspected and contains exactly:
- `libhl_android_arm64.so` — ELF64, AArch64, Android 21 / NDK r26b; SHA-256 `e8d5b524c86ff2dd6275289122f0199a4006a6380085ad33f367cedb037398d5`.
- `libclient_android_arm64.so` — ELF64, AArch64, Android 21 / NDK r26b; SHA-256 `e9c4865ae867fca02ac7808a01211f7795a34f9fa5cdb31ad3e60086acdaef7d`.

Artifact: `gunmod-native-arm64-42a9fe1384fbdc74cde01847a512ac927ed2bff1` (ID `16190173956`; expires 2026-12-22). This confirms a reproducible ARM64 server/client native build for the current code snapshot. It does **not** mean an APK was assembled or that the libraries have been loaded by Xash3D on a device. Client HUD rendering, weapon behavior, map compatibility, save/restore and multiplayer remain runtime validation items. APK packaging remains paused.


## Latest validation update — 2026-12-12

The `rewrite/gunmod-runtime-layer` branch adds generic Featureful impulse-101 and non-Co-op spawn-loadout callbacks without permanently changing the pinned SDK submodule. The build backs up `dlls/player.cpp` and `dlls/multiplay_gamerules.cpp`, applies the callbacks only in the build worktree, and restores both exact files before checking SDK cleanliness. The Gunmod callback gives only Gunmod-owned weapons (Gravity Gun, AR2 and Big Cock) and tops up their ammo to the same one-fifth carry-cap policy used by Featureful; Featureful-native weapons remain controlled by the original enable registry. This change is source-level until the ARM64 build and in-game impulse-101 test pass.

PR #27 merged AR2 weapon registration into both server and client DLLs (commit `fa86240ec68fdff92acf315b789eb76f66e0dacb`). The Android ARM64 native build passed for source commit `b43423bf6336fff9dce170eb753bf31794620085` (run `48916495243`); source verification also passed (run `48916531072`).

PR #28 then added extension-only AR2 disintegration visuals (merge commit `218205bc11533e0e84d86cfd1dfcf9a5b3adee5b`). The implementation snapshots existing gib entities around the AR2 direct-hit damage call and applies Gunmod's glow-shell/translucent/fade behavior only to newly spawned gibs from that hit. It does not modify Featureful's shared monster death or gib code. ARM64 native compilation, AArch64 ELF verification and artifact upload passed for source commit `34f92846a34ed017ca88699525bf355a5bf1e284` (run `48919293722`, artifact `16592267617`, 31,052,804 bytes, expires 2026-12-26). Source verification passed (run `48919363343`). This is a source/build validation only; AR2 gameplay and visual behavior still require device testing.


PR #29 merged the original AR2 direct-hit attribution sequence into `main` (merge commit `f2f236f818f7cd31f92520c34ad955f59c82c2e2`). It uses the owner for the trace inflictor/attacker and the energy sphere as the multi-damage inflictor, matching the pinned original Gunmod call sequence. ARM64 native compilation, AArch64 ELF verification and artifact upload passed for source commit `fc9456624731614692c4dc26e2bfbc254915d541` (run `48920074206`, artifact `16591899318`, 31,053,046 bytes, expires 2026-12-26); source verification passed (run `48920116529`). Device-level damage attribution and disintegration visuals remain untested.


PR #30 merged the `mp_gunmod` availability gate for the four Gunmod-exclusive weapons into `main` (merge commit `b8819f3890dbfcaf3bcad7823bc594c16f710c6d`). The server registers the extension CVar before the configurable weapon precache check and skips these four custom weapons when disabled. Featureful-native weapons reused by the port are not affected. ARM64 native compilation, AArch64 ELF verification and artifact upload passed for source commit `a6dadc050d63e13284654742927f999d351896b5` (run `48920814938`, artifact `16593635309`, 31,053,394 bytes, expires 2026-12-26); source verification passed (run `48920818705`). Server-config timing and actual disabled/enabled map behavior still require runtime testing.


## Gravity Gun follow-up — 2026-12-12

PR #31 connects the Gate of Babylon bolt to the Gravity Gun through an extension-owned bridge and fixes pull-in cancellation, charge-state release, stale target cleanup and a weapon-origin debug mutation. A follow-up guard now clears `pev->iuser4` only when it still contains the current holder's player index; this protects another holder's marker if ownership has changed. ARM64 native compilation and source verification passed for the branch head before this final marker-guard commit; rerun both checks for the latest head. These results do not verify runtime multiplayer visibility, prediction, save/restore or device behavior.


## Co-op and thrown-crowbar test slice — 2026-12-12

The test launcher now starts with Featureful's existing co-op mode flags (`+deathmatch 1 +coop 1 +mp_friendlyfire 0`). This reuses the pinned SDK's native co-op rules: `info_player_coop` spawn selection, teammate relationship checks, monsters and native respawn. It is a basic co-op smoke-test configuration only; Gunmod's custom checkpoint/transition/save-vote subsystem remains unported. No Featureful source or virtual interface is changed.

The flying-crowbar projectile remains an extension-owned entity. An extension-owned server thinker now observes the secondary-attack button and, when the active weapon is `weapon_crowbar`, spawns `flying_crowbar`, removes the native crowbar from inventory/HUD and relies on the projectile's existing impact path to recreate a pickup. This avoids patching Featureful's native crowbar implementation. The monitor is started from the Gravity Gun precache path; verify on-device that the weapon precache path executes and that the secondary input is detected. No gameplay success is claimed before device testing.
