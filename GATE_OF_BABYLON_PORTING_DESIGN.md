# Gate of Babylon porting design

Reference: `nillerusr/gunmod@efc110d0e90d4dc3cebcfdcc3cdecc399cbdd7d1`, `dlls/gateofbabylon.cpp`.

This document records the upstream behavior and the current staged adaptation. The first server-side implementation now exists, but it has not yet been compiled or runtime-tested.

## Original gameplay contract

- Weapon classname: `weapon_gateofbabylon`; integration weapon ID: `WEAPON_GATEOFBABYLON = 34` (IDs 31–33 are already used by Gravity Gun, AR2 and Big Cock); no primary or secondary ammo; slot 0, position 3, high selection weight.
- It uses the crowbar view/player/world models and crowbar animation sequence. The weapon is derived from Gunmod's `CBasePlayerWeaponU`, so its client weapon prediction is disabled and weapon time is based on server game time.
- Secondary fire creates one portal/spawner at a time, up to seven. When the seventh is already present, the next secondary action removes all portals and resets the count.
- Portal offsets are randomized around the player (horizontal offset roughly 10–50 units to either side, vertical offset 10–60 units). The source retries placement to reduce portal overlap, with a bounded retry count.
- Each portal follows the owning weapon/player at a short think interval, animates the `sprites/tele1.spr` sprite, and hides while the player has switched away from Gate of Babylon. The portal removes itself when its weapon/player relationship becomes invalid.
- Primary fire selects a random portal and asks it to fire. A portal has an independent randomized cooldown of 0.5–1.0 seconds. It traces from its position toward the player's aim point; it does not fire if the trace does not hit anything or starts solid.
- Bolts travel at 2700 units/second in air and 2000 in water, with a small randomized spread. They use the crowbar world model, a zero-sized collision hull, gravity 0.5, and a lightning beam-follow trail. Underwater bolts emit bubble trails.
- Bolts ignore other bolts from the same owner. On damageable targets, damage is derived from Featureful skill keys `plr_xbow_bolt_client` / `plr_xbow_bolt_monster`, divided by 3.5; player and non-player damage types differ and the adapted `DamageInfo` uses `GIB_ALWAYS`. On non-damageable world or push entities, bolts can stick, emit impact sounds/sparks, and fade/remove after the source-defined delay. The initial Featureful adapter uses `DecalSmack` for the crowbar impact decal; moving-brush attachment is deferred because Featureful does not expose Gunmod's original physics-interface-ready global.
- A bolt touched by the Gravity Gun can be reactivated at the release stage: it becomes fly/solid again, gets a long lifetime, restores its touch handler/trail think, and aims along the grabbing player's view direction.
- Portal save data includes its owning weapon handle, randomized offset, cooldown and animation timing. The weapon save data includes the spawner count and the seven spawner handles.

## Featureful adaptation requirements

1. Add a dedicated weapon ID and register `weapon_gateofbabylon` in Featureful's weapon registry. Add the source to the optional Gunmod server CMake target.
2. Preserve the original unpredicted contract with `UseDecrement() == false`; use Featureful's `bool`/override signatures and `WeaponParameters`/default deploy APIs rather than copying legacy Valve signatures unchanged.
3. Implement the portal and bolt as separate registered server entities. The portal needs a typed handle to the owning weapon, a bounded seven-slot relationship, and save/restore for the original timing/offset fields.
4. Adapt legacy trace damage to Featureful's `DamageInfo` and `ApplyTraceAttack` interfaces. Do not carry over `DMG_ALWAYSGIB` blindly; use Featureful-supported damage flags while preserving the observed damage amount and target distinctions.
5. Reuse the existing Gravity Gun opt-in entity hook for bolt release behavior. Verify owner transfer and projectile collision/think restoration on release.
6. Preserve server-authoritative temp-entity trail and impact effects. Check that all referenced resources are either in the pinned Gunmod PAK or supplied by the Half-Life base game.
7. Audit lifecycle edge cases before calling it complete: holster/switch, weapon removal, player death/disconnect, save/restore, map transition, multiplayer owner attribution, seven-portals reset, and projectile cleanup.

## Resource dependencies observed in the source

- Models: `models/w_crowbar.mdl`, `models/v_crowbar.mdl`, `models/p_crowbar.mdl`.
- Sprites: `sprites/tele1.spr` and `sprites/lgtning.spr`. The upstream source also calls `PRECACHE_GENERIC` for `sprites/weapon_gateofbabylon.txt`, but that file is absent from the pinned Gunmod repository tree; it is not blindly precached by the staged port.
- Sounds: `weapons/xbow_fire1.wav`, `weapons/xbow_reload1.wav`, `weapons/xbow_hitbod1.wav`, `weapons/xbow_hitbod2.wav`, `weapons/xbow_fly1.wav`, `weapons/xbow_hit1.wav`, `weapons/xbow_hit2.wav`, and `fvox/beep.wav`.

These paths must be classified against the actual Android PAK and the installed `valve` base-game content; absence from the Gunmod PAK alone does not establish a missing resource.

## Current implementation status

Initial server-side implementation is staged in `port/gunmod/gateofbabylon.cpp`:

- Registers `weapon_gateofbabylon`, `gateofbabylon_spawner`, and `gateofbabylon_bolt`.
- Adds weapon ID 34 and the Featureful weapon allow-list entry through `0003-gate-of-babylon.patch`.
- Adds the server source to the opt-in Gunmod CMake target and gates availability with `mp_gunmod`.
- Implements the seven-slot portal cycle, player-following/hidden portal behavior, randomized portal offsets, per-portal cooldown, aim trace, bolt spawn speeds/spread, trail/bubble effects, impact sticking/fade, target damage, and the Gravity Gun release hook.
- Adds typed save/restore fields for the weapon's portal handles/count, portal owner/offset/timing, and bolt trail sprite index.

This is **not yet a verified port**. Android native compilation and in-game behavior have not been tested. Remaining work includes exact Gravity Gun stage/ownership parity, moving-brush attachment, multiplayer and map-transition edge cases, animation/HUD metadata, effect and damage parity, save/restore round-trip validation, and runtime resource checks. The original source's generic Gate HUD metadata path is absent from the pinned source tree and needs a deliberate client/HUD solution rather than an invented asset.
