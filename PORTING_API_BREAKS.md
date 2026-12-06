# Gunmod-to-Featureful API porting blockers

This file records concrete source-level incompatibilities found while tracing the Android Gunmod source list against the pinned Featureful SDK. It is a porting checklist, not a claim that these files have already been adapted.

## 1. Weapon base class and registration

Gunmod's gravity gun is declared as:

```cpp
class CGravGun : public CBasePlayerWeaponU
```

Its legacy adapter (`unpredictedweapon.h`) derives from the old `CBasePlayerWeapon` and only overrides `UseDecrement()`, save/restore and a weapon time-base helper.

Featureful's current weapon interface has a different contract:

- `WeaponId() const` is a required virtual method.
- `GetItemInfo(ItemInfo*)` returns `bool`, not the legacy `int`.
- `GetDefaultParameters() const` is required.
- `AddToPlayer(CBasePlayer*)` returns `bool`.
- `Holster()` has no legacy `skiplocal` parameter.
- The modern base weapon also owns configurable weapon parameters, ammo registration and weapon-state synchronization.

The staged `port/gunmod/gravgun.cpp` now removes the legacy `CBasePlayerWeaponU` shim and derives directly from Featureful's `CBasePlayerWeapon`. It implements `WeaponId()`, `GetDefaultParameters()`, the modern `bool` method signatures, `LINK_WEAPON_TO_CLASS`, and `WEAPON_GRAVGUN = 31`. `UseDecrement()` is explicitly false because the original Android source builds the gravity gun only into the server library. The source still needs compiler and runtime verification.

The legacy Gunmod custom IDs (17 through 25) must not be copied blindly into Featureful's `weapon_ids.h`; first inspect the complete modern ID table and reserve non-conflicting IDs.

## 2. Player state and Gunmod runtime

`gravgunmod.cpp` is not a standalone utility file. It references Gunmod-specific player state such as `CBasePlayer::m_ggm`, menu state, connection/spawn state, player identity, vote state and cooperative helpers.

Featureful has no matching `m_ggm` player member in its current player class. Porting this file requires a deliberate player-state design:

1. Add a Featureful-owned Gunmod player extension/state structure.
2. Define initialization, disconnect and respawn lifecycle handling.
3. Add save/restore only for persistent fields; do not serialize transient pointers or menu callbacks.
4. Port command/menu handling through current engine message and player APIs.
5. Separate generic Gunmod cvars from cooperative-only state.

Blindly copying `player.h` or `player.cpp` from Gunmod would overwrite a large amount of newer Featureful behavior and is not acceptable.

## 3. Prop entity API

Gunmod's `prop.cpp` implements the `prop` entity and custom breakable / physics behavior. Its old damage override uses:

```cpp
int TakeDamage(entvars_t*, entvars_t*, float, int)
```

Featureful's entity API now uses `TakeDamage(entvars_t*, entvars_t*, const DamageInfo&)` and returns `TakeDamageResult`. Death handling also uses `KilledResult` rather than the old integer convention.

The staged `port/gunmod/prop.cpp` and `prop.h` adapt `TakeDamage` to `DamageInfo` / `TakeDamageResult`, `Killed` to `KilledResult`, and update the radius-damage and player weapon-pointer calls. The Featureful integration patch also adds an opt-in `TouchGravGun` base hook and transient `m_fireState`, with `CProp` overriding the hook. Further compiler-driven review is still required; the adapted source has not yet been built.

## 4. Shared/client weapon behavior

Gunmod's Android server makefile includes `gravgun.cpp`, `ar2.cpp`, `big_cock.cpp`, `gateofbabylon.cpp`, `shock.cpp`, `shockrifle.cpp`, `displacer.cpp`, `knife.cpp`, `grapple.cpp` and other custom sources. The legacy client makefile separately compiles weapon/event/HUD code.

Featureful deliberately compiles several weapon implementations into both server and client targets for prediction. Each ported weapon must be classified as one of:

- server-only entity/gameplay code;
- shared server/client weapon code;
- client-only event, viewmodel or HUD code.

Do not add every legacy file to both CMake targets. That creates duplicate symbols, missing client exports or prediction mismatches.

## 5. CMake integration policy

The old Gunmod `Android.mk` is useful as an inventory of the Android source set, but not as the build definition. It uses obsolete ABI assumptions and old API headers.

The integration must:
- use Featureful's `server` and `client` CMake targets;
- add adapted files to the correct target source lists;
- preserve `LibraryNaming.cmake` output names;
- compile both targets with the same Android ABI;
- keep the legacy Gunmod sources available through the pinned upstream submodule for diffing.

## First implementation slice

The first gameplay source slice is now staged as the prop entity and gravity gun. The remaining steps are:

1. Compile the staged server-side sources with the Android ARM64 NDK and resolve remaining API mismatches.
2. Port the required player state and cvars from `gravgunmod.cpp` without replacing Featureful's `player.h` or `player.cpp`.
3. Test pickup, grab, hold, throw, damage, death, save/load and multiplayer ownership.
4. Add any client-side events or prediction only where the weapon design requires them; the current gravity gun slice deliberately disables client prediction.
5. Continue with the remaining weapons and then the cooperative / EntTools systems.
