# Android build and native library layout

## Runtime model

This project targets the Xash3D FWGS Android application as the runtime. The game is an Android game extension, not a standalone engine APK.

Featureful's Android Gradle project invokes its root CMake build. CMake creates two independent shared libraries:

- Server game DLL target: `server`, with `SERVER_LIBRARY_NAME=hl`.
- Client game DLL target: `client`.

On Android, Xash3D's library naming scheme requires the OS and architecture suffix and the Android APK must retain the `lib` prefix. For the primary ABI, the expected packaged paths are:

- `lib/arm64-v8a/libhl_android_arm64.so`
- `lib/arm64-v8a/libclient_android_arm64.so`

These are actual ELF shared objects. A Windows `.dll` is not renamed or loaded on Android.

## Baseline toolchain gate

Run:

```sh
git submodule update --init upstream/halflife-featureful
bash scripts/build-android-baseline.sh
```

The script narrows Featureful's Gradle ABI filter to `arm64-v8a` in the temporary submodule worktree, invokes its existing Gradle/CMake build, copies the debug APK into `dist/`, and checks that both expected game libraries are present in the APK.

This baseline build intentionally does **not** claim that Gunmod gameplay has been ported. It validates the Android toolchain and Xash3D-compatible library packaging before Gunmod-specific code is enabled.

## ABI rollout

1. `arm64-v8a`: required first target.
2. `armeabi-v7a`: add after the ARM64 game libraries and gameplay port are stable.
3. `x86`: optional; not a release blocker.

The APK uses Featureful's existing `useLegacyPackaging = true` setting, which is required for Xash3D game libraries distributed inside an APK.
