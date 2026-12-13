# Android build and native library layout

## Runtime and SDK relationship

The runtime engine target is **Xash3D FWGS 0.21**. The integration repository pins the engine source at:

```
d6b54aaf6c1d8518e08404a842f3f6ee02cef3cc
```

The pinned engine commit's `android/app/build.gradle.kts` declares `versionName = "0.21-" + getGitHash()`. This verifies the engine version line rather than inferring it from a build number.

Half-Life Featureful is the game-DLL SDK and Android mod-extension project. Its Android Gradle project builds the Featureful client/server game libraries and mod launcher extension; it does **not** rebuild or replace the installed Xash3D engine APK. The Featureful Android manifest queries the `su.xash.engine` runtime package and declares its mod intent integration. Install a compatible Xash3D FWGS 0.21 runtime on the device before testing the resulting mod extension.

The pinned Featureful source snapshot is:

```
069f754d87b6a0a8005458dae844b63610d42571
```

The engine snapshot is from 2026-10-21; the Featureful snapshot is from 2026-12-11 (latest upstream `featureful` branch commit at the time of this update). Keep these pins explicit and review compatibility changes before advancing either one. See [ENGINE_ABI_AUDIT.md](ENGINE_ABI_AUDIT.md) for the engine callback-table comparison and the remaining declaration-level ABI caveat.

## Native game libraries and strict client/server boundary

Featureful's CMake build creates two independent shared libraries:

- Server game target: `server`. The external Gunmod overlay adds all Gunmod gameplay, weapons, entities and server rules here.
- Client game target: `client`. It receives **no Gunmod additions**: no Gunmod translation units, metadata mirrors, include directories or compile definitions. Its sources remain the pinned Featureful SDK client sources.

The build-time adapters modify only server-side Featureful translation units (`game.cpp`, `multiplay_gamerules.cpp`, `world.cpp` and `player.cpp`). The shared `dlls/crowbar.cpp` adapter is deliberately disabled because Featureful also compiles that source into its client library.

On Android, Xash3D's library naming scheme requires the OS and architecture suffix, and the APK retains the `lib` prefix. ARM64 paths include:

- `lib/arm64-v8a/libhl_android_arm64.so`
- `lib/arm64-v8a/libclient_android_arm64.so`

The same two SDK game-library targets are built for `armeabi-v7a`, `x86` and `x86_64` when the pinned SDK and NDK support them. These are ELF shared objects; Windows `.dll` files are not used on Android.

## Runtime assets

The launcher does not copy, extract, mount or validate `extras.pak`. It also does not request shared-storage permissions for resource installation, and resource availability is not a condition for starting Xash3D. Gunmod models, sounds, sprites and HUD metadata must be provided separately in the game data directory. Missing files may cause missing in-game assets, but the launcher itself will still start the engine.

## Gravity-gun and AR2 availability

The Featureful integration patches register the `gravgun` feature name (ID 31), the `ar2` feature name (ID 32), `big_cock` (ID 33), and `gateofbabylon` (ID 34), and enable these staged weapon IDs by default. It also adapts the gravity-gun interaction hook for weapons, ammo, items, monsters, players, pushable breakables and hornet projectiles. Player dragging remains opt-in through the server cvar `mp_gravgun_players` (default `0`); pushing players remains available. The server networking path also restores Gunmod's owner-specific `AddToFullPack` latency compensation so the local client does not collide with its own grabbed entity while the server applies the pull velocity. The AR2 server slice uses weapon ID 34, a five-pellet primary attack, a dedicated `ar2grenade` secondary projectile, and separate `AR2` / `AR2grenades` ammo types (120 / 3 max carry). The second integration patch also restores the disintegration glow/fade on gibs and Gunmod's special player death-packing branch. These are server-side gameplay changes. The original short-lived primary attachment beam is recreated with a server-created CBeam. AR2's generic HUD manifest and sprite-sheet dependencies are now source-validated; beam rendering, weapon selection and ammo-icon display still require runtime confirmation. No separate AR2 client event handler is indicated by the original AR2 source call sites.

## Chinese Android launcher

The integration build replaces Featureful's original minimal English launcher with a Chinese Gunmod home screen. Its installed Android application ID is `com.cgjfmgslcjc.gunmod` (the Java/Gradle namespace remains `su.xash.featureful`). It checks for the installed Xash3D FWGS engine, provides a launch button, editable command-line arguments and a project link. The launcher starts the installed Xash3D 0.21 runtime with `gamedir=valve`; `featureful` is not a real game directory in the user's Xash3D data tree. At launch it copies `extras.pak` to `/storage/emulated/0/xash/gunmod-extras.pak`, a shared path readable by the separate engine process, and passes its absolute path through the `pakfile` intent extra. It requests legacy external-storage permission on Android 6–10 and all-files access on Android 11+. This avoids passing an app-private file path that the engine's different Android UID cannot read. The launcher APK includes the ARM64 client/server game libraries and Gunmod's pinned Android PAK asset set, but still depends on the user's base Valve game assets.

## Android native compile workflow

The separate `.github/workflows/android-native-compile.yml` workflow builds each supported Android ABI in its own matrix job. Each job compiles the Featureful server and stock client libraries; the artifact contains both outputs for that ABI. The build command is:

```sh
bash scripts/build-android-baseline.sh --native-only --abi arm64-v8a
```

Replace the ABI with `armeabi-v7a`, `x86` or `x86_64` to build the other targets. Native-only mode skips APK packaging. The workflow verifies the ELF machine type for each ABI and uploads a separate 14-day artifact named `gunmod-native-<abi>-<commit>`. These are native-library artifacts, not installable APKs.

## Android APK packaging and test build

Initialize the exact pinned sources and run the source/asset checks:

```sh
git submodule update --init upstream/xash3d-fwgs upstream/gunmod
git submodule update --init --recursive upstream/halflife-featureful
bash scripts/verify-upstreams.sh
```

The APK workflow applies only server-side Featureful adapters, preserves the original Featureful SDK launcher and client sources, compiles the server extension plus stock client library for all four Android ABIs, assembles the APK, and verifies that both game libraries are present for each ABI. Gradle's standard `assembleDebug` configuration applies the normal Android debug signing key; no custom release keystore or signing secret is used.

A multi-ABI test APK is uploaded as the GitHub Actions artifact `gunmod-featureful-partial-multiabi` after the workflow completes. The APK retains the original Featureful SDK launcher and contains the compiled game libraries. Device runtime testing is still required.

Native compilation and APK packaging are now verified. Full Gunmod parity and in-game behavior are still being tested feature by feature.

## Android ABI targets

1. `arm64-v8a`: primary 64-bit ARM target.
2. `armeabi-v7a`: 32-bit ARM compatibility.
3. `x86`: 32-bit Intel/AMD compatibility.
4. `x86_64`: 64-bit Intel/AMD compatibility.

Each ABI is compiled and ELF-checked independently. An ABI is only considered supported after its native build job succeeds; unsupported upstream dependencies must be reported rather than silently omitted.

The APK uses Featureful's existing `useLegacyPackaging = true` setting, which preserves the game libraries in the expected APK layout.


## Co-op test configuration

The launcher now defaults to the pinned Featureful SDK's native basic co-op mode:

```
-console -log +deathmatch 1 +coop 1 +mp_friendlyfire 0
```

This selects Featureful multiplayer rules with co-op enabled. The SDK already handles `info_player_coop` spawn selection, teammate relationships, monster allowance and its native respawn path. Friendly fire is disabled for teammates. This is deliberately a minimal compatibility mode; Gunmod's extended checkpoint menus, persistent cross-map player positions/inventory, reconnect state, pause voting and special transition handling are not included. The launcher argument editor can be used to remove these flags for a single-player test.

