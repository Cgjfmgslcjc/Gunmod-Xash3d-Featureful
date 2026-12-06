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
- The Android build script applies an opt-in CMake patch that adds this source to Featureful's server target.
- The first Android compile is still required; further compiler-reported API differences may remain in this implementation.
- The original pinned Gunmod files remain available in `upstream/gunmod/dlls/`.
- Never replace Featureful core headers with Gunmod's legacy versions.
