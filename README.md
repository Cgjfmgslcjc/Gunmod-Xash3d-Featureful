# Gunmod Xash3D Featureful

Gunmod port targeting **Android first**, using:

- Xash3D FWGS 0.21 as the runtime engine.
- Half-Life Featureful as the modern game-DLL SDK and Android mod-launcher/build-system base.
- nillerusr/gunmod as the feature source.

## License

Original project code authored for Gunmod Xash3D Featureful is licensed under the **GNU General Public License v3.0 (GPL-3.0)**. See [LICENSE](LICENSE) for the full license text.

This project incorporates or references upstream components. The project-level GPL-3.0 notice does not replace, expand, or override the licenses of Gunmod, Valve/Featureful SDK, Xash3D FWGS, third-party dependencies, or separately licensed assets. Preserve their original notices and follow the applicable terms; see [THIRD_PARTY_LICENSES](THIRD_PARTY_LICENSES/README.md).

See [AUTHORS.md](AUTHORS.md) for project roles and AI-assisted development acknowledgement. ChatGPT (OpenAI) is credited as an AI coding assistant; this is an acknowledgement, not a claim that an AI is a legal copyright holder or that OpenAI endorses the project.

## Android-first target

The primary deliverable is an Android-compatible GoldSrc game mod package for the Xash3D FWGS 0.21 Android runtime, with ARM64 (arm64-v8a), ARMv7 (armeabi-v7a), x86 and x86_64 Android ABIs enabled where the pinned upstream toolchain supports them.

The Featureful Android project builds the Featureful mod extension and its game libraries; it is not a replacement for the Xash3D engine APK. The target device must have a compatible Xash3D FWGS 0.21 runtime installed.

## Android native libraries

Android builds must produce ELF shared objects, not Windows DLLs. Gunmod extension code is compiled into the server game library only. The client game library is built from the unmodified Featureful SDK sources, with no Gunmod client translation units, metadata mirrors, include paths or compile definitions. APK packaging targets `arm64-v8a`, `armeabi-v7a`, `x86` and `x86_64` where upstream builds succeed. See [ANDROID_BUILD.md](ANDROID_BUILD.md) for the build gate and runtime relationship.

## SoHL Android GameDLL compatibility aliases

The Android server build also emits three small Xash3D GameDLL aliases for common Spirit of Half-Life family game directories:

- `libopfor_android_arm64.so` — Opposing Force (`gamedll_linux` normally names `opfor.so`).
- `libbshift_android_arm64.so` — Blue Shift (`gamedll_linux` normally names `bshift.so`).
- `libspirit_android_arm64.so` — Spirit of Half-Life (`gamedll_linux` normally names `spirit.so`).

These are ELF dependency shims, not copied GameDLLs: each alias records `libhl_android_arm64.so` as a dynamic dependency so Xash3D's symbol lookup can resolve the shared GameDLL entry points from the main Featureful/Gunmod server library. CI verifies the alias filenames, architecture, `DT_NEEDED` dependency and required GameDLL exports. This is a compatibility mechanism for these three ABI-compatible games, not a guarantee that arbitrary third-party GameDLLs can be replaced by the Half-Life server library.

## Android launcher

The Chinese Gunmod launcher uses a black/gray theme and starts the installed Xash3D FWGS runtime directly. It does not extract or mount a resource archive, request shared-storage permissions for that purpose, or block startup when resources are unavailable. Gunmod resource files must be supplied separately in the game data directory; missing resources may affect in-game models, sounds, sprites or HUD elements, but do not prevent the launcher from starting the engine.

The launcher footer credits “由小古攵和GPT创作”.

## Upstream source pins

These are exact, reproducible commits, not floating branch names:

| Component | Repository | Branch | Pinned commit |
|---|---|---|---|
| Engine runtime reference | https://github.com/FWGS/xash3d-fwgs | `master` | `3372becffbaa5ed0cf004c153a3b8f3eca9f3f42` |
| Featureful SDK | https://github.com/FreeSlave/halflife-featureful | `featureful` | `5809b709d8d5588a19d13d84e6e67a5d0c8063ca` |
| Gunmod | https://github.com/nillerusr/gunmod | `gravgun` | `efc110d0e90d4dc3cebcfdcc3cdecc399cbdd7d1` |

The pinned Xash3D commit is from 2026-12-05. Its Android Gradle configuration sets `versionName = "0.21-" + getGitHash()`, confirming that this is the 0.21 engine line. The pinned Featureful commit is from 2026-12-21. The two upstreams are deliberately pinned separately so their source history and compatibility can be reviewed. Do not replace these pins with unreviewed floating branch heads.

## Engine interface audit

See [ENGINE_ABI_AUDIT.md](ENGINE_ABI_AUDIT.md) for the pinned Featureful/Xash3D 0.21 engine callback-table comparison and remaining ABI caveats.

## Gravity-gun availability

The Gravity Gun is a Gunmod-owned weapon compiled by the external CMake overlay. Its current extension-owned dispatcher has explicit handlers for the Gunmod prop, AR2 sphere and Gate of Babylon bolt plus generic physics handling; parity for native Featureful projectiles and all entity categories remains incomplete. No virtual hook is added to Featureful base classes.

## Porting principles

1. Keep the Gunmod gameplay and assets intact unless a change is required for Android compatibility.
2. Use Featureful's current CMake targets and SDK interfaces as the game-DLL integration baseline; do not transplant the old Gunmod build system wholesale.
3. Target the Xash3D FWGS 0.21 engine ABI and library naming scheme.
4. Keep Gunmod additions server-authoritative; never inject Gunmod code into the Featureful client library. Build Android ABIs `arm64-v8a`, `armeabi-v7a`, `x86` and `x86_64` where supported. Do not carry forward obsolete NDK ABI names such as `armeabi` or `armeabi-v7a-hard`.
5. Keep Android packaging separate from engine binaries. The output should be a mod package installable into the Xash3D game-data directory.
6. The client `.so` remains the original Featureful SDK client build. Client-side prediction, HUD and input extensions are intentionally not injected; any feature requiring custom client code must be designed to work with the stock client or remain unavailable.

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
- [x] Remove launcher-side resource archive extraction and the startup failure gate; resource availability no longer controls whether Xash3D launches.
- [x] Previously compiled the partial server-side slice with the pinned Android toolchain (historical compile result only; not a playable build).
- [ ] Complete server/client/resource/map integration, then package and validate the complete mod in Xash3D FWGS 0.21 on-device.

The APK workflow now packages a multi-ABI partial test build on relevant integration changes. It is not a complete standalone game: the installed Xash3D FWGS 0.21 runtime and the user's base Valve game assets are still required. Full Gunmod feature parity and on-device runtime validation remain in progress.


## Featureful SDK immutability

The pinned Featureful submodule remains at its reviewed upstream commit and is never committed with local changes. The external `CMAKE_PROJECT_INCLUDE` overlay attaches Gunmod translation units, include paths and compile definitions to the `server` target only. The `client` target receives no Gunmod sources, include paths or compile definitions; its source set remains the stock Featureful SDK client. Temporary adapters touch only server-side GameDLL files (`dlls/game.cpp`, `dlls/multiplay_gamerules.cpp`, `dlls/world.cpp` and `dlls/player.cpp`), are backed up and restored on every build exit, and are checked by the post-build SDK cleanliness gate. No Gunmod gameplay implementation is compiled into `libclient_android*.so`.

Weapons already implemented by Featureful are reused directly: M249, Knife, Shock Rifle, Displacer and Grapple. They are not copied into port/gunmod/, and their upstream gameplay values are not overridden. Only Gunmod-exclusive weapons and systems belong in the extension directory. Any further SDK integration must be justified by a concrete missing extension point and kept similarly narrow; no duplicate native weapon implementations or broad SDK rewrites are permitted.

## HUD Colorful 模式进度（2026-12-20）

- [x] 新增服务端 CVar：`hud_colorful_mode`，默认值为 `0`。
- [x] 保留原有彩虹循环模式（0）。
- [x] 新增呼吸效果（1）、RGB 脉冲（2）、多色渐变（3）和随机跳色（4）。
- [x] 新增红、橙、黄、绿、青、蓝、紫、粉及灰阶九种色系（5–13），各色系在深浅之间循环。
- [x] 保留 `hud_colorful` 总开关和 `hud_colorful_speed` 速度控制。
- [x] 本次仅修改服务端模式计算及构建审计，不修改 HUD 客户端接收器。
- [x] 模式 1 更新为彩虹色相平滑切换，并叠加独立的明暗呼吸曲线；仍由服务端每 0.1 秒同步颜色。
- [x] 本次修改仅涉及服务端颜色计算与 README，不改动客户端接收器。
- [ ] 等待本次 ARM64 CI 编译，并进行模式 1 的游戏内验证。

模式编号：
| 数值 | 效果 |
|---|---|
| 0 | 彩虹循环 |
| 1 | 彩虹色相平滑切换，并同步进行明暗呼吸 |
| 2 | RGB 脉冲 |
| 3 | 多色渐变 |
| 4 | 随机跳色 |
| 5 | 红色系深浅 |
| 6 | 橙色系深浅 |
| 7 | 黄色系深浅 |
| 8 | 绿色系深浅 |
| 9 | 青色系深浅 |
| 10 | 蓝色系深浅 |
| 11 | 紫色系深浅 |
| 12 | 粉色系深浅 |
| 13 | 灰阶深浅 |

## Cbot 模块（服务端 AI）

- Cbot 是整个 Bot AI 模块的名称，不是单个 Bot 的游戏内昵称；每个 Bot 实例仍使用独立名称。
- Bot 识别到玩家名 `Cgjfmgslcjc` 时，可触发 Cbot 专属互动台词。
- Gate of Babylon 的 Bot 瞄准以实际传送门发射点为基准，避免直接使用玩家准心方向造成弹道偏移。


## Third-party licensing and resource provenance

See [THIRD_PARTY_LICENSES/README.md](THIRD_PARTY_LICENSES/README.md) for upstream license notices and component boundaries. The binary assets in the original Gunmod repository are tracked separately in [THIRD_PARTY_LICENSES/RESOURCE_ASSET_AUDIT.md](THIRD_PARTY_LICENSES/RESOURCE_ASSET_AUDIT.md); their redistribution rights are not assumed from the Gunmod source-code license.
