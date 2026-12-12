# Gunmod full rewrite layer

This branch is the complete Gunmod-to-Featureful port, not an AR2-only patch
and not a small collection of optional weapons. All Gunmod-specific behavior
must be implemented in this repository's extension layer while the pinned
Featureful SDK and Xash3D FWGS submodules remain byte-for-byte untouched.

## Non-negotiable source boundary

- Never edit, patch, generate files into, or commit changes under
  `upstream/halflife-featureful` or `upstream/xash3d-fwgs`.
- Integrate through the external CMake overlay in
  `cmake/GunmodProjectInclude.cmake`, extension-owned source files, and
  extension-owned assets/configuration only.
- Do not alter existing Featureful members, virtual hooks, weapon IDs,
  registrations, registry entries, or build files. Gunmod additions belong in
  extension-owned headers and source files. The extension may define its own
  unused weapon-ID slots and register new weapon/entity classnames through the
  existing `WeaponRegistrator`, `LINK_WEAPON_TO_CLASS`, and
  `LINK_ENTITY_TO_CLASS` APIs; it must not renumber or replace native entries.
- Use Featureful APIs as they exist at the pinned revision. If an API is
  insufficient, implement an adapter/dispatcher in `port/gunmod`; do not
  solve it by modifying the SDK.
- Reuse a Featureful implementation only after source and behavior comparison
  proves it is equivalent. A same-named weapon is not proof of parity.

## Required full coverage

The port must cover the complete upstream Gunmod behavior, including:

1. Server gameplay: every Gunmod weapon and its primary/secondary attacks,
   reloads, ammo rules, projectiles, damage, entities, props, pickups,
   interactions, player state, game rules, co-op behavior and map-facing
   classname/KeyValue contracts.
2. Client gameplay: weapon metadata and IDs, prediction, events, input,
   view/world models, animation, muzzle flashes, beams, particles, HUD,
   secondary-ammo displays, status messages and spectator/network behavior.
3. Content: models, sprites, sounds, event scripts, weapon HUD manifests,
   map resources, configuration files and entity definitions.
4. Platform integration: Linux/desktop and Android native build integration,
   correct client/server source ownership, ARM64 compatibility and packaged
   game assets.

The original Gunmod source pinned in `upstream/gunmod` is the behavioral
reference. The pinned Featureful SDK is the target API and source of generic
engine/game facilities. Xash3D FWGS 0.21 is the engine target.

## Deferred source: Gate of Babylon

`gateofbabylon.cpp` exists in the pinned upstream source tree, but it was not
compiled by the upstream `dlls/CMakeLists.txt` build and was not present in the
user's old-engine in-game test. It is therefore excluded from the active port,
including its client registry mirror, HUD manifest, and Gravity Gun interaction.
Do not restore or implement it as part of normal weapon parity. Keep it deferred
for possible future investigation if the weapon is confirmed to be usable.

## Current implementation status

The files currently present in this directory are an incomplete implementation,
not a finished full port. In particular, server-only weapon code does not
constitute client parity. The existing extension source list is only a partial
build integration and must grow as the complete client/server rewrite lands.

Use `scripts/audit-gunmod-source-parity.py` to enumerate every upstream C/C++
source file and classify it as byte-identical to Featureful, changed at the
same path, or Gunmod-only. Changed files require behavioral comparison;
Gunmod-only files require an extension port or an explicit documented decision
that the source is obsolete/platform-only. Do not copy the entire upstream
Gunmod SDK over Featureful.

## Build and acceptance rules

- The external overlay must attach all required extension-owned translation
  units to the existing Featureful client/server targets and fail closed when
  a required target/source is absent.
- The pinned SDK worktree and index must remain clean before and after builds.
- No duplicate implementations of behavior already proven equivalent in
  Featureful; no silently omitted Gunmod behavior.
- A successful compile is necessary but not sufficient. Validate weapon
  registration, prediction, events, HUD, map entities, save/restore, networking,
  Android loading and in-game behavior.
- AR2 and its energy ball are a high-priority acceptance path, but completion
  means the entire Gunmod feature set is covered.

The read-only source parity audit and upstream-integrity checks are automated.
Runtime parity still requires native builds and in-game testing.
