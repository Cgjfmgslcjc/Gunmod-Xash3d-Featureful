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

## API compatibility findings\n\nThe first source-level review found that Gunmod's legacy weapon base class, player extension state and prop damage API are incompatible with Featureful's current interfaces. See [PORTING_API_BREAKS.md](PORTING_API_BREAKS.md) for the concrete signatures and required adapters. This is why the legacy Android.mk source list cannot yet be appended directly to Featureful CMake.\n\n## Immediate implementation order

1. Diff the Gunmod-only server files against Featureful headers and class APIs.
2. Start with self-contained entities / weapons (prop, gravgun, AR2 variants, knife, shock rifle, displacer, grapple, bottle, flying crowbar).
3. Port cooperative rules and EntTools after entity/save-restore compatibility is established.
4. Port client events, weapon prediction, HUD and sprite handling in parallel with each weapon.
5. Add source lists to Featureful CMake and make Android arm64-v8a compile/link cleanly.
