# Source inventory: Gunmod vs Featureful

Pinned comparison:
- Gunmod: `nillerusr/gunmod@efc110d0e90d4dc3cebcfdcc3cdecc399cbdd7d1`
- Featureful: `FreeSlave/halflife-featureful@bd4ef3abccb37023c775439ba73fdcf44c5c1e66`

This inventory is based on tracked source paths, not a claim that files with matching names are API-compatible.

## Server-side files present only in Gunmod

These files need review and selective porting into Featureful's server target:

```
dlls/AI_BaseNPC_Schedule.cpp
dlls/BMOD_flyingcrowbar.cpp
dlls/BMOD_flyingcrowbar.h
dlls/ar2.cpp
dlls/big_cock.cpp
dlls/bottle.cpp
dlls/cdll_dll.h
dlls/coop.cpp
dlls/coop_util.h
dlls/customweapons.h
dlls/enttools.cpp
dlls/enttools.h
dlls/gateofbabylon.cpp
dlls/gravgun.cpp
dlls/gravgunmod.cpp
dlls/gravgunmod.h
dlls/gunmod.cpp
dlls/gunmod.h
dlls/mpstubb.cpp
dlls/physcallback.h
dlls/prop.cpp
dlls/prop.h
dlls/shock.cpp
dlls/stats.cpp
dlls/tempmonster.cpp
dlls/unpredictedweapon.cpp
dlls/unpredictedweapon.h
dlls/vector.h
dlls/whandle.h
```

Featureful already has many overlapping weapon implementations and significantly more modern gameplay systems. Same-path files must be diffed and merged rather than overwritten with Gunmod's older versions.

## Client-side paths present only in Gunmod

```
cl_dll/battery.cpp
cl_dll/hud_iface.h
cl_dll/hud_servers.cpp
cl_dll/hud_servers.h
cl_dll/in_defs.h
cl_dll/overview.cpp
cl_dll/overview.h
cl_dll/soundsystem.cpp
cl_dll/tf_defs.h
cl_dll/util_vector.h
```

The shared client source set is comparatively small (68 matching paths in the tracked C++/C/header/text inventory). Featureful has a much larger, newer HUD/VGUI/client feature set. Preserve Featureful's modern HUD and port only Gunmod-specific client behavior.

## Shared-source caution

- `dlls/`: 147 same-path files, 29 Gunmod-only paths, and a substantially larger Featureful-only set. Matching paths do not imply matching contents.
- `cl_dll/`: 68 same-path files, 10 Gunmod-only paths, and many Featureful-only HUD/VGUI files.
- `game_shared/`: only two same-path source/header files in the filtered inventory; Gunmod's older shared layer is structurally different from Featureful's modern shared layer.
- `common/`: 30 matching paths; five Gunmod-only and eight Featureful-only paths.
- `pm_shared/`: Gunmod tracks legacy `.c` files while Featureful uses corresponding `.cpp` files. Do not compile both variants.

## Android-specific conclusions

Gunmod's old NDK makefiles explicitly list legacy ABIs and compiler flags that do not match the current NDK toolchain. Featureful's Gradle/CMake configuration is the correct Android build entry point. Port custom source files into its CMake source lists, then build the client and server shared libraries for arm64-v8a first.

Gunmod's `android/pak` directory contains the original mod asset tree. Preserve its models, sounds, sprites and weapon metadata as mod data; do not bundle engine shared libraries or proprietary Half-Life base-game files into the mod package.

## API compatibility findings

The first source-level review found that Gunmod's legacy weapon base class, player extension state and prop damage API are incompatible with Featureful's current interfaces. See [PORTING_API_BREAKS.md](PORTING_API_BREAKS.md) for the concrete signatures and required adapters. This is why the legacy Android.mk source list cannot yet be appended directly to Featureful CMake.

## Weapon reuse audit

A direct source-path check found several weapons that already have maintained Featureful implementations. These should be reviewed and merged selectively rather than copied over from the older Gunmod code.

| Gunmod weapon/source | Featureful counterpart | Porting treatment |
|---|---|---|
| Displacer (`displacer.cpp`) | `displacer.cpp`, `CConfigurableWeapon` | Reuse Featureful's modern weapon and projectile pipeline; compare Gunmod-only projectile/gravity-gun behavior |
| Grapple (`grapple.cpp`) | `grapple.cpp`, `CBasePlayerWeapon` | Reuse the existing Featureful weapon; port only missing Gunmod-specific behavior |
| Knife (`knife.cpp`) | `knife.cpp`, `CConfigurableWeapon` | Reuse Featureful's configurable melee implementation; compare animations and attack behavior |
| Shock Rifle (`shock.cpp`) | `shockrifle.cpp`, `CConfigurableWeapon` | Map Gunmod-specific differences onto the existing Shock Rifle instead of adding a duplicate weapon |
| AR2 (`ar2.cpp`) | No same-path AR2 source; Featureful has generic `WEAPON_RIFLE` / `WEAPON_RIFLE2` IDs | Dedicated `CAR2Ball` sphere and a first native `CAR2` weapon slice are implemented; client prediction, HUD, primary beam and full asset validation remain |
| Big Cock, Gate of Babylon, Bottle, Flying Crowbar | No same-path implementation found | New server-side ports; classify client events and assets separately |

The existing Featureful Displacer, Grapple, Knife and Shock Rifle are not assumed to be behavior-identical to Gunmod. Their source implementations must be compared before deciding which Gunmod-only mechanics to bring across.

## Current port slice

- `prop.cpp` / `prop.h`: first adaptation of the prop entity's damage, death, radius-damage and active-weapon APIs; fixed the ownership-transfer branch and up-vector helper.
- `gravgun.cpp`: adapted to `CBasePlayerWeapon`, Featureful weapon registration, weapon ID 31, server-authoritative operation, and a corrected attack cooldown.
- Featureful `CBaseEntity`: integration patch adds a default no-op `TouchGravGun` hook and transient `m_iGravGunOwner`; `CProp` opts into the hook.
- Featureful interaction hooks: weapons, ammo pickups, item pickups, monsters, players, pushable breakables and hornet projectiles now implement the Gunmod grab/push stages. Player dragging remains opt-in through `mp_gravgun_players` (default `0`); pushing players is allowed.
- Featureful `AddToFullPack`: restores Gunmod's owner-specific non-solid state and ping/velocity compensation for the locally grabbed entity, using `pfnGetPlayerStats`.
- Featureful weapon registry: adds the `gravgun` feature name (ID 31) and `ar2` (ID 32), enabling both by default so map pickups and give commands pass the Featureful feature gate.
- AR2 weapon: `port/gunmod/ar2.cpp` derives from `CConfigurableWeapon`, binds the `AR2` / `AR2grenades` ammo types, implements the five-pellet primary attack and dedicated energy-sphere secondary attack, and provides the two ammo pickup entities.
- Featureful ammo integration: registers `AR2` with 120 max carry and `AR2grenades` with 3; world precaching includes `ammo_ar2` and `ammo_ar2_altfire`.
- Android CMake hook: the adapted gravity-gun, prop, AR2 weapon and AR2 sphere sources are added to the server target when `GUNMOD_PORT_ENABLE_GRAVGUN=ON`; the integration patch also adapts existing Featureful server files.

The source changes have not yet passed an Android compiler or in-game test. GitHub Actions jobs are still failing before any job steps execute, so no source-level compile result is available.

## Immediate implementation order

1. Resolve the Android CI runner issue or run the documented ARM64 build in an Android NDK environment.
2. Fix any compiler errors in the prop/gravity-gun slice without removing physics behavior.
3. Test pickup, grab, hold, throw, collision, damage, death, save/load and multiplayer ownership.
4. Port the remaining weapons (AR2 variants, Big Cock, Gate of Babylon, Shock Rifle, displacer, knife, grapple, bottle and flying crowbar).
5. Port cooperative rules, player state and EntTools after the entity/save-restore compatibility layer is stable.
6. Port client events, prediction, HUD and sprite handling where each feature requires client-side support.


## AR2 / energy sphere porting status

A dedicated source audit and implementation design is now recorded in [AR2_PORTING_DESIGN.md](AR2_PORTING_DESIGN.md). Gunmod's `CAR2Ball` is a physics-driven, bouncing energy projectile with a timed/water detonation path, high-damage direct contact, two distinct blast-damage bands, custom shockwave effects, and a native Gravity Gun interaction hook. It must remain a dedicated entity; neither Featureful's `CShock` nor `CDisplacerBall` is a behavior-equivalent replacement.

The first server-side AR2Ball implementation is now present in `port/gunmod/ar2ball.h/.cpp` and is included in the Featureful server CMake target by the integration patch. It preserves bounce movement, direct-hit damage, timed/water detonation, two-band blast damage, shockwave cylinders, Gravity Gun ownership/fuse handling, and save/restore. The patch allocates `DMG_DISINTEGRATE` at bit 11 to avoid colliding with Featureful's `DMG_PARALYZE` bit 15. The separate `0002-ar2-disintegration.patch` carries the flag through the gib pipeline and reproduces the glow-shell fade, while retaining Gunmod's disintegration-specific player death-packing branch.

The initial AR2 weapon and ammo server-side slice is now present in `port/gunmod/ar2.cpp` and registered through the Featureful integration patch. The short-lived primary-fire attachment beam is now recreated with a server-replicated CBeam. Client prediction/events, HUD metadata and full asset validation remain outstanding. The source has not been compiled or tested in-game; no ARM64 library or APK build is claimed.
