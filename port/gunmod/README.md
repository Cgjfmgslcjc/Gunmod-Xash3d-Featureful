# First adapted Gunmod gameplay source: prop entity

This directory contains the first API-adapted source slice for the Gunmod physics prop entity.

Files:
- `prop.h`
- `prop.cpp`

Changes against the pinned Gunmod source:
- Converted `CProp::TakeDamage` to Featureful's `TakeDamageResult TakeDamage(..., const DamageInfo&)` contract.
- Preserved the original impact impulse, breakable damage multipliers, poison reduction, delayed break and sound behavior.
- Converted `CProp::Killed` to return `KilledResult` and accept both inflictor and attacker.
- Updated the legacy respawn declaration to Featureful's `bool` signature and removed obsolete `GetWeaponPtr()` calls (Featureful stores the active weapon directly as `CBasePlayerWeapon*`).
- Updated the toilet-touch kill call to the modern three-argument `Killed` signature.
- Updated the class declarations to explicitly override Featureful's current entity interface.
- Kept the original save/restore fields and the rest of the prop physics implementation unchanged.

Status:
- This is an API adaptation checkpoint, not a verified compile.
- The source is intentionally staged outside Featureful's active CMake source list until the remaining 1,294-line implementation has been checked for additional API differences.
- The original pinned Gunmod files remain available in `upstream/gunmod/dlls/`.
- Never replace Featureful core headers with Gunmod's legacy versions.
