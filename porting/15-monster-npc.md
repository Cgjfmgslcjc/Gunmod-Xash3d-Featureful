# 15 — Monster / NPC port

Reference pins: Gunmod `efc110d0e90d4dc3cebcfdcc3cdecc399cbdd7d1`; Featureful `bd4ef3abccb37023c775439ba73fdcf44c5c1e66`; Xash3D FWGS 0.21 `3372becffbaa5ed0cf004c153a3b8f3eca9f3f42`.

## Scope
Audit monster/NPC AI and gameplay deltas: damage responses, schedules/tasks/conditions, relationships/classification, weapon drops, interaction hooks, map-spawn behavior and Gunmod-specific monster entities. Distinguish upstream Featureful behavior already present from true Gunmod-only changes.

## Known integration boundaries
- Gunmod source of truth: `upstream/gunmod/dlls/monsters.cpp`, `monsterstate.cpp`, `schedule.cpp`, `defaultai.cpp`, individual monster sources and `cbase.h`.
- Featureful baseline: corresponding files in `upstream/halflife-featureful/dlls`, plus its monster info/AI helpers.
- Gravity Gun entity interaction is owned by the existing `TouchGravGun` integration and must not be duplicated. Monster-specific overrides may be required only where original Gunmod behavior differs.

## Implementation rules
Do not copy legacy AI implementation wholesale. Preserve Featureful schedules, task IDs, save tables and modern helper APIs. Any changed monster class must retain original classname, keyvalues, spawnflags and save/restore behavior. Check map compatibility and damage attribution.

## Confirmed Gunmod interaction deltas

A pinned-source search found explicit Gravity Gun overrides in:
- `monsters.h`: monster lifetime/owner refresh when grabbed.
- `hornet.h`: transfer owner, double hornet damage and delay pending removal.
- `squeakgrenade.cpp`: reset snark idle sequence on release, extend lifetime and transfer owner.
- `shock.cpp`: transfer owner and rotate the shock beam toward the thrower's view on release.
- `crossbow.cpp`: restore bolt flight/touch/think state on release and aim it toward the thrower's view.
- `displacer.cpp`: transfer owner and trigger the displacer ball on release.

The existing integration patch already provides a generic monster hook and the displacer-ball/shock-beam hooks, but the hornet, snark and crossbow-bolt behaviors still need an explicit Featureful-side parity check. Do not duplicate the existing displacer/shock changes.

## Implemented interaction slice

Added `scripts/apply-gunmod-monster-hooks.py` and wired it into the native build script. It ports the missing Gunmod Gravity Gun callbacks for:
- Snark: switch to idle animation on release, extend its remaining lifetime and transfer its owner handle.
- Crossbow bolt: restore fly/solid/touch/think state and aim the released bolt along the player's view.

The existing Featureful integration patch `0001-enable-gunmod-prop.patch` already implements the Hornet ownership/damage/removal hook, as well as the base monster hook. The existing source-aware adapter also handles Displacer Ball and Shock Beam. Those paths are intentionally not duplicated. The Snark/Crossbow adapter is source-committed and has passed ARM64 translation-unit compilation; only in-game runtime/map checks remain.

## Latest native compile result

The ARM64 build passed compilation of the new Snark/Crossbow interaction changes and the existing Hornet/base monster hooks. The overall build is still blocked by the same unrelated `port/gunmod/gateofbabylon.cpp:450` const-`EHANDLE` cast error. No errors were reported from the monster adapter.

## Status
- [x] Dedicated branch created from `main`.
- [x] Build a classname and function-level delta inventory for the implemented Gravity Gun interaction slice.
- [x] Implement missing Snark and Crossbow Bolt hooks; reuse existing Hornet, base-monster, Displacer and Shock hooks.
- [x] ARM64 translation-unit compilation of the changed monster sources (full build remains blocked by unrelated Gate of Babylon error in the recorded run).
- [ ] Runtime/map verification.

## Coordination
Avoid changes to common weapon adapter files. Coordinate any shared damage/physics/Gravity Gun hooks with the relevant weapon/prop workstreams.
