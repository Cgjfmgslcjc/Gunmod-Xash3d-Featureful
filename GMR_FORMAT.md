# Gunmod Replay (GMR)

## Architecture

The GameDLL recorder writes a frame-indexed binary state stream. It does not
capture pixels and does not run a second simulation. The Launcher controls
recording selection, seeking, playback, and export. Rendering is performed by
the Xash3D engine source itself: GMR playback feeds recorded client-entity
states into Xash3D's existing client scene pipeline, which continues to render
BSP worlds, brush entities, studio models, sprites, particles, decals, lighting,
and HUD content through the normal renderer. No independent GoldSrc renderer
is planned in the Launcher.

The recorder is server-only. It does not add translation units, headers,
definitions, or runtime hooks to libclient_android_arm64.so, and it does not
modify either upstream submodule. The Android build's temporary Featureful PhysicsAPI adapter registers the
recorder as SV_EndFrame, which Xash3D calls after processing the server frame's
entity physics. The SDK worktree is restored after compilation.

## Current recorder controls

Run these commands in the server console:

- gmr_record_start [name]: create recordings/<name>.gmr below the active game
  directory and begin recording.
- gmr_record_stop: close the file and write the terminal chunk.
- gmr_record_status: print the current recording state and counters.

On Android, the active game directory is expected to resolve to the Xash data
directory (for example /storage/emulated/0/xash/valve), producing files under
/storage/emulated/0/xash/valve/recordings/.

## GMR version 1 binary layout

All integers and IEEE-754 floats are little-endian. Strings are encoded as an
unsigned 16-bit byte length followed by UTF-8 bytes. No C/C++ structure is
written directly; fields are serialized individually, so pointer values and
compiler padding never enter the file.

### File header

| Field | Type | Meaning |
|---|---:|---|
| Magic | 4 bytes | GMR followed by a zero byte |
| Version | u16 | 1 |
| Flags | u16 | Reserved, currently 0 |
| Endian marker | u32 | 0x01020304 |
| Reserved | u32 | 0 |
| Initial map | string | Map active when recording began |

### Frame chunk

Every Xash3D server SV_EndFrame callback is recorded after that frame's entity
physics has completed; there is no periodic sampling.

| Field | Type | Meaning |
|---|---:|---|
| Chunk | 4 bytes | FRAM |
| Frame index | u64 | Zero-based, contiguous frame number |
| Server time | f32 | gpGlobals->time |
| Frame time | f32 | gpGlobals->frametime |
| Entity count | u32 | Number of active edicts in this frame |

The file does not store a separate global clock in v1. Readers derive a
monotonic replay timeline by accumulating frame_time after the first snapshot.
The original server_time remains map-local metadata and may reset after MAP.
| Entity records | variable | One record for every non-free edict |

Each entity record contains, in order:

1. Entity index and edict serial number (u32 each).
2. Classname, global name, model, viewmodel, weaponmodel, team, target,
   targetname, netname, message, and four noise strings.
3. Integer state: model index, fix-angle, movement/solid types, skin/body,
   effects, sequence/gait sequence, render mode/effect, death state, weapon
   bits, spawn flags, entity flags, colormap, water state, buttons, impulse,
   player class, weapon animation, duck/step state, game state, old buttons,
   group info, and four user integers.
4. Vectors: origin, old origin, velocity, base velocity, client base velocity,
   move direction, angles, angular velocity, punch angle, view angle, parametric
   end/start positions, absolute/local bounds, size, view offset, render color,
   and four user vectors.
5. Scalar floats: parametric timing, ideal pitch/yaw and speeds, local/think
   times, gravity/friction, animation frame/time/rate, scale/render amount,
   health/frags/damageability, max health/teleport/armor, damage accumulators,
   movement speed, suit timers, max speed/FOV/fall velocity, and four user floats.
6. Four animation controller bytes and two blending bytes.
7. Ten entity references (index + serial pair): chain, damage inflictor, enemy,
   aiment, owner, ground entity, and four user entity references. Null or
   invalid references use 0xffffffff for both values.

The full active entity set is written on every frame. An entity's absence from
the next frame represents its removal; a new index/serial pair represents a
new entity lifetime. The pair prevents edict-slot reuse from confusing replay.

### Map and end chunks

- MAP + length-prefixed map name: marks a map transition within a recording.
- END! + u64 total frame count: marks a cleanly closed recording.

A file without END! is an interrupted recording. A future reader can still
scan complete FRAM chunks up to the last complete chunk.


## Reference timeline reconstruction

`tools/gmr_playback.py` is a host-side reference implementation used to test
GMR indexing, time seeking, entity identity, and interpolation rules. It is
not the production renderer and is not intended to be embedded as a second
renderer in the Launcher. The production GMR parser and playback controller
belong in the Xash3D client engine. It should load the compact frame index,
read only the snapshots surrounding the requested elapsed time, and supply
entity states to the existing Xash3D client scene pipeline. Its seek clock is accumulated frame time from the
start of the recording, not gpGlobals->time: GoldSrc server time can reset when
a new map is loaded. The original per-frame server_time is still retained as
metadata for debugging and map-local timing.

- Entity identity is the pair (edict index, edict serial).
- Position, velocity, view angles, animation frame/rate, and selected render
  values are interpolated between adjacent snapshots.
- Angle interpolation follows the shortest path across the 0/360-degree seam.
- Discrete properties such as model, sequence, skin, effects, and entity
  references remain from the preceding snapshot until the next sample.
- Newly created entities appear at their first recorded sample. Entities
  absent from the next sample remain until that sample boundary.
- Interpolation is disabled across map transitions.
- Only two decoded frames are cached, so seeking a long recording does not
  accumulate every decoded entity snapshot in memory.

This is a reference reconstruction layer, not yet the Android Launcher UI or
the final offline renderer. The renderer still needs to resolve model and map
resources, draw GoldSrc BSP/studio/sprite content, and export frames to a video
encoder. It must consume the reconstructed scene without invoking live Bot AI
or physics.

## Fidelity boundary

Version 1 records server edict state and the animation/render fields exposed
through entvars_t. It does not yet claim pixel-identical reconstruction of
client-only viewmodel prediction, client HUD, client-side particles, or all
transient sound/decal/light events. Those require explicit event capture and
client presentation metadata in later format revisions. The format version
and chunk model leave room for those additions without storing screen pixels.

## Reader and validation

`tools/gmr_reader.py` is a streaming reference reader for GMR v1. It parses the
header, every complete frame and entity record, map-change chunks, and the clean
end marker without loading the complete recording into memory. Run it with:

```sh
python3 tools/gmr_reader.py path/to/recording.gmr
python3 tools/gmr_reader.py path/to/recording.gmr --json
python3 -m unittest discover -s tools -p 'test_gmr_*.py'
```

A recording interrupted before `END!` is reported as incomplete while all
complete frames before the interruption remain readable. The Android native
workflow runs the reader tests before building the ARM64 GameDLL.

## Planned follow-on modules

1. Event capture: sound, decals, dynamic lights, particles, weapon events,
   player input/view events, and client presentation metadata.
2. Resource manifest: map checksum, model/sprite/sound references, and
   validation of the exact assets needed to reconstruct a recording.
3. Replay renderer: resolve GoldSrc BSP, studio model, sprite, texture, and
   lighting resources, then render reconstructed scene states without live
   physics or Bot AI.
4. Launcher exporter: render fixed-rate output frames, encode H.264/AAC, and
   mux MP4. Export frame rate is independent of the recorded game's display FPS.

The Xash3D-derived renderer must be audited for its actual source-file
dependencies and license notices before being redistributed. The GameDLL SDK
and engine source trees remain pinned and unmodified.
