# Porting notes (Android-first)

## Coordinated upstream baseline

The source pins are coordinated snapshots from 2026-12-05:

- Xash3D FWGS: `3372becffbaa5ed0cf004c153a3b8f3eca9f3f42`
- Featureful: `bd4ef3abccb37023c775439ba73fdcf44c5c1e66`
- Gunmod: `efc110d0e90d4dc3cebcfdcc3cdecc399cbdd7d1`

The Xash3D pin is on the 0.21 engine line: its Android Gradle configuration explicitly sets `versionName = "0.21-" + getGitHash()`. The pinned engine commit is the current upstream master head observed on 2026-12-06, not an older 0.20-era SDK. Featureful is the game-DLL SDK / Android mod-extension project and uses the Xash3D FWGS library ABI; the separately pinned engine is the runtime compatibility target. The integration build compiles Featureful's game libraries, not the Xash3D engine APK itself.

Do not advance one upstream independently without reviewing the engine/SDK ABI relationship. `scripts/verify-upstreams.sh` checks the exact commits and the 0.21 identity, then compares the `enginefuncs_t` callback slot order and `INTERFACE_VERSION` in Featureful and Xash3D before the Android build proceeds. The current headers expose 161 engine callback slots in the same order (the legacy `CheckParm` field name is normalized). There are also declaration-level differences, including one `int` versus `long` parameter; see [ENGINE_ABI_AUDIT.md](ENGINE_ABI_AUDIT.md). This structural check is not a substitute for compiling and testing against the runtime.

## Gravity-gun integration details

The staged gravity gun is registered through Featureful's `WeaponRegistrator`, not merely through an entity classname. Its entity interaction hooks now cover Featureful's player weapons, ammo pickups, item pickups, monsters, players, pushable breakables, hornet projectiles, and Gunmod's `CProp` entity. The player hook preserves Gunmod's default behavior: pushing players is allowed, while grabbing/dragging players requires `mp_gravgun_players 1` (default `0`). The server's `AddToFullPack` path also applies the original local-grab compensation: it makes the grabbed entity non-solid to its owner and offsets the transmitted origin using the owner's velocity and measured ping. This is necessary to avoid client-side collision/prediction fighting the server's pull simulation. The adaptation uses Featureful's `g_engfuncs.pfnGetPlayerStats` callback rather than carrying over Gunmod's old engine macro. The integration patch also adds `gravgun` to Featureful's weapon-feature name table and enables `WEAPON_GRAVGUN` in its default weapon set. This is required because Featureful rejects weapon pickups that are disabled in `ModFeatures`; without it, the weapon class could compile and register but still be unavailable to map pickups or give commands. Server configuration can disable it with `-gravgun` in `features/featureful_weapons.cfg`.

A first static gameplay review found and corrected several inherited logic defects in the adapted slice:

- The gravity-gun attack cooldown used subtraction instead of assignment, so the initial attack gate was not advanced.
- The prop ownership-transfer branch had an unbraced `if`, making its `return speed` unconditional and bypassing the later stage-2 ownership check.
- The prop up-vector helper passed the right-vector output pointer instead of the up-vector output pointer.
- Holstering now clears the grabbed entity's owner marker, preventing stale client-side non-solid treatment after switching weapons.
- Hornet projectiles now transfer ownership and double damage only once per grab sequence, rather than multiplying damage on every grab stage.
- Weapon, ammo and item pickup hooks now respect `FL_KILLME` after a successful touch, so a gravity-gun stage cannot overwrite Featureful's removal of a collected entity.

These fixes are covered by source verification checks. The interaction-hook patch also adds `mp_gravgun_players` as a registered server cvar. These are source-level corrections; in-game behavior still requires a successful native build and runtime test.

## Findings from the upstream source trees

### Build-system mismatch

- Featureful has a maintained CMake build for both `server` and `client` DLLs, plus an Android Gradle project that invokes CMake.
- Its Android project currently declares NDK `26.1.10909125`, CMake `3.22.1`, minSdk 21, and ABI filters `arm64-v8a`, `armeabi-v7a`, and `x86`.
- Gunmod still carries an older standalone CMake project (minimum CMake 2.6) and an NDK-build configuration. Its `Application.mk` lists obsolete ABI targets including `armeabi` and `armeabi-v7a-hard`, and hard-codes old ARM/x86 tuning flags.
- Therefore the Gunmod Android makefiles must not be used as-is. The port should express the added source files and definitions through Featureful's current CMake targets.

### Gunmod code areas identified

The Gunmod server tree contains distinct gameplay systems including:

- `gravgun.cpp`, `gravgunmod.cpp`, `gravgunmod.h`
- `ar2.cpp`, `big_cock.cpp`, `displacer.cpp`
- `gateofbabylon.cpp`
- `coop.cpp`, `coop_util.h`
- `enttools.cpp`, `enttools.h`
- `gunmod.cpp`, `gunmod.h`

The Gunmod client tree has its own HUD, events, weapon prediction and input code. It must be ported together with the corresponding server/shared logic; compiling only the server DLL would leave weapons and feedback incomplete.

### Android native library format and naming\n\nAndroid must load ELF `.so` libraries. Featureful's CMake `LibraryNaming.cmake` detects Android and the target architecture, while `useLegacyPackaging = true` preserves the `lib` prefix for game libraries packaged in an APK. With the current `SERVER_LIBRARY_NAME=hl`, the ARM64 package should contain `libhl_android_arm64.so` and `libclient_android_arm64.so` under `lib/arm64-v8a/`. This naming is not a cosmetic rename: the binaries must be linked by the Android NDK for the target ABI.\n\nThe `android-baseline.yml` workflow applies the opt-in CMake hook for `port/gunmod/prop.cpp` and `port/gunmod/gravgun.cpp`, compiling both into the server target, and verifies these two entries. The hook also extends Featureful's entity interface with an opt-in `TouchGravGun` callback and transient fire-state field. This is a prop-source compile/package gate; it does not yet prove the gravity gun or complete Gunmod gameplay works.\n\n### Packaging

Gunmod already has an Android asset tree under `android/pak` with models, sounds, sprites and weapon sprite metadata. These are game assets, not engine binaries. They should be packaged into a mod data directory / PAK for Xash3D FWGS, while the client and server shared libraries are built for the selected Android ABIs.

## Intended Android build matrix

1. Primary: `arm64-v8a`.
2. Secondary: `armeabi-v7a`, after removing legacy ABI assumptions and verifying all native dependencies.
3. x86 is optional and not a release blocker.

## Porting order

1. Compare Gunmod's server/client/shared source against Featureful at the pinned revisions.
2. Port common headers, entity declarations, save/restore fields and shared weapon definitions.
3. Port server gameplay and entity implementations.
4. Port client weapon prediction, events, HUD and sprites.
5. Add the resulting source lists to Featureful's CMake targets, preserving Xash3D library naming.
6. Build with the Featureful Android Gradle/NDK configuration.
7. Assemble Gunmod's assets into a clean mod package and test on Xash3D FWGS Android.

## Validation gates

- CMake config succeeds for arm64-v8a.
- Both client and server shared libraries link.
- No unresolved engine exports / missing game-DLL entry points.
- Mod assets resolve from the expected game directory.
- Launch, map load, weapon pickup, firing, reload, effects, save/restore and multiplayer/co-op paths are tested.
- A successful CI build is not considered proof of in-game correctness; on-device runtime testing remains required.
