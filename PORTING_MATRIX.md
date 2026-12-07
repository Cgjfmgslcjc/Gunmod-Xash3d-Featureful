# Gunmod porting coverage matrix

This document tracks **feature/source coverage**, not APK packaging. The reference is the pinned Gunmod snapshot `nillerusr/gunmod@efc110d0e90d4dc3cebcfdcc3cdecc399cbdd7d1`. The inventory below is cross-checked against its Android server/client source lists, custom weapon IDs, and Gunmod's weapon/ammo allow-list.

Legend:
- **Ported (partial)**: an adapted implementation exists, but parity or client integration is not yet proven.
- **Not ported**: no corresponding integration implementation has been identified in this repository.
- **Needs audit**: Featureful may already provide an equivalent; it still needs a behavior-by-behavior comparison against Gunmod rather than assuming equivalence.

## Custom weapons

| Gunmod weapon | Source / class | Current status | Missing work |
|---|---|---|---|
| Gravity Gun | `gravgun.cpp`, `gravgunmod.cpp` | Ported (partial) | Compare all grab/push stages, ownership, prediction compensation, cooldowns, map props, multiplayer edge cases and effects against original |
| AR2 | `ar2.cpp`, `ar2ball.cpp` | Ported (partial, server-side); original `weapon_ar2.txt` and `ar2.spr` verified, including 320/640 HUD entries; primary/secondary ammo entities and pickup amounts are implemented | Featureful's generic HUD resolves `sprites/<weapon classname>.txt` and supports the primary/secondary ammo icons already declared by AR2; runtime confirmation is still missing. Primary ammo pickup model orientation and hull now match Gunmod; verify pickup behavior in-game. The Featureful configurable-weapon holster settings now select Gunmod's `AR2_DEPLOY` sequence, avoiding a duplicate animation send after the base holster handler. Energy-sphere touch retains Gunmod's 0.03-second direct-hit debounce even against non-damageable entities; Featureful `TraceAttack` safely ignores them. The beam is a server-created `CBeam` entity with the original 0.05-second lifetime. The energy sphere's fuse, hit debounce, sound timers, interaction flags and shockwave sprite index are registered in its save table; base entity save data also includes think/touch callbacks and entvars. Remaining work: verify deploy/holster timing and beam rendering in-game, plus actual save/restore and projectile lifecycle behavior. AR2 derives from Gunmod's unpredicted weapon base, so do not assume it needs client-side prediction |
| Big Cock | `big_cock.cpp` | Ported (partial; initial server implementation) | Runtime behavior, firing/reload parity, client HUD/events, and required models/sounds/ammo assets; runtime not tested |
| Gate of Babylon | `gateofbabylon.cpp` | Ported (initial server implementation; ARM64 native compile passed) | Weapon ID 34 and Featureful registry/allow-list patch; seven portal entities, follow/hide behavior, randomized placement, cooldown/firing, bolt collision/damage/effects, Gravity Gun release hook and save/restore fields compile for Android ARM64. Runtime, exact Gravity Gun parity, moving-brush attachment, HUD/animation and lifecycle tests remain open |
| M249 | `m249.cpp` | Ported (partial; Featureful base adapted) | Adapter now matches Gunmod's 100-round starting reserve, four bullets per shot, 3 damage per bullet, fixed 6-degree spread, first two fire animations, three fire sounds, recoil/punch and ammo slot position; reload timing and runtime parity still need verification |
| Knife | `knife.cpp` | Ported (partial; Featureful base adapted) | Aligned Gunmod's primary 15-damage slash, fixed 40-damage immediate secondary stab, 0.8 s alt cooldown, stab animation, 32-unit melee path, and slot position; still verify swing cadence, hit hull, texture/decal timing and in-game behavior |
| Shock Rifle | `shockrifle.cpp`, `shock.cpp` | Ported (partial; Featureful base adapted) | Restored Gravity Gun projectile redirection; aligned fire interval (0.33 s), recharge interval (0.6 s), projectile spawn offset, disabled Featureful-only autoaim/crosshair adjustment, and corrected world model from the nonexistent `models/w_shock_rifle.mdl` to Gunmod's `models/w_shock.mdl`; still verify underwater discharge damage and beam/effect parity |
| Displacer | `displacer.cpp`, `displacerball.cpp` | Ported (partial; Featureful base adapted) | Restored Gunmod's Gravity Gun interaction with the Displacer Ball and disabled client weapon prediction to match Gunmod's unpredicted base; still compare teleport/spawn selection, ammo costs, damage/effects and alternate fire |
| Grapple | `grapple.cpp` | Featureful implementation available; Gunmod parity audit pending | Featureful already compiles Grapple and hook-tip entities; compare Gunmod's hook attachment, player pull, release and damage behavior; preserve Gunmod's disabled client prediction |

## Other Gunmod-specific server/shared systems

| System / source | Current status | Missing work |
|---|---|---|
| Physics props | Ported (partial) | Compare all prop keyvalues, shapes, material sounds, break/respawn/explosion behavior, save/restore and map compatibility |
| Gunmod weapon/ammo rules (`gunmod.cpp`) | Ported (partial, non-Co-op) | `mp_gunmod`, `mp_tolchock` cvars, `mp_allow_weapon`, `mp_allow_ammo`, default weapon/ammo allow-lists, non-Co-op spawn loadout, optional toilet prop on weapon respawn, and the independent `mp_lightstyle <number> <pattern>` server command are adapted; full ammo-cap parity for all ammo types remains open |
| Co-op rules (`coop.cpp`) | Deferred to final phase | Implement only after core player, weapon, ammo, entity, client and multiplayer foundations are stable; then port spawn, inventory, revive/respawn, friendly-fire and co-op map behavior |
| Common entity garbage collection (`gravgunmod.cpp`) | Ported (partial) | Added `ent_rungc 0` for conservative cleanup of spark showers, fast-falling pickups/props and gibs; owner/pattern-based cleanup, out-of-world scans and enttools-owned entity cleanup remain deferred |
| Entity tools (`enttools.cpp`) | Base commands provided by Xash3D 0.21; Gunmod-specific extensions not ported | Reuse engine `ent_create`, `ent_fire`, `ent_info`, `ent_list` and `ent_getvars` (server-controlled by `sv_enttools_enable` / `sv_enttools_maxfire`); audit/port only Gunmod additions such as `ent_dump`, per-player create-rate limits, class blacklists, owner checks and owner-scoped cleanup |
| Unpredicted weapon base (`unpredictedweapon.cpp`) | Partially behaviorally replaced | The shared legacy base itself is not copied; current custom weapons preserve its server-authoritative behavior through explicit `UseDecrement() == false` overrides (Gravity Gun, AR2, Big Cock, M249, Knife, Shock Rifle, Displacer and Grapple). Gate of Babylon also explicitly disables client weapon prediction in its initial server implementation |
| Flying crowbar (BMOD) | Ported (partial; initial server entity) | Runtime collision/ownership/pickup behavior, weapon drop/spawn parity, client effects and required assets; runtime not tested |
| Bottle | Ported (partial; initial server prop and player sit state) | Runtime physics, sit detection, breakage/effects and map behavior; runtime not tested |
| Custom shock support | Not ported | Shared shock projectile/effect helpers and damage semantics |
| Grenade changes | Needs audit | Gunmod's timed grenade subclass, gravity-gun interaction, fuse and bounce behavior versus Featureful |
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

These are engine commands, not missing Gunmod game-DLL features. The engine documentation specifies `sv_enttools_enable 1` to enable server-side entity tools and `sv_enttools_maxfire` to cap the number of entities affected by `ent_fire`. Client-side callback scripting additionally requires `cmd_scripting 1`.

Gunmod's `dlls/enttools.cpp` adds game-specific policy and functionality around entity manipulation. The remaining port audit is limited to:
- `ent_dump`, which serializes an entity's save fields for inspection and is not listed in the pinned engine Entity Tools command documentation.
- Gunmod's per-player entity-creation rate accounting (`m_ggm.flEntScore` / `flEntTime`).
- Classname-pattern blacklist entries with block/kick/ban behavior and optional cleanup.
- Owner-aware restrictions for `ent_fire`, including map-entity locking and player-entity restrictions.
- Gunmod entity ownership metadata and owner-scoped `GC_ENTTOOLS` cleanup.

Do not register duplicate handlers for the engine-provided commands. First compare their exact semantics and security limits against Gunmod's wrappers; only add a DLL-side extension where a demonstrable behavior gap remains. Gunmod's original blacklist implementation also contains unsafe bounds/argument handling, so its implementation must not be copied verbatim.
 
## Deferred final phase: Co-op system

Co-op is intentionally scheduled for the final implementation phase. It is not considered abandoned or out of scope. Before starting it, the core Gunmod weapons, ammo/gameplay rules, player behavior, entity systems, client prediction/HUD/events and baseline multiplayer behavior should be ported and audited. Then compare `coop.cpp` against Featureful's game rules and implement the missing co-op behavior as a separate integration stage, including spawn flow, inventory persistence, death/respawn, friendly-fire and map compatibility.

## Client DLL, prediction and HUD

The pinned Gunmod Android client build includes the stock weapon client code and a complete HUD/input/rendering stack, but its `cl_dll/Android.mk` does **not** compile the custom weapon source files. The custom weapons are primarily server-authoritative and use `CBasePlayerWeaponU`; AR2 and Gravity Gun explicitly disable decrement/prediction. Displacer and Grapple override `UseDecrement` back to true and therefore need individual investigation. Consequently, a blanket port of every custom weapon into the client DLL would be incorrect. Client work should be driven by actual networked viewmodel state, HUD/ammo metadata, and event/effect call sites.

| Area | Current status | Missing work |
|---|---|---|
| Custom weapon client code | Needs audit | Original client build omits the custom weapon .cpp files; implement only the client-side viewmodel, HUD, event and local-effect behavior actually required by each server-authoritative weapon |
| Weapon prediction | Partially aligned | Explicitly disabled prediction for all currently implemented Gunmod custom weapons that derive from `CBasePlayerWeaponU`; continue checking client event/HUD state and any remaining weapon-specific prediction paths |
| Weapon events | Not ported | Register and port Gunmod event scripts/handlers, muzzle flashes, shell ejection, sounds, tracers and impact effects |
| HUD weapon selection | Not ported | Custom weapon IDs, slot/position, selection icons and weapon list |
| Primary/secondary ammo HUD | Not ported | Custom ammo names, secondary ammo panel and pickup notifications |
| Custom HUD assets/metadata | Not ported | All custom `sprites/weapon_*.txt`, sprite sheets, icons, crosshair and status indicators |
| Input and view effects | Needs audit | Grapple, displacer, gravgun and custom weapon camera/viewmodel effects |

## Asset and packaging coverage

| Area | Current status | Missing work |
|---|---|---|
| Original Gunmod asset source | Present as pinned submodule | Source is `upstream/gunmod/android/pak/` at the pinned Gunmod commit; keep binary assets out of the public integration repo |
| Gunmod Android asset inventory | Initial inventory verified; source-reference audit added | The pinned source contains 103 files (about 9.89 MB). `scripts/audit-gunmod-assets.py` now scans literal model/sound/sprite/map-style references across Gunmod source and classifies which are present in the Android PAK; references outside the PAK remain explicitly unclassified because they may be supplied by the Half-Life base game, maps or runtime content |
| Runtime asset delivery | Packaging pipeline implemented; runtime pending | Build script creates the original-compatible `extras.pak` from the pinned submodule, places it in Featureful's Android APK assets, and launcher extracts it to private storage then passes `pakfile` to Xash3D 0.21 (`XASH3D_EXTRAS_PAK2`); verify on-device after the full port is ready |
| Base-game assets | External dependency | Valve/Half-Life base-game assets are not part of Gunmod's Android PAK and must be supplied by the installed base game |
| Map/config assets | Not yet inventoried | Check maps, cfg files, skill data, entity definitions and resource manifests; the Android PAK is not assumed to contain all map/config content |

## Source-list finding

The pinned Gunmod Android server build explicitly includes additional sources beyond the stock Half-Life/Featureful baseline, including `gravgun.cpp`, `ar2.cpp`, `big_cock.cpp`, `gateofbabylon.cpp`, `shock.cpp`, `shockrifle.cpp`, `displacer.cpp`, `m249.cpp`, `knife.cpp`, `gunmod.cpp`, `BMOD_flyingcrowbar.cpp`, `bottle.cpp`, `grapple.cpp`, `unpredictedweapon.cpp`, `coop.cpp`, `gravgunmod.cpp`, `enttools.cpp` and `prop.cpp`. Featureful already contains server implementations for several Gunmod-compatible weapons (M249, Knife, Shock Rifle, Displacer and Grapple). The integration patch enables these existing implementations in the mod feature registry; M249, Knife and Shock Rifle have received initial Gunmod parity adapters, while Displacer and Grapple still need deeper behavior audits. Featureful's Shock Beam entity already implements most of the original shock projectile/effect behavior; this port restores its Gravity Gun redirect hook. The current integration CMake patch adds the Gunmod rules module, adapted prop/Gravity Gun/AR2/AR2 energy-ball sources, initial Big Cock/Flying Crowbar/Bottle sources, and the initial Gate of Babylon weapon/portal/bolt implementation to the Featureful **server** target. Therefore the current port is demonstrably incomplete even before runtime testing.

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

The current staged server-side slice—including prop/Gravity Gun, AR2, M249, Knife, Shock Rifle, Displacer/Beam Gravity Gun hooks, Gunmod rules, and initial Big Cock, Flying Crowbar and Bottle implementations—has passed Android arm64-v8a native compilation in earlier runs. This is only a compile result, not proof of runtime behavior or full Gunmod parity. The supplied `engine.log` records missing Gunmod models and sounds and a SIGSEGV at address 0x0 during renderer setup; it does not contain a native backtrace, so the exact crash site is not established. The game-directory warning is expected: Xash3D automatically falls back to `valve`, so it is not treated as a fault or crash cause. The original pinned Gunmod Android PAK has now been inventoried and a build-time `extras.pak` packaging/extraction path has been implemented, but it has not yet been built into an APK or runtime-tested. **APK packaging is paused**: the Android workflow is manual-only and must not be run until the porting matrix and runtime checks are ready. A successful native build alone is not a feature-completion signal.
