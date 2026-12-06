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

## Gravity-gun and prop compile gate

Run:

```sh
git submodule update --init upstream/halflife-featureful
bash scripts/build-android-baseline.sh
```

The script narrows Featureful's Gradle ABI filter to `arm64-v8a`, applies the integration-only CMake hook for the adapted `CProp` entity and gravity-gun weapon, enables both sources in the server target, invokes the existing Gradle/CMake build, and checks that both expected game libraries are present in the APK.

This is the first **gravity-gun-and-prop native compile gate**, not a complete gameplay port. The prop entity and gravity-gun weapon are compiled into the server `.so`; the Featureful entity hook and new weapon ID connect them at runtime. A successful APK build will prove that this first source slice compiles and packages; it will not prove that the gravity-gun gameplay loop works in-game.

## ABI rollout

1. `arm64-v8a`: required first target.
2. `armeabi-v7a`: add after the ARM64 game libraries and gameplay port are stable.
3. `x86`: optional; not a release blocker.

The APK uses Featureful's existing `useLegacyPackaging = true` setting, which is required for Xash3D game libraries distributed inside an APK.
