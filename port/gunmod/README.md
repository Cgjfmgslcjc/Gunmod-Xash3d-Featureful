# Gunmod server-side gameplay port

The current adapted server-side sources are:

- `prop.cpp` / `prop.h`: physics prop, impact damage, breakable behavior, and Gravity Gun interaction.
- `gravgun.cpp`: Gravity Gun weapon adapted to Featureful's modern weapon registry and ownership tracking.
- `ar2ball.cpp` / `ar2ball.h`: the standalone AR2 energy sphere entity (`ar2grenade`), including bounce movement, direct-hit damage, timed/water detonation, two-band blast damage, shockwave cylinders, and Gravity Gun interaction.
- `ar2.cpp`: the Featureful-native `weapon_ar2` implementation, custom five-pellet primary fire, energy-sphere secondary fire, reload/idle behavior, and the `ammo_ar2` / `ammo_ar2_altfire` pickup entities.
- `gateofbabylon.cpp`: initial server-side Gate of Babylon weapon, seven following portal entities, bolt projectile, impact handling, Gravity Gun release hook, and save/restore fields.
- `bottle.cpp`: fixed Bottle prop with duck-to-sit touch behavior; its respawn callback is virtualized through `CProp` so the special touch handler is restored after respawn.

## Integration

The Featureful integration patch adds a default no-op `CBaseEntity::TouchGravGun` hook and transient `m_iGravGunOwner` state. Only entities that override the hook can be grabbed. The current overrides cover the prop and the AR2 energy sphere, in addition to selected native Featureful entity classes patched in the same integration.

The Gravity Gun:
- derives from Featureful's `CBasePlayerWeapon`;
- uses `WeaponId()`, `GetDefaultParameters()`, and `LINK_WEAPON_TO_CLASS`;
- uses weapon ID `WEAPON_GRAVGUN = 31`;
- clears the grabbed entity's local-owner marker when holstered.

The AR2 weapon:
- derives from Featureful's `CConfigurableWeapon` for its lifecycle, model setup, ammo binding, and weapon registry integration;
- uses weapon ID `WEAPON_AR2 = 32`, with the feature name `ar2` enabled by default;
- fires five MP5-type bullets in a 3-degree cone, each dealing 3 damage, at 0.1-second intervals;
- launches the dedicated `ar2grenade` sphere at speed 1600, with a five-second fuse and two-second secondary cooldown;
- uses separate `AR2` (120 max carry) and `AR2grenades` (3 max carry) ammo types and matching pickup entities.

The AR2 energy sphere:
- is a dedicated entity, not a wrapper around Featureful's generic grenade;
- stores its fuse and hit/sound debounce timestamps independently;
- uses a newly allocated shared `DMG_DISINTEGRATE` bit 11, avoiding Featureful's `DMG_PARALYZE` bit 15; a second integration patch carries that flag into gib spawning and applies the original glow-shell/translucent fade effect;
- preserves the original outer 200-unit / 30-damage and inner 30-unit / 200-damage blast bands;
- updates damage ownership when transferred to the Gravity Gun;
- saves its fuse, debounce, sound state, and shockwave sprite index.

The Android build script applies the ordered Featureful integration patches and enables `GUNMOD_PORT_ENABLE_GRAVGUN`; this option compiles the prop, Gravity Gun, AR2 weapon, AR2 energy-sphere, Big Cock, Flying Crowbar, Bottle, and Gate of Babylon server sources. Gate of Babylon reserves weapon ID 34, registers its classname in Featureful's weapon registry/allow-list, and preserves server-authoritative behavior with `UseDecrement() == false`. The patches also register the AR2 weapon ID and both ammo types, precache both ammo pickups and the sphere, and preserve AR2's disintegration gib effect and player death-packing branch. AR2 client prediction/events, custom primary-fire attachment beam, HUD sprite metadata, and full asset validation remain outstanding. Gate of Babylon has passed the Android ARM64 native compile; runtime checks, full Gravity Gun stage parity, moving-brush attachment, HUD/animation verification, and save/restore testing remain outstanding.


The custom `CProp::PropRespawn()` hook is virtual so subclasses such as `CBottle` regain their specialized touch/use callbacks after the inherited `RespawnThink()` path. The original non-virtual declaration silently dispatched to the base implementation on respawn.

## Verification status

These sources have not yet passed an Android compiler run or in-game test. A source-integrity check is not a substitute for compiling the ARM64 server/client libraries or testing the mod in Xash3D.
