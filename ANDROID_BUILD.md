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

## Gunmod Android asset archive

The pinned Gunmod revision contains its Android mod-owned resources under `upstream/gunmod/android/pak/`. The source snapshot has 103 files (about 9.89 MB), covering custom weapon models, weapon sounds, sprites and weapon HUD metadata.

The new packaging scripts reproduce the original Gunmod Android packaging design without committing binary assets to this repository:

- `scripts/package-gunmod-assets.py --check` validates the pinned source asset set and required weapon files.
- `scripts/package-gunmod-assets.py` writes a GoldSrc `PACK` archive named `extras.pak` into Featureful's build-only `android/app/src/main/assets/` directory.
- `scripts/apply-gunmod-assets.py` adapts Featureful's launcher to extract `assets/extras.pak` into its private files directory and pass the absolute path as the `pakfile` launch extra.
- Xash3D FWGS 0.21's existing Android activity maps that extra to `XASH3D_EXTRAS_PAK2`, and the pinned engine mounts that archive in its virtual filesystem.

The PAK is generated from the exact pinned Gunmod submodule at build time. It is not stored in the public integration repository. The archive contains only the mod-owned files under Gunmod's Android PAK; base Half-Life/Valve assets remain external dependencies supplied by the installed base game. Maps, configs and any resources outside the Android PAK still require a separate inventory.

This path is source-checked but **not yet APK-built or runtime-tested**. The missing-resource errors in the supplied engine log are consistent with the earlier build not having this archive installed.

## Gravity-gun and AR2 availability

The Featureful integration patches register the `gravgun` feature name (ID 31), the `ar2` feature name (ID 32), `big_cock` (ID 33), and `gateofbabylon` (ID 34), and enable these staged weapon IDs by default. It also adapts the gravity-gun interaction hook for weapons, ammo, items, monsters, players, pushable breakables and hornet projectiles. Player dragging remains opt-in through the server cvar `mp_gravgun_players` (default `0`); pushing players remains available. The server networking path also restores Gunmod's owner-specific `AddToFullPack` latency compensation so the local client does not collide with its own grabbed entity while the server applies the pull velocity. The AR2 server slice uses weapon ID 32, a five-pellet primary attack, a dedicated `ar2grenade` secondary projectile, and separate `AR2` / `AR2grenades` ammo types (120 / 3 max carry). The second integration patch also restores the disintegration glow/fade on gibs and Gunmod's special player death-packing branch. These are server-side gameplay changes. The original short-lived primary attachment beam is recreated with a server-created CBeam. AR2's generic HUD manifest and sprite-sheet dependencies are now source-validated; beam rendering, weapon selection and ammo-icon display still require runtime confirmation. No separate AR2 client event handler is indicated by the original AR2 source call sites.

## Chinese Android launcher

The integration build replaces Featureful's original minimal English launcher with a Chinese Gunmod home screen. Its installed Android application ID is `com.cgjfmgslcjc.gunmod` (the Java/Gradle namespace remains `su.xash.featureful`). It checks for the installed Xash3D FWGS engine, provides a launch button, editable command-line arguments and a project link. The launcher starts the installed Xash3D 0.21 runtime with `gamedir=valve`; `featureful` is not a real game directory in the user's Xash3D data tree. At launch it copies `extras.pak` to `/storage/emulated/0/xash/gunmod-extras.pak`, a shared path readable by the separate engine process, and passes its absolute path through the `pakfile` intent extra. It requests legacy external-storage permission on Android 6–10 and all-files access on Android 11+. This avoids passing an app-private file path that the engine's different Android UID cannot read. The launcher APK includes the ARM64 client/server game libraries and Gunmod's pinned Android PAK asset set, but still depends on the user's base Valve game assets.

## Android native compile workflow

A separate GitHub Actions workflow, `.github/workflows/android-native-compile.yml`, compiles the ARM64 server and client native libraries when port sources or integration patches change. It runs:

```sh
bash scripts/build-android-baseline.sh --native-only
```

This mode applies the ordered Featureful patches and source adapters, enables the Gunmod server source target, adds the Big Cock configurable weapon parameters to the Featureful client target, and invokes Gradle's `:app:externalNativeBuildDebug` task. It deliberately skips the launcher asset patch, `extras.pak` generation, APK assembly, and APK inspection. The workflow then collects `libhl_android_arm64.so` and `libclient_android_arm64.so`, checks their ELF machine type is AArch64, and uploads them as a 14-day GitHub Actions artifact named `gunmod-native-arm64-<commit>`. The latest complete ARM64 native-only build was validated by run [48556913668](https://github.com/Cgjfmgslcjc/Gunmod-Xash3d-Featureful/actions/runs/48556913668), commit `c3dfeae727d50d4c4d980a3428684b024e53bccc`. [Download the ARM64 native libraries](https://github.com/Cgjfmgslcjc/Gunmod-Xash3d-Featureful/actions/runs/48556913668/artifacts/16409649023): artifact ID `16409649023`, 30,925,115 bytes, expires 2026-12-24. The server library SHA-256 is `18349b79e70a7467c4904968f682cd47dc00250787efd9850a1f4b399e80919e`; the client library SHA-256 is `d05cd080e14c31130ec56b4dd3bfacc74a5913d84aea322849c46d6a6670765b`; archive SHA-256 is `b649259e591bf6557931fc0bcf5065ecacb6ce84d6807c54056fba8ceaf7eca8`. ELF inspection confirms ARM64 shared objects and expected GameDLL entry points. It remains a native-library artifact; the Chinese launcher and asset-integrated APK are built separately, and gameplay still requires device testing.

## Android APK packaging and test build

Initialize the exact pinned sources and run the source/asset checks:

```sh
git submodule update --init upstream/xash3d-fwgs upstream/gunmod
git submodule update --init --recursive upstream/halflife-featureful
bash scripts/verify-upstreams.sh
```

The APK workflow applies the Featureful source adapters, replaces the original launcher with the Chinese Gunmod UI, generates `extras.pak` from the pinned Gunmod Android assets, compiles the ARM64 libraries, assembles the APK, and verifies that it contains both game libraries and the resource archive.

The first successful Chinese-launcher APK build was run [48556913547](https://github.com/Cgjfmgslcjc/Gunmod-Xash3d-Featureful/actions/runs/48556913547), commit `c3dfeae727d50d4c4d980a3428684b024e53bccc`; this was the pre-runtime-fix package and must not be used for further testing. The next APK includes the shared-storage PAK path, `valve` game directory, and new application ID. The fixed package must pass ARM64 native and APK inspections before distribution.

Native compilation and APK packaging are now verified. Full Gunmod parity and in-game behavior are still being tested feature by feature.

## ABI rollout

1. `arm64-v8a`: required first target.
2. `armeabi-v7a`: add after the ARM64 game libraries and gameplay port are stable.
3. `x86`: optional; not a release blocker.

The APK uses Featureful's existing `useLegacyPackaging = true` setting, which preserves the game libraries in the expected APK layout.
