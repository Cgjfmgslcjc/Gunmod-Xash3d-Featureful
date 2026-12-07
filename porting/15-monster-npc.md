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

## Status
- [x] Dedicated branch created from `main`.
- [ ] Build a classname and function-level delta inventory.
- [ ] Implement only missing Gunmod-specific hooks/entities.
- [ ] Android ARM64 compile.
- [ ] Runtime/map verification.

## Coordination
Avoid changes to common weapon adapter files. Coordinate any shared damage/physics/Gravity Gun hooks with the relevant weapon/prop workstreams.
