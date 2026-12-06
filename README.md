# Gunmod Xash3D Featureful

Gunmod port targeting **Android first**, using:

- Xash3D FWGS as the runtime engine.
- Half-Life Featureful as the modern game-DLL / Android build-system base.
- nillerusr/gunmod as the feature source.

## Android-first target

The primary deliverable is an Android-compatible GoldSrc game mod package for Xash3D FWGS, with ARM64 (arm64-v8a) as the first ABI and ARMv7 (armeabi-v7a) as a secondary compatibility target where upstream dependencies permit it.

This is not intended to be a replacement Android launcher. The game DLLs and mod assets must be loadable by the installed Xash3D FWGS Android app.

## Android native libraries

Android builds must produce ELF shared objects, not Windows DLLs. The primary ABI is expected to package `libhl_android_arm64.so` (server game library) and `libclient_android_arm64.so` (client game library) under `lib/arm64-v8a/`. See [ANDROID_BUILD.md](ANDROID_BUILD.md) for the Android build gate and naming details.

## Upstream source pins

| Component | Repository | Ref |
|---|---|---|
| Engine | https://github.com/FWGS/xash3d-fwgs | master |
| Featureful SDK | https://github.com/FreeSlave/halflife-featureful | featureful |
| Gunmod | https://github.com/nillerusr/gunmod | gravgun |

The upstreams are kept as separate sources so their licenses, history, and update paths remain traceable. Do not copy proprietary Half-Life game data into this repository.

## Porting principles

1. Keep the Gunmod gameplay and assets intact unless a change is required for Android compatibility.
2. Use Featureful's current CMake targets and SDK interfaces as the integration baseline; do not transplant the old Gunmod build system wholesale.
3. Preserve Xash3D FWGS library naming and ABI expectations.
4. Prefer arm64-v8a first. Do not carry forward obsolete NDK ABI names such as `armeabi` or `armeabi-v7a-hard`.
5. Keep Android packaging separate from engine binaries. The output should be a mod directory / archive that can be installed into the Xash3D game-data directory.
6. Every ported server-side feature must have its client-side counterpart where applicable.

## Current status

- [x] Target repository created.
- [x] Android-first target and upstream source pins documented.
- [x] Import and pin the three upstream source trees.
- [x] Diff Gunmod against Featureful and classify server/client/shared changes.
- [x] Port initial prop + gravity-gun server source to Featureful interfaces (compile verification pending).
- [ ] Port remaining server DLL and shared gameplay code.
- [ ] Port client DLL, HUD, weapon prediction, and events.
- [ ] Migrate Android asset packaging.
- [ ] Build arm64-v8a game libraries with the current Android NDK.
- [ ] Package a test mod and validate it in Xash3D FWGS on-device.

No working APK or game DLL is claimed until the Android build and runtime checks pass.
