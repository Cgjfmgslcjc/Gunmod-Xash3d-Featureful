# Gunmod extension layer

This directory contains only Gunmod-owned additions. It is compiled into the pinned Featureful server/client targets by the external CMake overlay at `cmake/GunmodProjectInclude.cmake`. The build must not apply patches to, rewrite, or commit changes under `upstream/halflife-featureful`.

## Reuse Featureful; do not duplicate it

These weapons already exist in the pinned Featureful SDK and are used directly from upstream:

- M249 — `dlls/m249.cpp`
- Knife — `dlls/knife.cpp`
- Shock Rifle — `dlls/shockrifle.cpp` and `dlls/shockbeam.cpp`
- Displacer — `dlls/displacer.cpp` and `dlls/displacerball.cpp`
- Grapple — `dlls/grapple.cpp` and its target/tip sources

There are no copies of these weapon implementations in this directory. Their Featureful source and default behavior are intentionally left unchanged. If Gunmod has different balance or timing values, those differences are not reintroduced by patching the SDK's native weapon files.

## Gunmod-exclusive additions

- `gravgun.cpp`: Gunmod Gravity Gun weapon. It uses Featureful's `CBasePlayerWeapon` interface and an extension-owned interaction dispatcher. The dispatcher currently has explicit handlers for Gunmod's `prop` and `ar2grenade` entities and generic physics handling; native Featureful projectiles and all entity categories still require parity work.
- `ar2.cpp`: shared AR2 weapon registration and shared firing/reload metadata. It is compiled into both DLLs, but contains no ammo pickup, beam construction or energy-ball implementation.
- `ar2_server.cpp`, `ar2_server.h`: server-only AR2 services for ammo registration, muzzle-to-impact beam creation and energy-ball launch. The shared weapon calls this narrow API only under `#ifndef CLIENT_DLL`.
- `ar2_ammo.cpp`: server-only `ammo_ar2` and `ammo_ar2_altfire` pickup entities. A compile-time guard rejects accidental client compilation.
- `ar2ball.cpp`, `ar2ball.h`: the authoritative AR2 energy sphere, including movement, direct-hit disintegration, gravgun interaction and the two-band blast. Direct-hit disintegration is reproduced in the extension layer by applying the original short-lived glow-shell/fade treatment only to gibs spawned by that AR2 impact. This does not modify Featureful's shared GibMonster pipeline. HUD, prediction, projectile and visual behavior still need in-game validation.
- `big_cock.cpp`: Gunmod-exclusive configurable weapon. It is compiled into both server and client targets so Featureful's existing configurable-weapon event protocol can resolve its parameters.
- `gateofbabylon.cpp`: Gunmod-exclusive Gate of Babylon weapon, portals and bolt projectiles.
- `prop.cpp`, `prop.h`: Gunmod physics prop entity and its custom impact/respawn behavior.
- `bottle.cpp`: Gunmod bottle prop and sitting interaction state, stored in an entity user field rather than adding a member to Featureful's player class.
- `flying_crowbar.cpp`: Gunmod thrown-crowbar projectile entity. The native Featureful crowbar is not patched to add the original secondary-attack trigger; that input integration remains pending.
- `gmgrenade.cpp`, `gmgrenade.h`: Gunmod grenade-specific entity behavior.
- `gunmod_rules.cpp`, `gunmod_rules.h`: extension-owned CVar, ammo-capacity and server-command helpers. `mp_gunmod` gates the four Gunmod-exclusive weapons during server precaching; Featureful-native weapons reused by the port are not affected. They do not patch Featureful's game initialization or multiplayer spawn code.

Original Gunmod entity and weapon classnames are preserved (for example, `weapon_gravgun`, `weapon_ar2`, `ar2grenade`, `ammo_ar2`, and `ammo_ar2_altfire`). Do not invent replacement classnames when an upstream classname exists. The numeric weapon-info slots are an internal compatibility detail: original Gunmod IDs 17-20 collide with Featureful's native Eagle, Pipewrench, M249, and Displacer, and slot 31 is reserved for the suit. Therefore the four Gunmod-only weapons use free Featureful slots 32-35, declared only in `gunmod_weapon_ids.h`; Featureful's shared `weapon_ids.h` remains untouched.

## Build boundary

The Android build passes `CMAKE_PROJECT_INCLUDE` pointing at `cmake/GunmodProjectInclude.cmake`. That file defers `target_sources()` until Featureful has created its server/client targets. It only attaches extension-owned translation units and include paths. Temporary Android Gradle arguments are restored at build exit, and the build verifies the Featureful C++/CMake directories and Gradle build files are clean.

The build is considered invalid if it:
- applies a patch to the Featureful submodule;
- rewrites Featureful C++ sources or headers;
- injects Gunmod weapon IDs into Featureful's `game_shared/weapon_ids.h`;
- adds Gunmod hooks to Featureful base classes;
- duplicates an existing Featureful weapon implementation under `port/gunmod/`.

The verification script checks the upstream submodule's tracked worktree is clean and checks the duplicate-weapon exclusions. ARM64 compilation and in-game behavior are separate validation gates.


### Co-op and flying crowbar test support

The test launcher defaults to Featureful's native co-op mode using `+deathmatch 1 +coop 1 +mp_friendlyfire 0`. This reuses the pinned SDK's existing `info_player_coop` spawn selection, teammate relationship, monster and respawn behavior. It does not port Gunmod's separate checkpoint, cross-map persistence, reconnect, pause or vote systems.

The flying-crowbar entity is now paired with an extension-owned input monitor. The monitor watches the active player's secondary-attack button while `weapon_crowbar` is selected, creates the projectile and removes the crowbar from inventory. This is intentionally implemented without changing the native Featureful crowbar class or adding SDK virtual hooks. Verify the input monitor activation and projectile behavior on-device.
