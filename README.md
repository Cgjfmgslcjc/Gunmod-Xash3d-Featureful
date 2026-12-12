# Gunmod Xash3D Featureful

Gunmod port targeting **Android first**, using:

- Xash3D FWGS 0.21 as the runtime engine.
- Half-Life Featureful as the modern game-DLL SDK and Android mod-launcher/build-system base.
- nillerusr/gunmod as the feature source.

## Android-first target

The primary deliverable is an Android-compatible GoldSrc game mod package for the Xash3D FWGS 0.21 Android runtime, with ARM64 (arm64-v8a) as the first ABI and ARMv7 (armeabi-v7a) as a secondary compatibility target where upstream dependencies permit it.

The Featureful Android project builds the Featureful mod extension and its game libraries; it is not a replacement for the Xash3D engine APK. The target device must have a compatible Xash3D FWGS 0.21 runtime installed.

## Android native libraries

Android builds must produce ELF shared objects, not Windows DLLs. The primary ABI is expected to package `libhl_android_arm64.so` (server game library) and `libclient_android_arm64.so` (client game library) under `lib/arm64-v8a/`. See [ANDROID_BUILD.md](ANDROID_BUILD.md) for the build gate and runtime relationship.

## Gunmod Android assets

The pinned Gunmod source already contains its Android-specific resource set in `upstream/gunmod/android/pak/`. At the pinned revision it contains 103 files (about 9.89 MB), including custom weapon models, sounds, sprites and HUD metadata. The integration does not copy these binary files into this public repository.

The Android packaging pipeline now:
1. Validates the required weapon assets in the pinned Gunmod submodule.
2. Builds a deterministic GoldSrc `PACK` archive named `extras.pak` in the Featureful Android build worktree.
3. Includes that archive as `assets/extras.pak` in the mod launcher APK.
4. Copies it to the launcher's private files directory and passes its path to Xash3D 0.21 using the existing `pakfile` intent extra, which maps to `XASH3D_EXTRAS_PAK2`.

This covers the mod-owned assets in Gunmod's Android PAK. Base Half-Life assets remain external and must come from the installed base game. The packaging path has been implemented but has not yet been exercised in an APK or on-device. See [PORTING_MATRIX.md](PORTING_MATRIX.md).

## Upstream source pins

These are exact, reproducible commits, not floating branch names:

| Component | Repository | Branch | Pinned commit |
|---|---|---|---|
| Engine runtime reference | https://github.com/FWGS/xash3d-fwgs | `master` | `3372becffbaa5ed0cf004c153a3b8f3eca9f3f42` |
| Featureful SDK | https://github.com/FreeSlave/halflife-featureful | `featureful` | `bd4ef3abccb37023c775439ba73fdcf44c5c1e66` |
| Gunmod | https://github.com/nillerusr/gunmod | `gravgun` | `efc110d0e90d4dc3cebcfdcc3cdecc399cbdd7d1` |

The pinned Xash3D commit is from 2026-12-05. Its Android Gradle configuration sets `versionName = "0.21-" + getGitHash()`, confirming that this is the 0.21 engine line. The pinned Featureful commit is also from 2026-12-05. The two upstreams are deliberately pinned separately so their source history and compatibility can be reviewed. Do not replace these pins with unreviewed floating branch heads.

## Engine interface audit

See [ENGINE_ABI_AUDIT.md](ENGINE_ABI_AUDIT.md) for the pinned Featureful/Xash3D 0.21 engine callback-table comparison and remaining ABI caveats.

## Gravity-gun availability

The Gravity Gun is a Gunmod-owned weapon compiled by the external CMake overlay. Its current extension-owned dispatcher has explicit handlers for the Gunmod prop, AR2 sphere and Gate of Babylon bolt plus generic physics handling; parity for native Featureful projectiles and all entity categories remains incomplete. No virtual hook is added to Featureful base classes.

## Porting principles

1. Keep the Gunmod gameplay and assets intact unless a change is required for Android compatibility.
2. Use Featureful's current CMake targets and SDK interfaces as the game-DLL integration baseline; do not transplant the old Gunmod build system wholesale.
3. Target the Xash3D FWGS 0.21 engine ABI and library naming scheme.
4. Prefer arm64-v8a first. Do not carry forward obsolete NDK ABI names such as `armeabi` or `armeabi-v7a-hard`.
5. Keep Android packaging separate from engine binaries. The output should be a mod package installable into the Xash3D game-data directory.
6. Every ported server-side feature must have its client-side counterpart where applicable.

## Port coverage

See [PORTING_MATRIX.md](PORTING_MATRIX.md) for the source-by-source inventory of Gunmod weapons, gameplay systems, client DLL/HUD, prediction, events and assets. The current implementation is a partial server-side port. Featureful is treated as an immutable dependency: Gunmod code is compiled from port/gunmod/ through cmake/GunmodProjectInclude.cmake, and no source patching or rewriting of the pinned Featureful SDK is permitted.

## Current status

- [x] Target repository created.
- [x] Pin Xash3D FWGS 0.21, Featureful SDK and Gunmod source snapshots.
- [x] Verify the pinned Xash3D commit identifies itself as version 0.21 in its Android build configuration.
- [x] Diff Gunmod against Featureful and classify server/client/shared changes.
- [ ] Complete the Gunmod weapon/ammo rules adapter; the temporary Featureful hooks now connect both impulse 101 and the non-Co-op multiplayer spawn path. The spawn callback uses the existing Gunmod weapon/ammo allow-lists; compatibility for allow-list entries that refer to Featureful-native weapons still needs verification.
- [x] Reuse Featureful's existing M249, Knife, Shock Rifle, Displacer and Grapple implementations directly; do not duplicate or patch those weapons.
- [x] Keep the pinned Featureful weapon sources unchanged; Gunmod-specific balance differences for these shared weapons are intentionally not overlaid.
- [ ] Complete Gravity Gun interaction with native Featureful projectiles through extension-owned dispatch, without adding SDK virtual hooks.
- [x] Reuse Featureful Knife without copying its source or injecting Gunmod-specific behavior into the SDK.
- [x] Reuse Featureful Shock Rifle and its projectile implementation unchanged.
- [x] Keep unique Gunmod weapons server-authoritative from their extension classes; shared Featureful weapons retain upstream prediction behavior.
- [x] Add an initial server-authoritative Big Cock weapon implementation, legacy classname/ammo aliases, and the expanded 9mm carry cap.
- [ ] Restore `mp_gunmod`, `mp_tolchock` and related optional behavior without modifying Featureful's game initialization or weapon-respawn code.
- [x] Add narrow generic Featureful callbacks for impulse 101 and non-Co-op multiplayer spawn loadout; the Android build applies them temporarily and restores both pinned SDK source files before the integrity check.
- [x] Add the Gunmod flying-crowbar projectile entity; the native Featureful crowbar's secondary-attack trigger is not modified and remains pending.
- [x] Add the Gunmod bottle prop and persistent player sitting state.
- [x] Keep prop and Gravity Gun interactions inside the extension layer; no Featureful base-class hooks or player-class fields are added.
- [ ] Port remaining custom weapons and Gunmod-specific server/shared gameplay systems (see [PORTING_MATRIX.md](PORTING_MATRIX.md)).
- [ ] Port or behaviorally replace the Gunmod client DLL, weapon prediction, events, HUD and input/view effects.
- [x] Inventory the pinned Gunmod Android PAK and implement deterministic build-time extras.pak packaging plus launcher extraction (runtime verification pending).
- [x] Previously compiled the partial server-side slice with the pinned Android toolchain (historical compile result only; not a playable build).
- [ ] Complete server/client/resource/map integration, then package and validate the complete mod in Xash3D FWGS 0.21 on-device.

Older partial-slice APK artifacts are historical only and are not suitable for gameplay testing. APK packaging is currently paused (workflow is manual-only) until the port and runtime checks are ready. Full Gunmod feature parity remains in progress.


## Featureful SDK immutability

The pinned Featureful submodule remains at its reviewed upstream commit and is never committed with local changes. Most Gunmod code is injected into the existing server/client targets through an external CMAKE_PROJECT_INCLUDE overlay. One narrow integration point is required for impulse 101: the build temporarily inserts a generic GameDLL_ExtensionImpulse101 callback in dlls/player.cpp, after Featureful has granted its own weapons and ammo. The exact player.cpp file is backed up and restored on every build exit; the post-build gate verifies the SDK source tree is clean. This adds no Gunmod fields or virtual methods to Featureful classes and does not alter native weapon logic.

Weapons already implemented by Featureful are reused directly: M249, Knife, Shock Rifle, Displacer and Grapple. They are not copied into port/gunmod/, and their upstream gameplay values are not overridden. Only Gunmod-exclusive weapons and systems belong in the extension directory. Any further SDK integration must be justified by a concrete missing extension point and kept similarly narrow; no duplicate native weapon implementations or broad SDK rewrites are permitted.
