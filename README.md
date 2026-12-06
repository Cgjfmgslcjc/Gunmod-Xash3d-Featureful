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

The integration patch registers the gravity gun with Featureful's weapon-feature system and enables it by default. Its grab/push interaction now covers weapons, ammo, items, monsters, props and pushable breakables and hornet projectiles; player dragging is controlled separately by `mp_gravgun_players` and defaults to off. It can be disabled by adding `-gravgun` to `features/featureful_weapons.cfg` in the mod configuration.

## Porting principles

1. Keep the Gunmod gameplay and assets intact unless a change is required for Android compatibility.
2. Use Featureful's current CMake targets and SDK interfaces as the game-DLL integration baseline; do not transplant the old Gunmod build system wholesale.
3. Target the Xash3D FWGS 0.21 engine ABI and library naming scheme.
4. Prefer arm64-v8a first. Do not carry forward obsolete NDK ABI names such as `armeabi` or `armeabi-v7a-hard`.
5. Keep Android packaging separate from engine binaries. The output should be a mod package installable into the Xash3D game-data directory.
6. Every ported server-side feature must have its client-side counterpart where applicable.

## Port coverage

See [PORTING_MATRIX.md](PORTING_MATRIX.md) for the source-by-source inventory of Gunmod weapons, gameplay systems, client DLL/HUD, prediction, events and assets. The current implementation is a partial server-side port, not a complete Gunmod migration.

## Current status

- [x] Target repository created.
- [x] Pin Xash3D FWGS 0.21, Featureful SDK and Gunmod source snapshots.
- [x] Verify the pinned Xash3D commit identifies itself as version 0.21 in its Android build configuration.
- [x] Diff Gunmod against Featureful and classify server/client/shared changes.
- [x] Add the first partial Gunmod weapon/ammo rules adapter for non-Co-op spawn loadouts and allow-list server commands.
- [x] Enable Featureful's existing Gunmod-compatible M249, Knife, Shock Rifle, Displacer and Grapple implementations for the mod.
- [x] Adapt Featureful's M249 firing, ammo, recoil, animation and sound parameters toward Gunmod.
- [x] Restore Gunmod Gravity Gun interactions with Featureful's Displacer Ball and Shock Beam projectiles.
- [x] Adapt Featureful Knife slash/stab damage and secondary-attack timing toward Gunmod.
- [x] Adapt Featureful Shock Rifle fire/recharge timing and projectile spawn offsets toward Gunmod.
- [x] Preserve Gunmod's unpredicted/server-authoritative behavior for the migrated custom weapons through explicit Featureful `UseDecrement() == false` overrides.
- [x] Add an initial server-authoritative Big Cock weapon implementation, legacy classname/ammo aliases, and the expanded 9mm carry cap.
- [x] Connect `mp_gunmod` to Featureful's custom-weapon availability/precache gate and implement `mp_tolchock`'s optional toilet prop on weapon respawn.
- [x] Add an initial BMOD flying crowbar entity port, including Gravity Gun interaction and return-to-weapon behavior.
- [x] Add the Gunmod bottle prop and persistent player sitting state.
- [x] Adapt prop and gravity-gun server code plus common grab/push interaction hooks (ARM64 native compile passed).
- [ ] Port remaining custom weapons and Gunmod-specific server/shared gameplay systems (see [PORTING_MATRIX.md](PORTING_MATRIX.md)).
- [ ] Port or behaviorally replace the Gunmod client DLL, weapon prediction, events, HUD and input/view effects.
- [ ] Inventory all Gunmod assets/configuration/maps and implement a reproducible, rights-aware Android asset delivery path.
- [x] Build the current partial Gunmod server-side port slice and Featureful client as an Android arm64-v8a debug APK with the pinned NDK (source/build validation only; runtime not yet tested).
- [ ] Package a test mod and validate it in Xash3D FWGS 0.21 on-device.

The current partial-slice debug APK is available as a GitHub Actions artifact from [run 47623945460](https://github.com/Cgjfmgslcjc/Gunmod-Xash3d-Featureful/actions/runs/47623945460); it is not a complete Gunmod port and has not been runtime-tested. Full Gunmod feature parity remains in progress.
