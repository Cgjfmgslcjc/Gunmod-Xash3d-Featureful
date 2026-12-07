# 17 — Grenade / throwable parity

Reference pins: Gunmod `efc110d0e90d4dc3cebcfdcc3cdecc399cbdd7d1`; Featureful `bd4ef3abccb37023c775439ba73fdcf44c5c1e66`; Xash3D FWGS 0.21 `3372becffbaa5ed0cf004c153a3b8f3eca9f3f42`.

## Scope
Compare Gunmod's timed hand grenade and related throwable behavior with Featureful: fuse timing, bounce/friction, detonation radius/damage, owner attribution, underwater behavior, animation/throw velocity, save/restore and Gravity Gun pickup/redirect/release interactions.

## Important distinction
The AR2 energy sphere (`ar2grenade`) is a dedicated projectile and is owned by the AR2 workstream. Do not edit `ar2ball.cpp` / `ar2ball.h` or merge its fuse/impact behavior into the ordinary hand grenade.

## Source paths
- Gunmod: `upstream/gunmod/dlls/handgrenade.cpp`, `ggrenade.cpp`, grenade-related weapon source and `gravgunmod.cpp`.
- Featureful: `upstream/halflife-featureful/dlls/handgrenade.cpp`, `ggrenade.cpp`, `grenadelauncher.cpp` and the shared explosion/damage helpers.

## Implementation rules
Retain Featureful entity lifecycle and save/restore conventions. Port the actual Gunmod deltas, not a second copy of stock grenade code. Keep classname and map/weapon compatibility stable. Any Gravity Gun hook must use the existing `TouchGravGun` integration rather than introducing a competing interaction path.

## Status
- [x] Dedicated branch created from `main`.
- [ ] Confirm exact Gunmod grenade source and behavior delta.
- [ ] Implement grenade adapter/patch.
- [ ] Android ARM64 compile.
- [ ] Fuse, bounce, blast, water, save/restore and Gravity Gun runtime tests.

## Coordination
Do not touch AR2 projectile files. Coordinate with the Gravity Gun/physics-prop workstream before modifying shared entity interaction hooks.
