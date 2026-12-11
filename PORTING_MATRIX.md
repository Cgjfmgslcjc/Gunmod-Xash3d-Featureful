# Gunmod porting coverage matrix

This document tracks **feature/source coverage**, not APK packaging. The reference is the pinned Gunmod snapshot `nillerusr/gunmod@efc110d0e90d4dc3cebcfdcc3cdecc399cbdd7d1`. The inventory below is cross-checked against its Android server/client source lists, custom weapon IDs, and Gunmod's weapon/ammo allow-list.

Legend:
- **Ported (partial)**: an adapted implementation exists, but parity or client integration is not yet proven.
- **Not ported**: no corresponding integration implementation has been identified in this repository.
- **Needs audit**: Featureful may already provide an equivalent; it still needs a behavior-by-behavior comparison against Gunmod rather than assuming equivalence.

## Latest shared ARM64 validation

The latest complete ARM64 native-only build is run [`48795234966`](https://github.com/Cgjfmgslcjc/Gunmod-Xash3d-Featureful/actions/runs/48795234966) (run number 364, source commit `fbd2fa96b5aa449bc8468ba8055db3cfb2e49d43`). Both `libhl_android_arm64.so` and `libclient_android_arm64.so` compiled, passed AArch64 ELF verification, and were uploaded. Artifact `16528380071` (`gunmod-native-arm64-fbd2fa96b5aa449bc8468ba8055db3cfb2e49d43`) is 30,778,540 bytes and expires 2026-12-25. This build includes the Displacer Ball green BeamFollow trail and owner-collision / Gravity Gun stage-2 handoff corrections. The latest fixed Chinese launcher APK packaging and source-verification workflows also passed on main commit `8ed693729dadac09af597197fee39135b545c451` (runs `48775107183` and `48775107158`); device runtime/gameplay testing remains pending.

## Custom weapons

| Gunmod weapon | Source / class | Current status | Missing work |
|---|---|---|---|
| Gravity Gun | `port/gunmod/gravgun.cpp` | Gunmod-exclusive weapon compiled through the external extension overlay; custom interaction dispatch is implemented inside Gunmod code, with no `CBaseEntity::TouchGravGun` virtual hook or Featureful player/base-class edits. Held-entity owner marker uses `pev->iuser4`. | Explicit extension handlers currently cover `prop` and `ar2grenade`, plus generic physics/player/monster handling. Native Featureful projectiles and other entity classes do not yet have full original Gunmod-specific behavior. No AddToFullPack prediction patch; verify grab/push, release, save/load and multiplayer behavior. |
| AR2 | `port/gunmod/ar2.cpp`, `ar2ball.cpp`, `ar2ball.h` | Gunmod-exclusive weapon and dedicated energy sphere compiled as extension sources. Custom IDs live in `gunmod_weapon_ids.h`; ammo types are registered from the weapon precache path rather than editing Featureful `weapons.cpp`. | Primary/secondary fire, pickup entities, fuse, two-band blast and projectile lifecycle still need device testing. `DMG_DISINTEGRATE` is an extension-owned damage bit; Featureful's native gib pipeline does not interpret it as a dissolve effect, so the original disintegration visuals are not yet complete. |
| Big Cock | `port/gunmod/big_cock.cpp` | Gunmod-exclusive configurable weapon; attached to server and client targets by the external CMake overlay. Custom ID is defined in the extension header. | Featureful's generic configurable event path is reused. No SDK `ev_hldm.cpp` patch is applied; verify firing, tracer count, viewmodel body, shell presentation, HUD and reload cadence in-game. |
| Gate of Babylon | `port/gunmod/gateofbabylon.cpp` | Gunmod-exclusive weapon and portal/projectile entities. Weapon ID 34 is declared only in `gunmod_weapon_ids.h`; no Featureful weapon registry patch is applied. | Seven portal entities, following/hide behavior, bolt collision/damage/effects and save/restore remain subject to runtime verification. Gate bolt Gravity Gun special handling is not yet connected to the extension dispatcher. |
| M249 | `upstream/halflife-featureful/dlls/m249.cpp` | Reuse the native Featureful implementation. No duplicate file under `port/gunmod/`; no Gunmod source adapter or SDK modification. | Featureful behavior is intentionally retained, including its ammo, recoil, timing and animation values. Verify map pickup, HUD, firing and reload in-game. Gunmod-only balance differences are not reintroduced under the immutable-SDK rule. |
| Knife | `upstream/halflife-featureful/dlls/knife.cpp` | Reuse the native Featureful implementation unchanged; no duplicate weapon source and no SDK patch. | Verify hit hull, damage, attack timing, animations and decals in-game. Gunmod-only differences are intentionally not overlaid. |
| Shock Rifle | `upstream/halflife-featureful/dlls/shockrifle.cpp`, `shockbeam.cpp` | Reuse native Featureful weapon and projectile sources unchanged; no duplicate or Gunmod adapter. | Verify water behavior, multiplayer, save/restore, projectile collision and visual timing in-game. Gunmod-only differences are intentionally not overlaid. |
| Displacer | `upstream/halflife-featureful/dlls/displacer.cpp`, `displacerball.cpp` | Reuse native Featureful implementation unchanged. No Gunmod-specific source transformation, owner hook, speed override or trail injection is applied. | Verify teleport, projectile behavior, damage/effects and client event playback in-game. Gunmod-only differences are intentionally not overlaid. |
| Grapple | `upstream/halflife-featureful/dlls/grapple.cpp`, `grapple_tonguetip.h` | Reuse native Featureful implementation unchanged; no duplicate or SDK adapter. | Verify target categories, hook attachment, pull/release, multiplayer and save/load in-game. Gunmod-only target-list differences are intentionally not overlaid. |

## Other Gunmod-specific server/shared systems

| System / source | Current status | Missing work |
|---|---|---|
| Physics props | Gunmod-owned `CProp` implementation is compiled from the extension layer. It keeps its own save table and property/impact behavior. | Verify map keyvalues, shape/material handling, break/respawn, damage, save/load and collisions in-game. Gravity Gun calls the prop's extension method directly; no base-class virtual hook is added. |
| Gunmod weapon/ammo rules | `gunmod_rules.cpp` remains an extension-owned helper module. No changes are made to Featureful's game initialization or multiplayer spawn functions. | Wire initialization through a supported extension entry point; restore the original non-Co-op spawn loadout and allow-list commands without editing Featureful's GameDLL. |
| Co-op rules | Deferred; no Featureful source patch is used. | A complete extension-only integration point is required before porting spawn, inventory, death/respawn, friendly-fire and map behavior. |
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

Gunmod-exclusive weapons are compiled as extension sources: Gravity Gun, AR2, Big Cock and Gate of Babylon. Their weapon IDs are declared in `port/gunmod/gunmod_weapon_ids.h`, not in Featureful's `game_shared/weapon_ids.h`. The CMake overlay attaches extension translation units after Featureful has created its native targets.

## Client DLL, prediction and HUD

| Area | Current status | Missing work |
|---|---|---|
| Native weapon client code | Featureful's existing client implementations are reused unchanged for M249, Knife, Shock Rifle, Displacer and Grapple. | Verify runtime behavior; no duplicated client weapon sources are planned. |
| Custom weapon client code | Big Cock is attached to both client and server targets by the external CMake overlay. | Verify event parameters, local animation, tracers, shell ejection and reload presentation. |
| AR2 / Gravity Gun / Gate client effects | Server-side custom weapon implementations exist; there is no parallel set of copied Featureful client weapon sources. | Add only the client-side effects/input that are actually required, as extension-owned source files. |
| Prediction | Unique Gunmod weapons are server-authoritative through their own `UseDecrement() == false` overrides. Native Featureful weapons retain upstream prediction. | Verify custom weapon switching and network state on-device. |
| HUD assets | Custom Gunmod HUD manifests and sprite sheets are audited and packaged from the pinned Gunmod Android asset set. | Verify actual icon and ammo rendering on-device. |

## Asset and packaging coverage

| Area | Current status | Missing work |
|---|---|---|
| Original Gunmod asset source | Present as pinned submodule | Source is `upstream/gunmod/android/pak/` at the pinned Gunmod commit; keep binary assets out of the public integration repo |
| Gunmod Android asset inventory | Initial inventory and HUD manifest validation verified | The pinned source contains 103 files (about 9.89 MB). `scripts/audit-gunmod-assets.py` scans literal model/sound/sprite/map-style references and classifies non-PAK references as unclassified; `scripts/audit-gunmod-hud.py` validates all nine custom weapon HUD manifests and sprite-sheet dependencies |
| Runtime asset delivery | Packaging pipeline implemented; runtime pending | Build script creates the original-compatible `extras.pak` from the pinned submodule, places it in Featureful's Android APK assets, and launcher extracts it to private storage then passes `pakfile` to Xash3D 0.21 (`XASH3D_EXTRAS_PAK2`); verify on-device after APK packaging is reopened |
| Base-game assets | External dependency | Valve/Half-Life base-game assets are not part of Gunmod's Android PAK and must be supplied by the installed base game |
| Map/config assets | Pinned repository inventory completed; no map/config bundle found | The pinned Gunmod tree contains no shipped `.bsp`, `.res`, `.wad`, `.nav` or standalone map/config payloads. Maps and map-specific configs are external inputs; continue auditing entity classnames, spawnflags, keyvalues and runtime dependencies for separately supplied maps |

## Source-list finding

The pinned Gunmod Android server build explicitly includes additional sources beyond the stock Half-Life/Featureful baseline, including `gravgun.cpp`, `ar2.cpp`, `big_cock.cpp`, `gateofbabylon.cpp`, `shock.cpp`, `shockrifle.cpp`, `displacer.cpp`, `m249.cpp`, `knife.cpp`, `gunmod.cpp`, `BMOD_flyingcrowbar.cpp`, `bottle.cpp`, `grapple.cpp`, `unpredictedweapon.cpp`, `coop.cpp`, `gravgunmod.cpp`, `enttools.cpp` and `prop.cpp`. Featureful already contains server implementations for several Gunmod-compatible weapons (M249, Knife, Shock Rifle, Displacer and Grapple). The integration patch enables these existing implementations in the mod feature registry; M249, Knife and Shock Rifle have received initial Gunmod parity adapters, while Displacer and Grapple still need deeper behavior audits. Featureful's Shock Beam entity already implements most of the original shock projectile/effect behavior; this port restores its Gravity Gun redirect hook. The current integration adds the Gunmod rules module, adapted prop/Gravity Gun/AR2/AR2 energy-ball sources, initial Big Cock/Flying Crowbar/Bottle sources, and the initial Gate of Babylon weapon/portal/bolt implementation to the Featureful **server** target. Big Cock's configurable weapon class is also compiled into the Featureful **client** target so the generic client event handler can resolve its weapon parameters; its ammo pickup entity remains server-only. Therefore the current port is demonstrably incomplete even before runtime testing.

The original Gunmod Android client build also contains its own client DLL/HUD implementation; simply reusing Featureful's client library does not establish HUD or visual parity. However, the custom weapon source files are not in the original client Android source list, so their server-authoritative design must be preserved rather than inventing client-side prediction for all weapons.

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
