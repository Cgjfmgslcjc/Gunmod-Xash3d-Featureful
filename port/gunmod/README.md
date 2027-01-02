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

## Gate of Babylon integration

Gate of Babylon is integrated as an extension-owned server weapon in
`port/gunmod/gateofbabylon.cpp`. Its weapon ID is 35 (the first unused slot
after the existing Gunmod extension IDs), and its map/runtime classnames remain
`weapon_gateofbabylon`, `gateofbabylon_spawner`, and
`gateofbabylon_bolt`.

The implementation includes up to seven independently positioned portal
entities that follow their owner, hide while another weapon is active, and
automatically fire toward the player's traced aim point on independent
0.5–1.0 second cooldowns. Secondary attack adds portals; after the seventh,
the next secondary attack removes all portals. Primary attack can request an
immediate shot from one ready portal. Bolts use the original high-speed flight
and reduced underwater speed, emit a gold trail and underwater bubbles,
damage players/monsters, stick briefly to world geometry, and can be caught
and relaunched by the Gravity Gun. Weapon, portal and bolt state use
save/restore fields with EHANDLE links so portal ownership survives saves.

The source is compiled only into the server extension, preserving the
previously validated unmodified Featureful client library. The existing
`weapon_gateofbabylon.txt` HUD manifest is included in the Android extras PAK
by the asset packager. Stock Half-Life assets (crowbar models, lightning
sprite, crossbow sounds) are reused rather than duplicated.

## Jump Kit movement integration

The `item_jumpkit` pickup is implemented in `jumpkit.cpp`. It grants a
persistent player capability without changing native GoldSrc jump values.
Movement logic in `jumpkit_shared.cpp` is compiled into both client and server
libraries for matching prediction.

The build temporarily injects shared hooks into Featureful `PM_Move` using
`scripts/apply-gunmod-jumpkit-pm.py` and restores the pinned upstream source
afterward. The pickup currently reuses `models/w_longjump.mdl` as a placeholder.

Initial tuning: 350 units/s second-jump impulse, 250 units/s slide-entry
threshold, 0.95-second wallrun hang before descent, and 45-unit maximum descent.
Wallrun contact and movement behavior remain subject to follow-up fixes and
in-game testing.

## Client-slot-free server Bot architecture

The current migration branch creates Cbots as ordinary server-owned
`CBasePlayer` entities using the extension-owned `gunmod_bot` classname.
They do not call `CreateFakeClient`, `ClientConnect` or
`ClientPutInServer`, and their quota is no longer limited by
`gpGlobals->maxClients`. Each Bot still occupies a normal server edict and
therefore remains subject to the engine edict limit.

`CGunmodServerBotPlayer` keeps the existing player inventory, weapon,
damage and relationship behavior while reporting `IsNetClient() == FALSE`
and suppressing client HUD updates. The Bot controller drives horizontal
movement with server `WalkMove`, uses server step physics for gravity and
jump velocity, and advances the normal player weapon frame directly. Legacy
FakeClients retained across an older map transition still have a compatibility
movement/removal path.

Bot identity and AI state are keyed by Gunmod's logical Bot slot and edict
serial number, not by client index. Chat interaction uses these logical slots;
server-owned Bot chat is broadcast with a neutral SayText sender index so the
client HUD never indexes player-info arrays using an edict index outside the
client range.

This is an in-progress migration. Custom scoreboard rows, death/score message
integration, full crouch/ladder/water movement parity, server-side player sound
registration, and runtime verification remain outstanding. Do not treat this
branch as a tested release until its Android build and in-game multiplayer
tests pass.

## Co-op Cbot spacing and transition equipment

In Co-op, Cbots apply a local separation steering force when they approach
another live Cbot. This is movement steering rather than a collision dependency,
so it continues to work when player-player collision is disabled. Explicit
hold-position orders take precedence.

- `gm_bot_separation 1`: enable automatic Cbot spacing (default).
- `gm_bot_separation 0`: disable the spacing behavior.
- `gm_bot_separation_distance 104`: preferred minimum horizontal spacing in
  world units; runtime values are clamped to 48–192.

When the Co-op transition barrier commits a level change, each Cbot's owned
weapon classnames, loaded clips, reserve ammo, active weapon, long-jump
capability, suit/item bits and weapon-hobby preference are snapshotted. The
snapshot is restored if the engine retains the FakeClient or when the Cbot is
recreated on the next map. This is server-side and does not change human-player
inventory handling.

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

## Build Block weapon (surface-textured cube)

The extension registers `weapon_buildblock` in weapon slot 42. Primary attack
places a 38-unit grid-aligned cube; secondary attack removes the traced block.
The server entity uses `SOLID_BBOX` for collision and owns placement/removal.
A per-map limit of 96 blocks bounds entity growth.

The cube is rendered by the client extension as six world-space TriAPI quads.
The normal camera-facing sprite draw is suppressed in the temporary
Featureful `HUD_AddEntity` hook. The generated checker SPR is loaded only as
a texture source and its image is mapped onto all six cube faces; it is not
rendered as a billboard. The sprite generator is
`scripts/generate-buildblock-sprite.py`. The Featureful hook is applied only
inside the build worktree and restored afterward. No StudioMDL model is used
for the block itself.

The ARM64 build workflow publishes the generated texture separately at
`dist/game-resources/sprites/buildblock.spr`, because runtime game resources
are installed outside the APK. Install it as `sprites/buildblock.spr` in the
active game/mod directory before testing the block renderer.

The weapon currently borrows the Gauss view/player/world models. Placement
overlap rejection, placement preview, and runtime visual/collision validation
remain pending.
