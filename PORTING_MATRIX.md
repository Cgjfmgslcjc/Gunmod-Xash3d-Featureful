# Gunmod porting coverage matrix

This document tracks **feature/source coverage**, not APK packaging. The reference is the pinned Gunmod snapshot `nillerusr/gunmod@efc110d0e90d4dc3cebcfdcc3cdecc399cbdd7d1`. The inventory below is cross-checked against its Android server/client source lists, custom weapon IDs, and Gunmod's weapon/ammo allow-list.

Legend:
- **Ported (partial)**: an adapted implementation exists, but parity or client integration is not yet proven.
- **Not ported**: no corresponding integration implementation has been identified in this repository.
- **Needs audit**: Featureful may already provide an equivalent; it still needs a behavior-by-behavior comparison against Gunmod rather than assuming equivalence.

## Custom weapons

| Gunmod weapon | Source / class | Current status | Missing work |
|---|---|---|---|
| Gravity Gun | `gravgun.cpp`, `gravgunmod.cpp` | Ported (partial); explicit weapon Save/Restore table passed ARM64 native compile in run `47852407367`; the added inherited `m_fireState` save descriptor is awaiting the latest build | Saves held-entity EHANDLE, grab stage/failure count, last-command and attack timers, inherited fire/charge state, fire mode, deployed state and push speed. Temporary beam/sprite raw pointers are intentionally not serialized and are cleared on restore; `PullThink` now recreates/updates the beam lazily. Still compare all grab/push stages, prediction compensation, cooldowns, map props, multiplayer edge cases and effects; verify save/load while holding and throwing objects in-game |
| AR2 | `ar2.cpp`, `ar2ball.cpp` | Ported (partial, server-side); original `weapon_ar2.txt` and `ar2.spr` verified, including 320/640 HUD entries; primary/secondary ammo entities and pickup amounts are implemented | Featureful's generic HUD resolves `sprites/<weapon classname>.txt` and supports the primary/secondary ammo icons already declared by AR2; runtime confirmation is still missing. Primary ammo pickup model orientation and hull now match Gunmod; verify pickup behavior in-game. The Featureful configurable-weapon holster settings now select Gunmod's `AR2_DEPLOY` sequence, avoiding a duplicate animation send after the base holster handler. Energy-sphere touch retains Gunmod's 0.03-second direct-hit debounce even against non-damageable entities; Featureful `TraceAttack` safely ignores them. The beam is a server-created `CBeam` entity with the original 0.05-second lifetime. The energy sphere's fuse, hit debounce, sound timers, interaction flags and shockwave sprite index are registered in its save table; base entity save data also includes think/touch callbacks and entvars. Remaining work: verify deploy/holster timing and beam rendering in-game, plus actual save/restore and projectile lifecycle behavior. AR2 derives from Gunmod's unpredicted weapon base, so do not assume it needs client-side prediction |
| Big Cock | `big_cock.cpp` | Server/shared configurable-weapon implementation and client DLL source registration are integrated; ARM64 native compile passed; original weapon models and HUD manifest are included in the pinned extras.pak asset manifest | Runtime behavior, firing/reload cadence, and actual client HUD/event presentation still need in-game verification |
| Gate of Babylon | `gateofbabylon.cpp` | Initial server implementation, weapon ID 34 registry patch and ARM64 native compile passed | Seven portal entities, follow/hide behavior, randomized placement, cooldown/firing, bolt collision/damage/effects, Gravity Gun release hook and save/restore fields compile for Android ARM64. The original source calls `PRECACHE_GENERIC("sprites/weapon_gateofbabylon.txt")`. The pinned upstream tree omits that manifest, so the integration now supplies one under `port/gunmod/assets/sprites/` and overlays it into `extras.pak`; it uses the stock crowbar HUD layout, matching the weapon's crowbar viewmodel/animations. Runtime icon rendering still needs verification, along with exact Gravity Gun parity, moving-brush attachment and lifecycle behavior |
| M249 | `m249.cpp` | Featureful configurable-weapon adapter aligned to Gunmod; ARM64 native compile passed | Matches 100-round starting reserve, four bullets per shot, 3 damage per bullet, fixed 6-degree spread, first two fire animations, three fire sounds, recoil/punch, ammo slot and original single-stage 3.85 s reload. Runtime parity still needs verification |
| Knife | `knife.cpp` | Featureful configurable-weapon adapter aligned to Gunmod; ARM64 native compile passed | Matches primary 15-damage slash, fixed 40-damage secondary stab, 0.8 s alt cooldown, stab animation, 32-unit melee path and slot position; still verify swing cadence, hit hull, texture/decal timing and in-game behavior |
| Shock Rifle | `shockrifle.cpp`, `shockbeam.cpp` | Featureful configurable-weapon adapter and Shock Beam projectile source adapter aligned to Gunmod; ARM64 native compile passed in run `47848411755` | Matches 0.33 s fire interval, 0.6 s recharge interval, Gunmod projectile offset/world model, disabled Featureful-only autoaim/crosshair adjustment, original three-beam viewmodel visuals and non-firing 3.3 s right-click idle action. Shock Beam source adapter now restores 10-damage `DMG_ENERGYBEAM` direct hits with always-gib, 100-damage/150-radius underwater discharge, player cyan screen fade, original small-scorch decals, monster glow shell, sprite attachment/transparency and dual beam dimensions/colors. Verify projectile tracer, water behavior, multiplayer, save/restore and all visuals in-game |
| Displacer | `displacer.cpp`, `displacerball.cpp` | Ported (partial; Featureful base adapted) | Restored Gunmod's Gravity Gun interaction with the Displacer Ball and disabled client weapon prediction to match Gunmod's unpredicted base; still compare teleport/spawn selection, ammo costs, damage/effects and alternate fire |
| Grapple | `grapple.cpp` | Featureful implementation available; Gunmod parity audit pending | Featureful already compiles Grapple and hook-tip entities; compare Gunmod's hook attachment, player pull, release and damage behavior; preserve Gunmod's disabled client prediction |

## Other Gunmod-specific server/shared systems

| System / source | Current status | Missing work |
|---|---|---|
| Physics props | Ported (partial) | Compare all prop keyvalues, shapes, material sounds, break/respawn/explosion behavior, save/restore and map compatibility |
| Gunmod weapon/ammo rules (`gunmod.cpp`) | Ported (partial, non-Co-op) | `mp_gunmod`, `mp_tolchock` cvars, `mp_allow_weapon`, `mp_allow_ammo`, default weapon/ammo allow-lists, non-Co-op spawn loadout, optional toilet prop on weapon respawn, and the independent `mp_lightstyle <number> <pattern>` server command are adapted; full ammo-cap parity for all ammo types remains open |
| Co-op rules (`coop.cpp`) | Deferred to final phase | Implement only after core player, weapon, ammo, entity, client and multiplayer foundations are stable; then port spawn, inventory, revive/respawn, friendly-fire and co-op map behavior |
| Common entity garbage collection (`gravgunmod.cpp`) | Ported (partial) | Added `ent_rungc 0` for conservative cleanup of spark showers, fast-falling pickups/props and gibs; owner/pattern-based cleanup, out-of-world scans and enttools-owned entity cleanup remain deferred |
| Entity tools (`enttools.cpp`) | Engine base commands reused; `ent_dump` ported (ARM64 native compile passed, runtime pending) | Reuse engine `ent_create`, `ent_fire`, `ent_info`, `ent_list` and `ent_getvars` (server-controlled by `sv_enttools_enable` / `sv_enttools_maxfire`). Added `ent_dump` with entity index/targetname/classname/instance/crosshair lookup, save-table field output, optional selected entvars and `mp_enttools_enable` default-off gate. Still missing per-player create-rate limits, class blacklists, owner checks, imported-owner identity and owner-scoped cleanup; see `PORTING_ENTTOOLS_DESIGN.md` for the engine/GameDLL dispatch blocker |
| Unpredicted weapon base (`unpredictedweapon.cpp`) | Partially behaviorally replaced | The shared legacy base itself is not copied; current custom weapons preserve its server-authoritative behavior through explicit `UseDecrement() == false` overrides (Gravity Gun, AR2, Big Cock, M249, Knife, Shock Rifle, Displacer and Grapple). Gate of Babylon also explicitly disables client weapon prediction in its initial server implementation |
| Flying crowbar (BMOD) | Ported (partial; initial server entity) | Runtime collision/ownership/pickup behavior, weapon drop/spawn parity, client effects and required assets; runtime not tested |
| Bottle | Ported (partial; initial server prop and player sit state) | Runtime physics, sit detection, breakage/effects and map behavior; runtime not tested |
| Custom shock support (`shockbeam.cpp`) | Ported (partial; Featureful projectile adapted to Gunmod) | Source adapter restores direct-hit damage/type, underwater explosion damage/radius, player screen fade, scorch decals, monster glow shell, sprite/beam/light parameters and Gravity Gun redirection. Runtime projectile tracer, attachment rendering, multiplayer, save/restore and impact effects still require testing |
| Gunmod timed grenade (`ggrenade.cpp`) | Ported (partial; new `gm_grenade` entity) | Added `CGMGrenade` with 100 damage/250-radius blast, 15 health, timed fuse, bounce impact damage (1 point above 100 speed with 1-second debounce), slow-settle danger sound, vertical velocity damping and water damping. Restored the original mass-1000 Gravity Gun owner handoff on Featureful's shared `CGGrenade` base so ordinary timed/contact grenades and `gm_grenade` all update owner identity when grabbed. The original double health decrement in `TakeDamage` is deliberately preserved pending a parity decision. The `CGMGrenade` implementation, shared `CGGrenade::TouchGravGun` adapter and animation-frame parity correction passed ARM64 native compile in run `47851292713`. Runtime tests pending: bounce, fuse, explosion, damage, save/restore and Gravity Gun interaction. Generic timed/contact/satchel grenade parity still needs audit |
| Player/gameplay changes | Needs audit | Inventory, weapon selection, ammo, damage, death packing, player movement, game rules and custom messages |
| Monster/NPC changes | Needs audit | AI, damage responses, weapon drops, interaction hooks and custom entity behavior |
| Map entities and keyvalues | Needs audit | All Gunmod map entity classnames, spawnflags, keyvalues and map compatibility |

## Gunmod weapon/ammo rules: current implementation

The integration now adapts the original Gunmod weapon and ammo allow-lists into a Featureful server-side module. It registers `mp_gunmod` and `mp_tolchock`, adds `mp_allow_weapon` and `mp_allow_ammo`, and applies the default Gunmod non-Co-op spawn loadout (crowbar, Glock and 68 rounds of 9mm) through Featureful `GiveNamedItem`/`GiveAmmo`. In the original code, `mp_gunmod` controls custom-weapon precaching; the adapter gates Featureful's custom weapon availability on that cvar without using it as a spawn-loadout switch. The adapter intentionally does not modify Co-op spawn or inventory behavior. The original optional weapon entries are retained in the allow-list, but commands enabling a weapon will only work once that weapon classname is ported and registered. The `mp_tolchock` cvar now controls the original 1-in-201 toilet-prop spawn at weapon respawn; the behavior still needs in-game validation.

## Entity Tools: engine functionality versus Gunmod extensions

The pinned Xash3D FWGS 0.21 engine already implements the general-purpose entity commands documented in `upstream/xash3d-fwgs/Documentation/extensions/entity-tools.md`:

- `ent_create`: create an entity and apply key/value pairs.
- `ent_fire`: modify supported fields or invoke supported entity actions.
- `ent_info`: inspect one entity by identifier.
- `ent_list`: list entities filtered by classname/targetname pattern.
- `ent_getvars`: expose selected entity fields through client cvars and a callback.

These are engine commands, not missing Gunmod game-DLL features. The engine's `SV_ExecuteClientCommand` dispatches its `enttoolscmds[]` before calling the GameDLL's `pfnClientCommand`. Therefore a normal GameDLL `ClientCommand` hook cannot authorize or veto engine `ent_fire`, and a server command registration does not intercept it.

Gunmod's additional ownership, blacklist and policy semantics are source-audited in [PORTING_ENTTOOLS_DESIGN.md](PORTING_ENTTOOLS_DESIGN.md). Important boundaries:
- Entity Tools ownership is persistent state (0 ordinary, 1 temporary, 2 imported) plus a stable owner ID. It must not reuse the transient Gravity Gun `m_iGravGunOwner` entity index.
- Exact upstream owner checks depend on GGM registered UIDs. The current port does not yet have that account/registration system.
- Per-player creation quota, wildcard blacklist, owner-scoped `GC_ENTTOOLS`, `ent_import` and `ent_chown` semantics are documented; unsafe upstream argument/bounds bugs must not be copied.
- The engine's `ent_create` cannot mark new entities as owned by the GameDLL without a creation callback or a deliberate GameDLL-owned replacement.
- Adding `mp_enttools_*` cvars alone would not enforce anything and must not be represented as security.

**Current status:** policy semantics and integration blocker source-audited; no owner metadata, blacklist, import, chown or GC_ENTTOOLS implementation is claimed. A matching engine callback requires a custom rebuilt Xash3D engine; alternatively the engine command path must be disabled and deliberately replaced by a GameDLL implementation. Keep the engine-provided commands and avoid duplicate handlers until that choice is made.

## Deferred final phase: Co-op system

Co-op is intentionally scheduled for the final implementation phase. It is not considered abandoned or out of scope. Before starting it, the core Gunmod weapons, ammo/gameplay rules, player behavior, entity systems, client prediction/HUD/events and baseline multiplayer behavior should be ported and audited. Then compare `coop.cpp` against Featureful's game rules and implement the missing co-op behavior as a separate integration stage, including spawn flow, inventory persistence, death/respawn, friendly-fire and map compatibility.

## Client DLL, prediction and HUD

The pinned Gunmod Android client build includes the stock weapon client code and a complete HUD/input/rendering stack, but its `cl_dll/Android.mk` does **not** compile Gunmod's custom weapon source files. The Featureful client already compiles its generic configurable-weapon framework and its compatible implementations for M249, Knife, Shock Rifle, Displacer and Grapple. The integration keeps those adapted weapons server-authoritative by disabling decrement/prediction in the shared source adapters. Do not add independent prediction copies of every Gunmod weapon.

The custom Big Cock adapter derives from `CConfigurableWeapon`; its source is now included in the Featureful client target as well as the server target so the generic client event handler can resolve `WEAPON_BIG_COCK` parameters. Server-only ammo registration code is guarded out of the client build. AR2, Gravity Gun and Gate of Babylon retain their server-side implementations and do not currently have custom client event call sites.

| Area | Current status | Missing work |
|---|---|---|
| Custom weapon client code | Source-audited; Big Cock client parameters integrated | Original Gunmod client omitted custom weapon sources. Featureful's compatible weapon implementations are reused; Big Cock is now compiled into both client/server targets because its configurable fire event requires client-side parameters. Verify runtime behavior |
| Weapon prediction | Partially aligned | Current adapted Gunmod weapons disable decrement/prediction where required, including Displacer and Grapple. Verify client/server weapon state and switching in-game |
| Weapon events | Source-audited; generic event path reused | No custom event calls were found in AR2, Gate, M249, Knife, Shock Rifle, Displacer, Grapple, Gravity Gun, props, flying crowbar or bottle. Big Cock uses Featureful's `events/glock1.sc` configurable event protocol; verify local effects and shell ejection in-game |
| HUD weapon selection | Generic Featureful protocol reused | Confirm live WeaponList registration, custom weapon IDs 31–34, slot/position and selection icons |
| Primary/secondary ammo HUD | Generic HUD support confirmed | Featureful loads `ammo` and `ammo2` sprite entries; verify AR2 secondary ammo and pickup notifications at runtime |
| Custom HUD assets/metadata | Source-validated | All nine custom `sprites/weapon_*.txt` manifests (75 entries) and referenced sprite sheets are validated by `scripts/audit-gunmod-hud.py`; visual rendering still requires device testing |
| Input and view effects | Needs runtime audit | Grapple, Displacer, Gravity Gun and custom weapon camera/viewmodel effects |

## Asset and packaging coverage

| Area | Current status | Missing work |
|---|---|---|
| Original Gunmod asset source | Present as pinned submodule | Source is `upstream/gunmod/android/pak/` at the pinned Gunmod commit; keep binary assets out of the public integration repo |
| Gunmod Android asset inventory | Initial inventory and HUD manifest validation verified | The pinned source contains 103 files (about 9.89 MB). `scripts/audit-gunmod-assets.py` scans literal model/sound/sprite/map-style references and classifies non-PAK references as unclassified; `scripts/audit-gunmod-hud.py` validates all eight custom weapon HUD manifests and sprite-sheet dependencies |
| Runtime asset delivery | Packaging pipeline implemented; runtime pending | Build script creates the original-compatible `extras.pak` from the pinned submodule, places it in Featureful's Android APK assets, and launcher extracts it to private storage then passes `pakfile` to Xash3D 0.21 (`XASH3D_EXTRAS_PAK2`); verify on-device after APK packaging is reopened |
| Base-game assets | External dependency | Valve/Half-Life base-game assets are not part of Gunmod's Android PAK and must be supplied by the installed base game |
| Map/config assets | Pinned repository inventory completed; no map/config bundle found | The pinned Gunmod tree contains no shipped `.bsp`, `.res`, `.wad`, `.nav` or standalone map/config payloads. Maps and map-specific configs are external inputs; continue auditing entity classnames, spawnflags, keyvalues and runtime dependencies for separately supplied maps |

## Source-list finding

The pinned Gunmod Android server build explicitly includes additional sources beyond the stock Half-Life/Featureful baseline, including `gravgun.cpp`, `ar2.cpp`, `big_cock.cpp`, `gateofbabylon.cpp`, `shock.cpp`, `shockrifle.cpp`, `displacer.cpp`, `m249.cpp`, `knife.cpp`, `gunmod.cpp`, `BMOD_flyingcrowbar.cpp`, `bottle.cpp`, `grapple.cpp`, `unpredictedweapon.cpp`, `coop.cpp`, `gravgunmod.cpp`, `enttools.cpp` and `prop.cpp`. Featureful already contains server implementations for several Gunmod-compatible weapons (M249, Knife, Shock Rifle, Displacer and Grapple). The integration patch enables these existing implementations in the mod feature registry; M249, Knife and Shock Rifle have received initial Gunmod parity adapters, while Displacer and Grapple still need deeper behavior audits. Featureful's Shock Beam entity already implements most of the original shock projectile/effect behavior; this port restores its Gravity Gun redirect hook. The current integration adds the Gunmod rules module, adapted prop/Gravity Gun/AR2/AR2 energy-ball sources, initial Big Cock/Flying Crowbar/Bottle sources, and the initial Gate of Babylon weapon/portal/bolt implementation to the Featureful **server** target. Big Cock's configurable weapon class is also compiled into the Featureful **client** target so the generic client event handler can resolve its weapon parameters; its ammo pickup entity remains server-only. Therefore the current port is demonstrably incomplete even before runtime testing.

The original Gunmod Android client build also contains its own client DLL/HUD implementation; simply reusing Featureful's client library does not establish HUD or visual parity. However, the custom weapon source files are not in the original client Android source list, so their server-authoritative design must be preserved rather than inventing client-side prediction for all weapons.

## Completion criteria

A feature is only marked complete when all applicable items are verified:
1. Server gameplay and entity registration match the pinned Gunmod behavior.
2. Client weapon state, prediction, events and visual effects are implemented or deliberately replaced with a tested Featureful equivalent.
3. HUD, ammo, weapon selection, input and viewmodel behavior are covered.
4. Every required asset/config/map dependency is inventoried and has a reproducible delivery path.
5. Save/restore, multiplayer/co-op, death/respawn and edge cases are checked where relevant.
6. Co-op-specific checks are required only in the final Co-op phase; they are not a prerequisite for completing the preceding port stages.
7. Source-level checks and native compilation pass; runtime testing is recorded separately.

The current staged server/client slice—including prop/Gravity Gun, AR2, M249, Knife, Shock Rifle, Displacer/Beam Gravity Gun hooks, Gunmod rules, Big Cock shared configurable-weapon parameters, Flying Crowbar and Bottle implementations—passed Android arm64-v8a native compilation in run `47841437566` (commit `d116ab7a`). The workflow verified both `libhl_android_arm64.so` and `libclient_android_arm64.so` as AArch64 and uploaded them as artifact `16069176986`. This is only a native compile result, not proof of runtime behavior or full Gunmod parity. The supplied `engine.log` records missing Gunmod models and sounds and a SIGSEGV at address 0x0 during renderer setup; it does not contain a native backtrace, so the exact crash site is not established. The game-directory warning is expected: Xash3D automatically falls back to `valve`, so it is not treated as a fault or crash cause. The original pinned Gunmod Android PAK has now been inventoried and a build-time `extras.pak` packaging/extraction path has been implemented, but it has not yet been built into an APK or runtime-tested. **APK packaging is paused**: the Android workflow is manual-only and must not be run until the porting matrix and runtime checks are ready. A successful native build alone is not a feature-completion signal.
