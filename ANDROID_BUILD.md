# Android build and native library layout

## Runtime and SDK relationship

The runtime engine target is **Xash3D FWGS 0.21**. The integration repository pins the engine source at:

```
3372becffbaa5ed0cf004c153a3b8f3eca9f3f42
```

The pinned engine commit's `android/app/build.gradle.kts` declares `versionName = "0.21-" + getGitHash()`. This verifies the engine version line rather than inferring it from a build number.

Half-Life Featureful is the game-DLL SDK and Android mod-extension project. Its Android Gradle project builds the Featureful client/server game libraries and mod launcher extension; it does **not** rebuild or replace the installed Xash3D engine APK. The Featureful Android manifest queries the `su.xash.engine` runtime package and declares its mod intent integration. Install a compatible Xash3D FWGS 0.21 runtime on the device before testing the resulting mod extension.

The pinned Featureful source snapshot is:

```
bd4ef3abccb37023c775439ba73fdcf44c5c1e66
```

Both the engine and Featureful snapshots are from 2026-12-05. Keep these pins explicit and review compatibility changes before advancing either one. See [ENGINE_ABI_AUDIT.md](ENGINE_ABI_AUDIT.md) for the engine callback-table comparison and the remaining declaration-level ABI caveat.

## Native game libraries

Featureful's CMake build creates two independent shared libraries:

- Server game DLL target: `server`, with `SERVER_LIBRARY_NAME=hl`.
- Client game DLL target: `client`.

On Android, Xash3D's library naming scheme requires the OS and architecture suffix, and the APK must retain the `lib` prefix. For the primary ABI, the expected packaged paths are:

- `lib/arm64-v8a/libhl_android_arm64.so`
- `lib/arm64-v8a/libclient_android_arm64.so`

These are actual ELF shared objects. A Windows `.dll` is not renamed or loaded on Android.

## Gravity-gun and AR2 availability

The Featureful integration patch registers the `gravgun` feature name (ID 31) and the `ar2` feature name (ID 32), and enables both new weapon IDs by default. It also adapts the gravity-gun interaction hook for weapons, ammo, items, monsters, players, pushable breakables and hornet projectiles. Player dragging remains opt-in through the server cvar `mp_gravgun_players` (default `0`); pushing players remains available. The server networking path also restores Gunmod's owner-specific `AddToFullPack` latency compensation so the local client does not collide with its own grabbed entity while the server applies the pull velocity. The AR2 server slice uses weapon ID 32, a five-pellet primary attack, a dedicated `ar2grenade` secondary projectile, and separate `AR2` / `AR2grenades` ammo types (120 / 3 max carry). The second integration patch also restores the disintegration glow/fade on gibs and Gunmod's special player death-packing branch. These are server-side gameplay changes. The original short-lived primary attachment beam is now recreated with a server-replicated CBeam; client events and HUD metadata remain pending.

## Gravity-gun, prop and AR2 compile gate

Initialize the exact pinned sources and run the ARM64 build:

```sh
git submodule update --init upstream/xash3d-fwgs upstream/gunmod
git submodule update --init --recursive upstream/halflife-featureful
bash scripts/verify-upstreams.sh
bash scripts/build-android-baseline.sh
```

The script narrows Featureful's Gradle ABI filter to `arm64-v8a`, applies the ordered integration patches for the adapted `CProp` entity, gravity-gun weapon, AR2 weapon, dedicated AR2 energy sphere and disintegration behavior, enables these sources in the server target, invokes the existing Featureful Gradle/CMake build, and checks that both expected game libraries are present in the generated APK.

This is the first **gravity-gun / prop / AR2 native compile gate**, not a complete gameplay port. The server `.so` includes the adapted prop, gravity gun, AR2 weapon, ammo pickups and energy sphere; Featureful's entity and weapon registries connect them at runtime. A successful APK build will prove that this source slice compiles and packages, but it will not prove that the gameplay loops, client effects or HUD work in-game.

## ABI rollout

1. `arm64-v8a`: required first target.
2. `armeabi-v7a`: add after the ARM64 game libraries and gameplay port are stable.
3. `x86`: optional; not a release blocker.

The APK uses Featureful's existing `useLegacyPackaging = true` setting, which preserves the game libraries in the expected APK layout.
