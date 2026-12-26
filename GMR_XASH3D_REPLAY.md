# GMR playback inside Xash3D

## Rendering ownership

The Launcher does not implement a GoldSrc renderer. It is a controller and
export front end. The production playback implementation belongs to the
Xash3D client engine and must use the existing world/model loading, visibility,
scene assembly, lighting, effects, and renderer code.

The Python module `tools/gmr_playback.py` is only a host-side reference for
GMR file indexing, elapsed-time seeking, entity identity, and interpolation.
It is useful for format tests, but it is not shipped as a renderer and should
not be ported into the Launcher as a second scene implementation.

## Verified Xash3D integration seam

Inspection of the Xash3D FWGS client source identifies the following existing
path in `engine/client/cl_frame.c`:

1. `CL_ProcessPacket(frame_t *)` transfers a completed frame into
   `clgame.entities`, updates each entity's current/previous state, and runs
   the normal entity-state processing.
2. `CL_EmitEntities()` assembles the scene for the renderer.
3. `CL_EmitEntities()` calls `CL_LinkPlayers()` and
   `CL_LinkPacketEntities()`, which in turn use `CL_AddVisibleEntity()`.
4. `CL_AddVisibleEntity()` passes entities through the loaded client GameDLL
   and then to `ref.dllFuncs.R_AddEntity()`.

The GMR engine adapter should create a synthetic client frame from the
recording and feed it through this existing path. The existing renderer then
continues to handle BSP world rendering, brush entities, studio models,
sprites, entity effects, and the loaded GameDLL's entity hooks.

## Engine-side implementation layout

The planned engine files are:

- `engine/client/cl_gmr.c`: GMR binary reader, frame-offset index, seek clock,
  map transition handling, and native playback controls.
- `engine/client/cl_gmr.h`: internal engine declarations.
- `engine/client/cl_frame.c`: a narrow hook at the start of
  `CL_EmitEntities()` to ask the GMR adapter to populate the current synthetic
  client frame before the existing validity checks and scene assembly.
- `engine/client/client.h`: declarations only if required by the engine's
  existing internal header conventions.

The adapter should populate the current `frame_t` and the corresponding
`cls.packet_entities` ring entries, then use `CL_ProcessPacket()` to update
`clgame.entities`. It must set a valid frame and current parse counters
consistently with the normal client path. It must not call the local server
frame loop, GameDLL physics, Bot AI, or server think functions.

For each entity, the adapter resolves the recorded model through Xash3D's
normal model table and maps the recorded state into `entity_state_t`. Entity
identity is tracked by the GMR edict index plus serial number; serial changes
reset interpolation history instead of reusing stale positions or animation
state. The selected pair of GMR snapshots is interpolated on the accumulated
recording clock. At a map chunk, the engine uses its normal client map/world
transition path, clears old entity and interpolation state, then applies the
next map's first snapshot.

The exact pinned source is Xash3D FWGS 0.21 commit
`d6b54aaf6c1d8518e08404a842f3f6ee02cef3cc`. The adapter must be built into
the Android client engine target, not the GameDLL and not the dedicated-server
target.

## Launcher-to-engine control surface

The Launcher needs only a small control surface:

- open a GMR file;
- play / pause;
- seek to elapsed seconds;
- set playback speed;
- close the recording;
- query duration, current time, current map, and load/error state.

These calls should update playback state safely and let the engine's render
thread apply the requested sample. They do not submit individual model draw
calls from Java/Kotlin and do not bypass Xash3D's renderer.

The MP4 exporter should request deterministic timestamps from the playback
clock, render each requested timestamp through the same Xash3D scene path, and
submit the completed frame to the encoder. This keeps preview and export
visually consistent.

## Fidelity requirements beyond entity snapshots

GMR v1 captures server entity state, but it does not yet capture everything
needed for a faithful replay. Subsequent format versions need to record:

- player clientdata and weapon data used by HUD/ammo/weapon animation;
- sound starts, stops, channels, pitch, volume, and spatialization data;
- temporary entities, events, decals, particles, dynamic lights, and beam
  creation/removal;
- view angles, FOV, view punch, camera/intermission state, and relevant input;
- resource identifiers and a manifest of map/model/sprite/sound assets;
- map transition metadata and any state needed to restore client DLL state.

These are capture-format tasks. They should be added to the recorder and the
native Xash3D playback adapter, not implemented as a parallel Launcher
renderer.
