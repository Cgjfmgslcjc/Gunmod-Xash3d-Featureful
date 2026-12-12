# AR2 Port Status and Validation

## Scope and pinned sources

This document tracks the actual Gunmod AR2 port into the pinned Featureful SDK for Xash3D FWGS 0.21, targeting Android ARM64.

- Gunmod source: `nillerusr/gunmod@efc110d0e90d4dc3cebcfdcc3cdecc399cbdd7d1`, `dlls/ar2.cpp`
- Featureful source: `FreeSlave/halflife-featureful@bd4ef3abccb37023c775439ba73fdcf44c5c1e66`
- Extension weapon ID: `WEAPON_AR2 = 34`. The original Gunmod ID 19 conflicts with Featureful's M249.
- Weapon classname: `weapon_ar2`
- Projectile classname: `ar2grenade`

## Implemented code

### Weapon: `port/gunmod/ar2.cpp`

- Registered through Featureful's `LINK_WEAPON_TO_CLASS` as `CAR2`.
- Uses `CConfigurableWeapon` for Featureful's weapon lifecycle and parameter handling.
- 30-round magazine; original view, player and world model paths.
- Primary fire: five MP5-style pellets, 3-degree spread, 8192-unit range, 3 damage per pellet, 0.1-second interval.
- Server-created replicated attachment beam using `sprites/xbeam1.spr`, with the original attachment, sine flag, width/brightness and 0.05-second lifetime.
- Secondary fire launches the dedicated energy-ball entity at 1600 units/second with a five-second fuse; primary and secondary cooldowns are 1 and 2 seconds.
- Reload and idle animation paths are implemented.
- Original pickup classnames `ammo_ar2` and `ammo_ar2_altfire` are registered in server-only translation units.

### Projectile: `port/gunmod/ar2ball.h/.cpp`

- Dedicated `CAR2Ball` entity; it does not substitute Featureful's generic grenade or shock projectile.
- `MOVETYPE_BOUNCE`, `SOLID_BBOX`, 8-unit hull, gravity 0.0005, zero friction, original model and additive/distortion rendering.
- Five-second fuse, water detonation, out-of-world cleanup and direct-hit debounce.
- Direct hit uses `DMG_CLUB | DMG_DISINTEGRATE` with 2500 damage and preserves separate inflictor/attacker attribution.
- Damage received by the sphere changes its velocity and spin, matching the original physics-object behavior.
- Preserves the two-band blast: 30 damage in radius 200, then 200 damage in radius 30.
- Emits the two expanding shockwave cylinders and the original AR2 sound set.
- Implements the Featureful Gravity Gun hook, ownership transfer, hold/throw fuse changes, sounds and 1600 interaction speed.
- Persistent fuse, debounce, sound state and sprite index have save/restore fields.
- The disintegration integration patch assigns a non-conflicting damage bit and carries the effect through Featureful's gib/dead-player handling.

### Registration, ammo and resources

- The Featureful weapon registry adapter registers `ar2` at extension slot 34, enables it by default and applies the `mp_gunmod` gate.
- Server ammo registry entries: `AR2` capacity 120 and `AR2grenades` capacity 3.
- The pinned Gunmod Android resource set contains the AR2 weapon models, energy-ball model, ammo pickup models, HUD sprite metadata and AR2 sounds. The asset packager explicitly requires `sprites/weapon_ar2.txt`, the AR2 models and the projectile sounds.
- `ar2.cpp` is shared by client and server; the projectile, ammo pickup entities and server services are server-only. CMake source ownership is checked by `scripts/audit-gunmod-build-boundary.py`.

## Build evidence

The ARM64 native build completed successfully in GitHub Actions:

- Workflow run: [48996896867](https://github.com/Cgjfmgslcjc/Gunmod-Xash3d-Featureful/actions/runs/48996896867)
- Built commit: `e60e22227bc0cb6f1ae968aa51780cfee601d9b0`
- Result: ARM64 server and client native libraries collected and verified; the workflow completed successfully.
- The later commit `0a391e3eda265ed205c1d0126f9b5e3c9da49a0e` changed Android packaging/workflow files only, not AR2 C++ sources. The AR2 implementation in that successful native build therefore matches the current AR2 C++ implementation.

This is evidence that the AR2 translation units compile and link into both ARM64 game libraries. It is not evidence that the weapon has been exercised successfully in-game.

## Known limitations and validation still required

1. **Runtime behavior is not yet verified on a device.** Primary fire, ammo pickup, secondary projectile launch, bounce/collision, direct-hit disintegration, both blast radii, water/fuse detonation, Gravity Gun stages, save/restore and weapon switching still need in-game validation.
2. **Legacy `mp_ar2_mp5` compatibility mode is not fully mirrored to the client.** The server reads this CVar when choosing `9mm`/`ARgrenades`; the client currently selects the normal `AR2`/`AR2grenades` names. The default mode (`mp_ar2_mp5 0`) is the intended supported path. Do not enable the compatibility mode until client/server ammo metadata is synchronized or the legacy mode is deliberately removed.
3. **Client prediction and visual timing have not been device-verified.** The shared weapon implementation is compiled into both libraries, but successful compilation alone cannot establish prediction parity or correct HUD/animation timing.
4. **The beam and projectile visual effects have not been checked on the target Xash3D client.** Their server-side creation and network transmission compile, but attachment placement and rendering need an in-game check.
5. **No claim is made here that the current build is crash-free or fully playable.** A successful native build validates compilation/linking, not runtime stability.

## Completion boundary

The AR2 port is beyond a design-only or source-only state: the weapon, server projectile, ammo entities, registration and resource requirements are implemented, and the ARM64 client/server native build passed. The remaining boundary is runtime verification and resolution of the explicitly listed compatibility/prediction issues—not another round of basic weapon scaffolding.
