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

## Implemented source slice

- Added `port/gunmod/gm_grenade.h/.cpp`, a Featureful `CGrenade` subclass linked as `gm_grenade`.
- Reuses Featureful explosion, radius damage, ownership, and base save/restore behavior.
- Restores Gunmod's distinct collision debounce, slow-motion danger sound, bounce friction, tumble timer, water slowdown and damage impulse.
- Stores debounce/danger state in entity vars to avoid adding unsaved C++ member state.
- Added `scripts/apply-gm-grenade.py` to register the source in the Featureful server CMake target and point the configurable hand-grenade weapon at `gm_grenade`.
- Wired the adapter into `scripts/build-android-baseline.sh`.

Important: this source slice is committed, but it is not yet compile-verified or runtime-verified. Exact throw-velocity parity and cooked-fuse timing still require in-game testing.

## Latest native compile result

The ARM64 build compiled `port/gunmod/gm_grenade.cpp` successfully after correcting its Featureful base-class references. The overall native build still fails in the unrelated existing `port/gunmod/gateofbabylon.cpp:450` EHANDLE cast (`const EHANDLE` cannot be cast directly to `const CBaseEntity*`). No grenade-source compiler errors remain in that run. The Gate of Babylon compile blocker is recorded as an external integration dependency, not silently attributed to the grenade adapter.

## Status
- [x] Dedicated branch created from `main`.
- [x] Confirm exact Gunmod grenade source and behavior delta.
- [x] Implement grenade adapter/patch.
- [x] ARM64 translation-unit compilation (the full build was blocked by the unrelated Gate error in the recorded run).
- [ ] Re-run full Android ARM64 build after current mainline integration fixes.
- [ ] Fuse, pitch-dependent throw, bounce, blast, water, save/restore and Gravity Gun runtime tests.

## Coordination
Do not touch AR2 projectile files. Coordinate with the Gravity Gun/physics-prop workstream before modifying shared entity interaction hooks.


## Follow-up source parity corrections

A direct comparison against the pinned `upstream/gunmod/dlls/ggrenade.cpp` found three behavior details worth preserving, now corrected in `gm_grenade.cpp`:

- The original custom grenade subtracts incoming damage from `pev->health` before delegating to the base monster damage routine. This effectively applies the hit twice in the legacy implementation; the adapter now preserves that observed low-durability behavior rather than silently changing it.
- The original fuse check runs before the `IsInWorld()` removal check. The adapter now detonates an expired grenade before checking bounds, matching the original ordering.
- Radius damage now supplies the same explicit default explosion-radius multiplier used by the current Featureful grenade implementation, with the Gunmod damage value of 100.

The adapter still needs a native compile after these changes and in-game checks. Exact pitch-dependent throw speed has since been traced to Featureful's `CConfigurableWeapon::ProjectileAttack()` and the adapter now forces `GRENADEPHYS_CLASSIC`, matching Gunmod's `4.0` multiplier and `500` cap. See the follow-up section below.


### Rebuild after parity corrections

Workflow run `48108555837` reached the ARM64 C++ build after the three corrections above. The log shows `port/gunmod/gm_grenade.cpp.o` was compiled without a grenade-source diagnostic. The overall native build still stopped on the known unrelated Gate of Babylon error at `gateofbabylon.cpp:450` (invalid cast from `const EHANDLE` to `const CBaseEntity*`). This is source-compilation evidence for the grenade translation unit, not a successful full native build.

### Classic throw-physics parity (resolved at source level)

The pinned Featureful `CConfigurableWeapon::ProjectileAttack()` already contains the same pitch remapping as Gunmod:

- Add player punch angle when `projectileRespectPunchangle` is enabled.
- For grenade physics, remap pitch with the `-10` degree offset and the original positive/negative pitch scaling.
- Compute launch speed as `(90 - adjustedPitch) * 4.0`, capped at `500.0`.
- Use the remapped forward vector and add the player's current velocity.

The important mismatch was the hand-grenade configuration selecting `GRENADEPHYS_AUTO`. That setting allows the player's new-grenade-physics preference to switch to the anniversary formula (`6.5` multiplier and up to `1000` speed). Gunmod always uses the classic `4.0` / `500` behavior.

Updated `scripts/apply-gm-grenade.py` to set `projectileGrenadePhysics = GRENADEPHYS_CLASSIC` for the adapted hand grenade. This reuses Featureful's existing exact pitch/velocity implementation instead of duplicating it in `CGMGrenade`. The weapon configuration also retains its 16-unit forward offset, absolute player-velocity addition, punch-angle handling and cooked three-second fuse.

This resolves the code-path discrepancy by source inspection. The transformed source still needs an automated adapter check/build and in-game confirmation of low/high pitch throws and cooked fuse timing.

### Native rebuild after classic-physics adapter update

Workflow run `48117948653` (job `147660364698`, commit `9904b1051e636e5ac7847f794440dab248b7c803`) executed the updated build pipeline. The log shows `port/gunmod/gm_grenade.cpp.o` compiled successfully; the build stopped at the pre-existing `port/gunmod/gateofbabylon.cpp:450` invalid `EHANDLE` to `CBaseEntity*` cast. This confirms the grenade translation unit remains clean after the adapter-script update, but does not prove a complete ARM64 library build. The same Gate compile blocker has since been fixed on `main`; this task branch has not absorbed that unrelated workstream's change.

### Spawn/bounce parity correction and save/restore caveat

A closer comparison of Gunmod `CGMGrenade::Spawn()`, `ShootTimed()` and `BounceTouch()` against the Featureful base class clarified an important distinction: map-spawned grenades use the simple `Spawn()` defaults, while thrown grenades explicitly receive `friction = 0.8`, `gravity = 1.0`, and a random initial sequence (`3..6`) in `ShootTimed()`. The adapter now keeps the map-spawn path free of those launch-only overrides, but restores all three values after Featureful's base `LaunchAsProjectile()` for thrown grenades. The original ground-bounce animation sets sequence 1 and stops the framerate below 0.5; it does not explicitly reset the animation frame, so that extra reset was removed. The danger-sound radius uses Gunmod's exact `pev->dmg / 0.4` expression, and the first think is scheduled immediately.

#### Save/restore factory identity (source-level issue fixed)

The first adapter draft copied Gunmod's runtime classname assignment (`grenade`) while registering the subclass under `gm_grenade`. Inspection of Xash3D 0.21's `CreateEntitiesInRestoreList()` shows that restored entities are recreated with `SV_CreateNamedEntity(..., pTable->classname)`; the factory is therefore selected from the saved runtime classname. With `grenade`, a restored adapter projectile would be instantiated as Featureful's stock `CGrenade`, losing the subclass's custom `BounceTouch` and `TumbleThink` behavior.

The adapter now restores `pev->classname = "gm_grenade"` after the Featureful base `Spawn()` and launch path. This deliberately differs from the legacy Gunmod runtime classname, but preserves the correct subclass identity across Xash save/restore. The entity factory remains `LINK_ENTITY_TO_CLASS(gm_grenade, CGMGrenade)`, and the hand-grenade weapon already creates this classname. The saved entvars (`fuser1` / `iuser1`) retain the collision debounce and danger-sound state. This is a source-level correction; a live-grenade save/load test is still required to verify callbacks and state at runtime.

### Featureful base-launch side effects neutralized

The pinned `CGrenade::LaunchAsProjectile()` applies gravity `0.5`, friction `0.8`, random sequence `3..6`, and a 0.1-second first think. Comparing Gunmod's actual `ShootTimed()` showed that friction `0.8` and random sequence `3..6` are in fact required for launched grenades, while gravity must be restored to `1.0` and the first think must be immediate. The adapter now does exactly that after the base launch, and aligns model angles to actual velocity. This is distinct from map-spawned grenade defaults.


### Latest ARM64 build after physics correction

Workflow run `48119020720` compiled both `port/gunmod/gm_grenade.cpp.o` and the modified client/server hand-grenade source without grenade-related diagnostics. The overall build still fails only at the unrelated `port/gunmod/gateofbabylon.cpp:450` `EHANDLE` cast. Subsequent source-only corrections restored Gunmod's thrown-grenade `friction = 0.8` and random sequence `3..6`, and removed an extra frame reset; these newest edits require one more build pass.

### Verification after the final launch-physics correction

Workflow run `48314417371` (job `148339930536`, commit `d18b6b8da78d0eeed3a2274583069e9e3d59a6d9`) compiled `gm_grenade.cpp.o` and the modified `handgrenade.cpp.o` without any diagnostics from either file. The build still stops at the unrelated Gate of Babylon `EHANDLE` cast in this task branch. The final launch correction now matches the original Gunmod `ShootTimed()` values (`gravity = 1.0`, `friction = 0.8`, random sequence 3–6, immediate first think); the previous note that removed friction/sequence was incorrect and has been superseded.

### ARM64 rebuild after save/restore classname fix

Workflow run `48353452154` (job `148480046912`, source commit `7eda7fa5a902768145690b7527d9d629fdfbcc31`) compiled `port/gunmod/gm_grenade.cpp.o` successfully after the runtime classname change. The full native build remains blocked at the same unrelated `port/gunmod/gateofbabylon.cpp:450` invalid `const EHANDLE` to `const CBaseEntity*` cast. This confirms the classname fix compiles, but does not substitute for a full library build or a live save/load test.
