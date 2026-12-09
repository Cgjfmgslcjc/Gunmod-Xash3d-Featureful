# Gunmod server-side gameplay port

The current adapted server-side sources are:

- `prop.cpp` / `prop.h`: physics prop, impact damage, breakable behavior, and Gravity Gun interaction.
- `gravgun.cpp`: Gravity Gun weapon adapted to Featureful's modern weapon registry and ownership tracking.
- `ar2ball.cpp` / `ar2ball.h`: the standalone AR2 energy sphere entity (`ar2grenade`), including bounce movement, direct-hit damage, timed/water detonation, two-band blast damage, shockwave cylinders, and Gravity Gun interaction.
- `ar2.cpp`: the Featureful-native `weapon_ar2` implementation, custom five-pellet primary fire, energy-sphere secondary fire, reload/idle behavior, and the `ammo_ar2` / `ammo_ar2_altfire` pickup entities.
- `gateofbabylon.cpp`: initial server-side Gate of Babylon weapon, seven following portal entities, bolt projectile, impact handling, Gravity Gun release hook, and save/restore fields.
- `bottle.cpp`: fixed Bottle prop with duck-to-sit touch behavior; its respawn callback is virtualized through `CProp` so the special touch handler is restored after respawn.

## Integration

The Featureful integration patch adds a default no-op `CBaseEntity::TouchGravGun` hook and transient `m_iGravGunOwner` state. Only entities that override the hook can be grabbed. The adapted hooks now cover the physics prop, AR2 energy sphere, Snark owner/lifetime interaction, generic grenades, RPG rockets, weapon boxes, crossbow bolts and the Shock Rifle projectile, in addition to selected native Featureful classes patched in the same integration.

The Gravity Gun:
- derives from Featureful's `CBasePlayerWeapon`;
- uses `WeaponId()`, `GetDefaultParameters()`, and `LINK_WEAPON_TO_CLASS`;
- uses weapon ID `WEAPON_GRAVGUN = 31`;
- clears the grabbed entity's local-owner marker when holstered.
- registers `mp_gravgun_players` (default `0`), which controls the existing `CBasePlayer::TouchGravGun` hook from the integration patch; stage-3 release interaction remains available regardless of the cvar, matching Gunmod.

The player compatibility layer also registers `mp_unduck` and `mp_semclip` (both default `0`). The former enables Gunmod's stuck-crouch recovery; the latter enables a 0.5-second player semiclipping window after player contact. Both remain opt-in.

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

The Android build script applies the ordered Featureful integration patches and enables `GUNMOD_PORT_ENABLE_GRAVGUN`; this option compiles the prop, Gravity Gun, AR2 weapon, AR2 energy-sphere, Big Cock, Flying Crowbar, Bottle, and Gate of Babylon server sources. Gate of Babylon reserves weapon ID 34, registers its classname in Featureful's weapon registry/allow-list, and preserves server-authoritative behavior with `UseDecrement() == false`. The patches also register the AR2 weapon ID and both ammo types, precache both ammo pickups and the sphere, and preserve AR2's disintegration gib effect and player death-packing branch.

The pinned Gunmod Android asset package contains 104 files (9,893,316 bytes); its PACK header, directory and every payload pass integrity checks. The nine custom weapon HUD manifests pass validation, covering 76 entries and all referenced sprite sheets. The integration-owned Gate of Babylon manifest is overlaid into `extras.pak` and reuses the stock crowbar HUD layout because the weapon itself uses the crowbar viewmodel and animations. The client-source audit confirms the generic weapon/ammo HUD message handlers, the custom weapon-ID mapping, and a matching client hook for every server-precached event path. It also identifies four Featureful event scripts not present in the pinned source/Android assets (`events/displacer.sc`, `events/medkit.sc`, `events/penguinfire.sc`, `events/vehicle.sc`); their delivery must be confirmed from the selected base-game content or an authorized package. The audit does not establish external event delivery, runtime viewmodel/input behavior, or visual HUD parity. The map/config inventory found no map or configuration payloads and no literal `maps/...` references in the pinned Gunmod source tree; map BSPs therefore need to be supplied separately if a target map requires them. The broader resource-reference audit found 269 unique literal resource references: 38 resolve inside the combined upstream/integration asset package, while 231 remain unclassified and may belong to Half-Life base content, Xash3D, maps, or runtime-generated resources—not automatically missing files.

The pinned Xash3D FWGS 0.21 + Featureful + Gunmod ARM64 native build has completed successfully on GitHub Actions. Both `libhl_android_arm64.so` and `libclient_android_arm64.so` were verified as AArch64 ELF outputs and uploaded as a workflow artifact. This is a native-library build only, not a packaged APK or a device/runtime test. Remaining runtime checks include Gravity Gun stage parity, moving-brush attachment, weapon HUD/viewmodel/animation behavior, AR2 client-side effects/events, Gate of Babylon save/restore, and in-game testing.


The custom `CProp::PropRespawn()` hook is virtual so subclasses such as `CBottle` regain their specialized touch/use callbacks after the inherited `RespawnThink()` path. The original non-virtual declaration silently dispatched to the base implementation on respawn.

## Verification status

The adapted sources have passed the GitHub Actions ARM64 native-library build. A successful native compile does not prove that the APK packaging, installation, asset mounting, or in-game behavior is correct; those remain separate validation steps.


## Entity Tools ownership layer (first pass)

The Featureful entity integration now has independent persistent fields:
- m_iEntToolsState: 0 = ordinary/map entity, 1 = temporary Entity Tools entity, 2 = imported/persistent entity.
- m_szEntToolsOwner[33]: bounded 32-character owner ID plus terminator.

Both fields are added to CBaseEntity::m_SaveData by scripts/apply-gunmod-rules.py. They are separate from m_iGravGunOwner: that field tracks the currently held entity during gameplay and is also serialized so an in-progress Gravity Gun hold can be restored consistently with CGravGun's saved held-entity EHANDLE and grab stage.

The server-side port exposes:
- GunmodEntTools_SetOwner and GunmodEntTools_OwnsEntity;
- GunmodEntTools_ChangeOwner, with validated state values, bounded owner IDs, and case-insensitive * / ? matching against classname or targetname;
- GunmodEntTools_RunGC, which marks only state-1 temporary entities for removal, optionally filtered by exact owner ID.

When mp_enttools_enable 1 is set, server-console commands ent_chown and ent_rungc are registered. ent_chown <oldowner|*> <pattern|*> <newowner|-> <oldstate> <newstate> supports explicit clearing to state 0 with -; ent_rungc [owner_uid] only collects temporary state-1 entities. Neither command removes state-2 imported entities.

This does not yet recreate GGM account registration or the original ent_import workflow. Preserve the original Gunmod ent_create ownership behavior as part of the creation path; do not add a second, redundant owner-assignment mechanism. The standalone ownership-policy helper for ent_fire (checkowner, lockmapentities, and player-target filtering) is implemented, but is not yet wired into the engine's native command implementation.


### GGM account identity dependency

The original `ent_import` is tied to Gunmod's GGM registration/login system: it promotes only the caller's state-1 entities from the current engine auth identity to the caller's registered GGM UID (state 2). The current Featureful port does not include that account store or player state, so `ent_import` is intentionally not exposed yet. A raw auth ID is not equivalent to a registered account UID, and clients must not be allowed to supply arbitrary owner IDs. Automatic ownership for engine-native `ent_create` and the `ent_fire` policy hooks remain pending as well.

The upstream Entity Tools code also contains unsafe blacklist argument handling and an out-of-bounds terminator write; these will be corrected rather than copied. Its rate accounting is per-player and applies only to matching blacklist patterns with positive limits.


### Native Entity Tools engine boundary

On the pinned Xash3D 0.21 source, `ent_fire` and `ent_create` are dispatched directly by the engine's `SV_EntFire_f` / `SV_EntCreate_f` handlers before the GameDLL `pfnClientCommand` fallback. A Featureful-only ClientCommand hook therefore cannot enforce owner/player/map restrictions on native `ent_fire` or tag native `ent_create` entities with creator metadata. Full parity requires a coordinated engine extension and a matching rebuilt Xash3D runtime; this mod-only build does not replace the installed engine. We will not shadow the native command names or repurpose gameplay owner fields to fake this integration.


### Entity Tools fire authorization policy core

The port now exposes `GunmodEntTools_CanFireEntity`, which encodes the upstream player-target, map-lock, and two owner-check modes with fail-closed handling for invalid targets/states. It is a standalone policy helper only: pinned Xash3D 0.21 handles native `ent_fire` inside the engine before GameDLL `pfnClientCommand`, so this helper is not yet connected to the native command. Full enforcement still requires the coordinated engine callback/runtime extension and a trusted server-side owner-online lookup.
