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

New validator `scripts/audit-gunmod-hud.py` checks each manifest's declared entry count, 320/640 resolution entries, seven-field record format, sprite rectangles and every referenced sprite sheet. The pinned manifests currently pass: 8 manifests, 70 entries, no unresolved sprite-sheet references. Gunmod-owned sheets are verified against `android/pak/sprites`; sheets such as `320hud1`, `320hud2`, `640hud1`, `640hud4`, `640hud7` and `crosshairs` are explicitly classified as Half-Life base-game dependencies.

The validator is invoked by `scripts/verify-upstreams.sh`. This is metadata/dependency validation, not proof that every HUD icon renders correctly on device.

### Remaining runtime checks

- WeaponList registration, weapon selection and custom IDs in the live Featureful HUD.
- Big Cock local fire event effects after adding the client class.
- 320/640 HUD rendering, ammo icons, crosshairs and weapon pickup history.
- Server-authoritative viewmodel animation and effect visibility in multiplayer.

## 19 — Resources, maps and configuration

The pinned Gunmod Android PAK contains 103 files (about 9.89 MB) of mod-owned models, sounds and sprites. The existing asset audit scans literal resource references in the pinned Gunmod source and classifies references absent from the Android PAK as unclassified rather than automatically missing; they may be supplied by the Half-Life base game, maps or runtime-generated content.

The pinned repository tree contains no shipped map payloads and no `.bsp`, `.res`, `.wad`, `.nav` or standalone `.cfg` map/config files. A separate map/config inventory workflow succeeded and found source references to `maps/snar.bsp` and `maps/graphs/snar.nod`, while reporting zero bundled config/entity payloads. These are external map dependencies, not files present in the pinned Android PAK. The archive therefore does not include playable Gunmod maps or a map-cycle/config bundle. This is an upstream-content fact, not an invitation to invent or copy unrelated maps. Map compatibility must be audited from the entity classnames, spawnflags, keyvalues and runtime dependencies used by maps supplied separately.

Known runtime dependency split:
- Gunmod-owned models/sounds/sprites: supplied from the pinned Android PAK through the generated `extras.pak` path.
- Standard Half-Life/Valve assets: supplied by the installed `valve` base game; they are intentionally not duplicated in the Gunmod PAK.
- Maps and map-specific configs: external inputs; no map pack is included in the pinned Gunmod Android PAK.

Remaining work is to finish classifying the non-PAK references in `scripts/audit-gunmod-assets.py`, compare map entity definitions/keyvalues with the ported server entities, and run representative maps on-device once APK packaging is reopened.

## 20 — Android build and device validation

The ARM64 native-only workflow `Android ARM64 native compile (no APK)` completed successfully for commit `d116ab7a0c2704ae872b774210b429fd7aebb3e3` (run `47841437566`). It compiled both the Featureful server and client libraries for ARM64, then verified their ELF machine type. This run includes the Big Cock client-parameter source registration and the Gate of Babylon EHANDLE/signature fixes. It did not assemble an APK and did not run on a device. An earlier successful native compile at `df1cbf9` remains historical evidence only.

The workflow has now been extended to:
1. collect `libhl_android_arm64.so` and `libclient_android_arm64.so` from the native build output;
2. verify both ELF headers report AArch64;
3. upload them as a 14-day GitHub Actions artifact named `gunmod-native-arm64-<commit>`.

The artifact-upload path is now validated. [Download the GitHub Actions artifact](https://github.com/Cgjfmgslcjc/Gunmod-Xash3d-Featureful/actions/runs/47841437566/artifacts/16069176986): `gunmod-native-arm64-d116ab7a0c2704ae872b774210b429fd7aebb3e3` (artifact ID `16069176986`, 30,826,836 bytes, archive SHA-256 `e6b24ce40552c77fb0167defd78c8f2a008da726dee62b8be177a78b734e3efb`). The server library SHA-256 is `cc402248782b4931c7fa7d6a8ed4b3baa4a01f1cfcb478d29f34ebaab4f94768`; the client library SHA-256 is `657b1da2740082b9bf4c3926cb0db5f5adc8a1ea734f0f9455bfd5bb2f56df7d`. The artifact expires on 2026-12-21. It is a native-library artifact only, not an installable APK and not a complete game-data package.

APK packaging remains intentionally paused until the porting matrix, client integration, resource/map coverage and runtime-readiness gates are satisfied. Real-device testing remains pending; no successful on-device launch, weapon, HUD, multiplayer or save/restore test is claimed here.

## Validation boundary

- Source checks: can validate pinned inputs, adapter applicability, HUD manifest structure and resource references.
- Native compile: proves the ARM64 server/client libraries compile.
- APK assembly: packages the libraries, launcher integration and generated `extras.pak`.
- Device test: proves the installed Xash3D 0.21 runtime can load the mod and execute its gameplay.

These are separate gates and must be reported separately.
