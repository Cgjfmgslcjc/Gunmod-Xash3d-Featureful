# Supplemental audit — client HUD, resources and Android build

Pinned source snapshots:
- Xash3D FWGS 0.21: `3372becffbaa5ed0cf004c153a3b8f3eca9f3f42`
- Half-Life Featureful: `bd4ef3abccb37023c775439ba73fdcf44c5c1e66`
- Gunmod: `efc110d0e90d4dc3cebcfdcc3cdecc399cbdd7d1`

This audit records source-level findings and build-delivery work. It does not mark gameplay or visual behavior complete without runtime testing.

## 18 — Client DLL, HUD and weapon events

### Client architecture

The original Gunmod Android client build is defined by `upstream/gunmod/cl_dll/Android.mk`. Its weapon source list contains the stock Half-Life client weapon implementations; it does not compile the Gunmod custom server weapon files such as AR2, Big Cock, Gravity Gun, Gate of Babylon, M249, Knife, Shock Rifle, Displacer or Grapple.

The pinned Featureful client is built from `cl_dll/CMakeLists.txt`. It already compiles its configurable weapon framework, generic event handler, weapon HUD, `ammo.cpp`, `ammo_secondary.cpp`, and compatible Featureful implementations for M249, Knife, Shock Rifle, Displacer and Grapple. The integration's server-authoritative `UseDecrement() == false` adaptations remain the intended prediction policy; do not add independent client prediction copies of custom weapons.

### Big Cock client event parameter fix

The migrated Big Cock weapon derives from `CConfigurableWeapon`. Featureful's shared configurable-weapon event protocol sends `events/glock1.sc` and packs the weapon ID and alternate-fire state into the event parameters. The Featureful client routes `events/glock1.sc` to `EV_FireConfigurableWeapon`, which resolves the weapon's `WeaponParameters` by ID.

The server-only port source was previously absent from `CLDLL_SOURCES`, so the client had no Big Cock class registration/default parameters for `WEAPON_BIG_COCK`. The build adapter now adds `port/gunmod/big_cock.cpp` to Featureful's client target. The source guards its ammo-pickup implementation and server-only includes with `#if !defined(CLIENT_DLL)`; the weapon class and its default parameters are shared by server and client. This allows the generic event handler to resolve Big Cock's animation, sound, muzzle-flash and shell-ejection parameters without registering a duplicate event callback.

The old upstream Big Cock implementation called both `events/glock1.sc` and `events/glock2.sc` using legacy Glock parameters. The migrated `CConfigurableWeapon` implementation does not use that legacy call path; it uses Featureful's generic event protocol.

The client audit now also scans the pinned custom server weapon sources for direct event macros. Its latest run (`48317956792`, success) found exactly four call sites, all in the original `big_cock.cpp`: two `PRECACHE_EVENT` references (`events/glock1.sc` / `events/glock2.sc`) and two `PLAYBACK_EVENT_FULL` calls. The other listed custom weapon/entity sources contain no direct event macro calls. This confirms the Big Cock event path is the one requiring the client-side configurable-weapon parameter adapter; the legacy source calls are not copied into the port.

### Other custom weapon event call sites

A source audit of the pinned Gunmod custom weapon implementations found no direct `PLAYBACK_EVENT` / `PRECACHE_EVENT` calls in AR2, Gate of Babylon, M249, Knife, Shock Rifle, Displacer, Grapple, Gravity Gun, physics props, flying crowbar or bottle. Their current visual behavior is server-side, networked entity/effect driven, or provided by the Featureful configurable-weapon path. Do not add speculative event handlers. Confirm the actual networked animation/effects in-game before declaring parity.

### HUD and selection metadata

Featureful's generic HUD loads `sprites/<weapon classname>.txt` and supports `weapon`, `weapon_s`, `ammo`, `ammo2`, `crosshair` and `autoaim` entries. Its generic ammo HUD already understands primary and secondary ammo icon entries; the separate `SecAmmoVal` / `SecAmmoIcon` message panel is not a prerequisite for ordinary weapon `ammo2` metadata.

The pinned Gunmod Android PAK contains eight custom weapon HUD manifests:
- `weapon_ar2.txt`
- `weapon_big_cock.txt`
- `weapon_displacer.txt`
- `weapon_grapple.txt`
- `weapon_gravgun.txt`
- `weapon_knife.txt`
- `weapon_m249.txt`
- `weapon_shockrifle.txt`

Gunmod's Gate of Babylon source also precaches `sprites/weapon_gateofbabylon.txt`, but the pinned upstream tree omits that manifest. The integration supplies `port/gunmod/assets/sprites/weapon_gateofbabylon.txt` separately and overlays it into `extras.pak`. It reuses the stock Half-Life crowbar weapon-select layout and `crosshairs` sprite, matching Gate of Babylon's crowbar viewmodel/animation base; no invented `crowbar.spr` dependency is used.

New validator `scripts/audit-gunmod-hud.py` checks each manifest's declared entry count, 320/640 resolution entries, seven-field record format, sprite rectangles and every referenced sprite sheet. The pinned manifests currently pass: 9 manifests, 75 entries, no unresolved sprite-sheet references. Gunmod-owned sheets are verified against `android/pak/sprites`; sheets such as `320hud1`, `320hud2`, `640hud1`, `640hud4`, `640hud7` and `crosshairs` are explicitly classified as Half-Life base-game dependencies.

The validator is invoked by `scripts/verify-upstreams.sh`. This is metadata/dependency validation, not proof that every HUD icon renders correctly on device.

The same audit reports four Featureful event paths absent from the pinned Featureful source/Android assets: `events/displacer.sc`, `events/medkit.sc`, `events/penguinfire.sc` and `events/vehicle.sc`. They are external dependencies of the selected Featureful/game-data combination; delivery from the chosen base game or expansion data remains unverified and should be checked before packaging a final runtime set.

### Remaining runtime checks

- WeaponList registration, weapon selection and custom IDs in the live Featureful HUD.
- Big Cock local fire event effects after adding the client class.
- 320/640 HUD rendering, ammo icons, crosshairs and weapon pickup history.
- Server-authoritative viewmodel animation and effect visibility in multiplayer.

## 19 — Resources, maps and configuration

The pinned Gunmod Android PAK contains 103 files (about 9.89 MB) of mod-owned models, sounds and sprites. The existing asset audit scans literal resource references in the pinned Gunmod source and classifies references absent from the Android PAK as unclassified rather than automatically missing; they may be supplied by the Half-Life base game, maps or runtime-generated content.

The pinned repository tree contains no shipped map payloads and no `.bsp`, `.res`, `.wad`, `.nav` or standalone `.cfg` map/config files. The only `maps/snar.bsp` / `maps/graphs/snar.nod` text is an explanatory comment in `dlls/nodes.cpp`; the implementation dynamically constructs `maps/graphs/<mapname>.nod`, attempts to load it, and generates/saves a node graph when needed. The inventory therefore reports zero bundled map/config/entity payloads and no literal map-file dependency beyond that runtime-generated node-graph convention. The archive does not include playable Gunmod maps or a map-cycle/config bundle. Map compatibility must be audited from the entity classnames, spawnflags, keyvalues and runtime dependencies used by maps supplied separately.

Known runtime dependency split:
- Gunmod-owned models/sounds/sprites: supplied from the pinned Android PAK through the generated `extras.pak` path.
- Standard Half-Life/Valve assets: supplied by the installed `valve` base game; they are intentionally not duplicated in the Gunmod PAK.
- Maps and map-specific configs: external inputs; no map pack is included in the pinned Gunmod Android PAK.

A new exact-classname inventory now scans Gunmod `LINK_ENTITY_TO_CLASS` / `LINK_WEAPON_TO_CLASS` registrations, compares them with Featureful and `port/gunmod`, follows C++ base-class inheritance when collecting direct `KeyValue` handlers, and excludes disabled `#if 0` sample code. The latest inventory (workflow run `48316844485`) found 274 active Gunmod classnames, with 272 exact classname matches in Featureful or the port. The two unmatched live map/entity classes are:
- `func_megacharge` (`CMegaCharge`, `dlls/h_battery.cpp`): Gunmod's health-and-armor charger variant; inherits the standard charger keyvalues and overrides charge behavior to grant up to 50 health or armor per tick, consuming 5 charger units.
- `func_teleport_button` (`CBaseTeleportButton`, `dlls/buttons.cpp`): custom button that moves, then teleports its activator to the entity named by `target`; it inherits the base button keyvalues.
The third apparent unmatched registration, `my_monster`, was a false positive from `dlls/tempmonster.cpp`, which is entirely disabled under `#if 0`; the inventory now excludes it. This is a source-registration comparison, not proof that every exact match has behavioral/keyvalue parity. The report found zero bundled map/config payloads and zero remaining literal map-file references after comment stripping; node graphs are generated at runtime.

Remaining work is to port or explicitly defer `func_megacharge` and `func_teleport_button`, compare spawnflags and inherited keyvalue semantics against the actual map entity classes, finish classifying the non-PAK asset references in `scripts/audit-gunmod-assets.py`, and run representative external maps on-device once APK packaging is reopened.

## 20 — Android build and device validation

The latest ARM64 native-only workflow `Android ARM64 native compile (no APK)` completed successfully for commit `3d18ae58dc41de16d4ade7a9899a6ccb7726a080` (run `48317031510`, run number 248). It compiled both Featureful server and client libraries. The `Collect and verify ARM64 game libraries` step passed for both `libhl_android_arm64.so` and `libclient_android_arm64.so`, including AArch64 ELF-header verification, and the artifact upload step passed.

The build includes the Displacer/Grapple/Gravity Gun/Physics Props and Gate of Babylon changes present at this commit. It also verifies the corrected Displacer Ball Gravity Gun callback against the original Gunmod contract: the ball is triggered at stage 2, not stage 3. The latest Gate of Babylon follow-up also restores moving-brush attachment for bolts using Featureful's `MOVETYPE_COMPOUND` / `pev->aiment` path; this is source/build validated, not yet runtime validated.

The uploaded artifact is named `gunmod-native-arm64-3d18ae58dc41de16d4ade7a9899a6ccb7726a080` (artifact ID `16293235495`, 31,030,462 bytes, archive SHA-256 `89817c4a294953c427eeffad1aa34a7b9b7873f7db94ff911bd21adc082381c7`). It expires on 2026-12-23. [Download the native ARM64 libraries](https://github.com/Cgjfmgslcjc/Gunmod-Xash3d-Featureful/actions/runs/48317031510/artifacts/16293235495).

APK packaging remains intentionally paused until the remaining porting/resource coverage and runtime-readiness gates are satisfied. Real-device testing remains pending; no successful on-device launch, weapon, HUD, multiplayer or save/restore test is claimed here.

## Validation boundary

- Source checks: can validate pinned inputs, adapter applicability, HUD manifest structure and resource references.
- Native compile: proves the ARM64 server/client libraries compile.
- APK assembly: packages the libraries, launcher integration and generated `extras.pak`.
- Device test: proves the installed Xash3D 0.21 runtime can load the mod and execute its gameplay.

These are separate gates and must be reported separately.
