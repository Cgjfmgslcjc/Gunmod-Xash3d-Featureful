# AR2 Porting Design

## Scope

The Gunmod AR2 is a two-mode weapon whose secondary fire launches a distinctive, physics-driven energy sphere. The sphere is a first-class gameplay entity, not a reskinned grenade. The port must preserve its movement, collision, timed/water detonation, damage profile, audiovisual effects, and Gravity Gun interaction.

Pinned source:
- Gunmod: `nillerusr/gunmod@efc110d0e90d4dc3cebcfdcc3cdecc399cbdd7d1`, `dlls/ar2.cpp`
- Featureful: `FreeSlave/halflife-featureful@bd4ef3abccb37023c775439ba73fdcf44c5c1e66`

This document is an implementation design and source audit, not a claim that AR2 has been ported or compiled.

## Gunmod behavior inventory

### Weapon: `weapon_ar2`

- View/player/world models: `v_ar2.mdl`, `p_ar2.mdl`, `w_ar2.mdl`.
- Primary magazine: 30 rounds.
- Primary ammo mode is controlled by the legacy `cvar_ar2_mp5`:
  - Normal mode: ammo `AR2`, max carry 120.
  - MP5 compatibility mode: ammo `9mm`, max carry uses the legacy 9mm capacity.
- Secondary ammo:
  - Normal mode: `AR2grenades`, max carry 3.
  - MP5 compatibility mode: `ARgrenades`, max carry uses the legacy M203 capacity.
- Primary attack fires five MP5 bullet pellets in a 3-degree cone, range 8192, damage 3 per pellet; attack interval is 0.1 seconds.
- Primary fire creates a short-lived attachment beam and uses custom weapon animations and sounds.
- Secondary attack launches `ar2grenade` with velocity 1600 and a five-second fuse; secondary cooldown is two seconds.
- The source also includes `ammo_ar2` and `ammo_ar2_altfire` pickup entities.

### Projectile: `ar2grenade` / `CAR2Ball`

- Model: `models/ar2grenade.mdl`; shockwave sprite: `sprites/shockwave.spr`.
- Uses `MOVETYPE_BOUNCE`, `SOLID_BBOX`, a small 8-unit-wide bounding box, near-zero gravity (0.0005), and zero friction.
- Has a timed fuse and detonates when the timer expires or when it enters water.
- Direct contact applies `DMG_CLUB | DMG_DISINTEGRATE` trace damage (2500 in the source) with a short debounce. Moving targets can impart momentum to the sphere.
- Detonation emits two expanding beam-cylinder effects, a danger/combat sound, and an explosion sound.
- Area damage is deliberately split into two bands:
  - 30 damage within radius 200.
  - 200 damage within radius 30.
- The projectile can itself be damaged, which changes its linear and angular velocity.
- It implements Gunmod's Gravity Gun hook:
  - updates projectile ownership when grabbed;
  - adjusts its detonation time during grab stages;
  - plays grab/launch sounds;
  - returns a high interaction speed (1600).

## Recommended Featureful architecture

### 1. Keep the weapon and projectile separate

Create a dedicated AR2 weapon implementation and a dedicated projectile implementation (for example, `port/gunmod/ar2.cpp` plus `ar2ball.h`, or split weapon and projectile into separate translation units if that makes client/server compilation cleaner).

Do not fold the energy sphere into the weapon class, and do not substitute the existing generic grenade entity.

### 2. Use Featureful's modern weapon lifecycle

The weapon must use the modern Featureful registration and item APIs:
- `LINK_WEAPON_TO_CLASS`
- a free, explicitly assigned weapon-info slot. The original Gunmod AR2 numeric ID 19 collides with Featureful's native M249; keep the original `weapon_ar2` classname but use extension slot 34 from Featureful's unused 32-47 range.
- `WeaponId() const`
- `GetDefaultParameters()`
- `GetItemInfo()`
- modern `AddToPlayer`, `Deploy`, and `Holster` behavior
- Featureful ammo registration rather than legacy hard-coded ammo indexes

A configurable-weapon subclass may be useful for model, ammo, and common lifecycle integration, but the custom primary/secondary attacks and projectile spawning must remain explicit. Do not assume generic configurable fire can reproduce the AR2's five-pellet primary attack or the energy-ball secondary attack.

### 3. Implement the energy sphere as a native Featureful entity

Use Featureful's projectile APIs and patterns from `CShock` and `CDisplacerBall` where appropriate:
- modern `DamageInfo` / `RadiusDamageInfo`;
- `LaunchAsProjectile` / projectile parameter setup where compatible;
- save/restore declarations for persistent projectile state;
- safe effect cleanup and `UpdateOnRemove`;
- Featureful trace-attack and owner/attacker handling.

However, preserve AR2Ball's own bounce physics, direct-hit response, fuse, water detonation, two-band blast, and visual/sound identity. Featureful's shock projectile is a fly-and-impact projectile, while the Displacer ball has a different movement and detonation model; neither is behavior-equivalent.

### 4. Integrate the Gravity Gun deliberately

The new projectile should override Featureful's `TouchGravGun` hook. Preserve the original stages and ownership semantics, but review the legacy fuse arithmetic carefully during porting. In particular, the source compares `gpGlobals->time - pev->dmgtime` while also assigning future absolute times to `dmgtime`; the intended hold/throw timing should be expressed clearly and tested rather than copied mechanically.

The projectile owner must be updated consistently when transferred, and the attacker used for direct and radius damage must remain valid if the original shooter disconnects or the projectile is grabbed by another player.

### 5. Ammo and HUD

Register the ammo types with Featureful's ammo registry and ensure the client receives the same names, indexes, and capacities as the server. Preserve the two ammo modes only if the legacy compatibility cvar is intentionally retained; otherwise make the normal AR2 ammo names the default and document the compatibility decision.

The AR2 weapon ID, weapon list/HUD metadata, ammo pickup classnames, and any custom sprite metadata must agree across server, client, and mod resources.

## Porting hazards found in the legacy source

1. `CAR2::m_pBeam1` is created and later removed by a weapon think callback. Its lifetime and save/restore behavior need explicit handling; do not carry a raw transient beam pointer into the modern implementation without cleanup guarantees.
2. The legacy weapon has a custom `Cleaner` think callback. Switching weapons, holstering, dropping, removing, and restoring must all cancel or clean up pending beam work.
3. `CAR2Ball::TakeDamage` assumes a valid inflictor pointer when reading its origin. The modern implementation must validate the inflictor/attacker before applying impulse.
4. The projectile's `pev->dmgtime` is used both as fuse time and as a Gravity Gun hold timer. Separate state or clearly named helper functions are safer than preserving this overloaded field.
5. The legacy code uses raw `RadiusDamage`, legacy `TraceAttack`, and old integer damage return values. Convert these to Featureful's `DamageInfo`, `ApplyTraceAttack`/modern damage flow, and `RadiusDamageInfo` while retaining the two distinct blast bands.
6. The primary beam uses an attachment on the player and is not the actual bullet tracer. Confirm the attachment and temporary-entity behavior on the Xash3D client before deciding whether to retain it or use a Featureful visual/event equivalent.
7. The source's `AR2` and `AR2grenades` ammo names are not part of Featureful's stock ammo list. They must be registered consistently, not assumed to exist.
8. All referenced models, sounds, and sprites must be present in the mod data package; a successful C++ link alone does not make the weapon usable.

## Implementation and validation sequence

1. Reserve the AR2 weapon ID and add server/client weapon registration and ammo registry entries.
2. Port the AR2Ball entity first, including spawn, bounce, touch, think, timed/water detonation, damage, blast visuals, save/restore, and Gravity Gun interaction.
3. Add a minimal server-side projectile test path so the ball can be spawned and validated independently of the weapon.
4. Port the AR2 weapon lifecycle and primary fire.
5. Add the secondary-fire path and ammo pickup entities.
6. Add client-side weapon prediction/events, animations, HUD metadata, and the primary beam only after the authoritative server behavior is stable.
7. Package and verify all AR2 models, sprites, sounds, and metadata as Xash3D mod data.
8. Build both ARM64 client and server libraries, then test offline and multiplayer behavior: primary fire, secondary ammo, direct hits, bounce, timed detonation, water detonation, both blast bands, Gravity Gun grab/hold/throw, save/restore, and weapon switching during beam cleanup.

## Current status

The first server-side AR2Ball implementation now exists in `port/gunmod/ar2ball.h/.cpp` and is added to the Featureful server CMake source list through the integration patch. It implements the standalone `ar2grenade` entity, bounce movement, direct-hit damage, timed and water detonation, the two blast-damage bands, shockwave cylinder effects, Gravity Gun ownership/fuse handling, and save/restore for persistent projectile state.

The integration patch allocates `DMG_DISINTEGRATE` at bit 11. This intentionally avoids Featureful's existing `DMG_PARALYZE` bit 15; the original Gunmod value cannot be copied because it collides with Featureful's time-based damage flag. The second integration patch now propagates `DMG_DISINTEGRATE` through Featureful's gib pipeline: generated gibs receive the original glow-shell, translucent, non-solid fade treatment. It also preserves Gunmod's disintegration-specific branch in `CBasePlayer::PackDeadPlayerItems`, so the ordinary no-drop early return is bypassed for this damage type.

The first server-side AR2 weapon slice now exists in `port/gunmod/ar2.cpp`. It registers the original classname `weapon_ar2` using extension-only weapon-info slot 34, implements the five-pellet primary attack and dedicated energy-sphere secondary attack, adds reload/idle behavior, and registers `ammo_ar2` and `ammo_ar2_altfire`. Featureful's ammo registry receives `AR2` (120) and `AR2grenades` (3), and world precaching includes both pickup entities.

The disintegration presentation is now covered by `patches/featureful/0002-ar2-disintegration.patch`. The short-lived primary-fire attachment beam is now recreated with a server-created, replicated CBeam using the original xbeam1 sprite, sine flag, player attachment, impact endpoint, width/brightness, and 0.05-second lifetime. Client prediction/events, HUD sprite metadata, and complete asset validation remain outstanding. The source has not been compiled or tested in-game; no successful ARM64 library or APK is claimed.
