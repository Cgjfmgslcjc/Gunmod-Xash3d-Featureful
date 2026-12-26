# Gunmod Replay (GMR)

## Architecture

The GameDLL recorder writes a frame-indexed binary state stream. It does not
capture pixels, render frames, or run a second simulation. The recorder is
server-only and is attached to Featureful's existing server frame-end callback.

The Launcher owns GMR file selection, parsing, frame indexing, playback time,
seeking, interpolation, preview, and video export. Its existing rendering
surface is based on Xash3D source code; replay frames must be presented through
that existing Xash3D-derived rendering capability. The Launcher must not grow
a separate GoldSrc renderer.

**The Xash3D engine source and its client/server runtime are not modified for
GMR playback.** No GMR parser, playback hook, synthetic network frame, or
recording-specific code is added to Xash3D. The GMR-to-scene adapter belongs
on the Launcher side and consumes the recorded state stream.

The recorder does not modify Featureful's client library. The Android build's
temporary Featureful PhysicsAPI adapter registers the recorder as
SV_EndFrame, which captures entity state after the server frame's physics
has completed. The upstream Xash3D submodule pin remains unchanged.

tools/gmr_reader.py and tools/gmr_playback.py are host-side reference
implementations for validating the binary format, indexing frames, rebuilding
the elapsed-time timeline, and testing interpolation. They are not renderers
and are not a substitute for the Launcher's Xash3D-based rendering surface.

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
| Entity records | variable | One record for every non-free edict |

The file does not store a separate global clock in v1. Readers derive a
monotonic replay timeline by accumulating frame_time after the first snapshot.
The original server_time remains map-local metadata and may reset after MAP.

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
belong in the Launcher. It should load a compact frame index, read only the
snapshots surrounding the requested elapsed time, and convert them into scene
state for the Launcher's existing Xash3D-source rendering surface. Its seek
clock is accumulated frame time from the start of the recording, not
gpGlobals->time: GoldSrc server time can reset when a new map is loaded. The
original per-frame server_time is still retained as metadata for debugging
and map-local timing.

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

This reference layer does not draw anything. The production implementation
will be a Launcher-side GMR playback adapter. It reconstructs recorded entity
state at a requested elapsed timestamp and provides the resulting scene to
the Launcher's existing Xash3D-source rendering surface. It must not invoke
live server physics, Bot AI, or entity think functions, and it must not add
recording-specific hooks or code to the Xash3D engine.

## Android Launcher implementation status

The Gunmod launcher overlay now includes a GMR entry point and an Android
SAF file picker. `launcher/GmrActivity.java` scans GMR v1 on a worker thread,
builds a compact timeline metadata list (including each FRAM byte offset and entity count),
displays map/frame/time information, and preserves all complete frames when
the final chunk is truncated. Timeline lookup uses a binary search over the
recorded clock rather than scanning every frame on each UI tick. The launcher
now has a random-access v1 snapshot reader: it seeks to indexed FRAM offsets,
decodes complete entity records, matches entity identity by (edict index,
serial), and interpolates continuous transform/render fields without blending
across map transitions. The first snapshot is decoded when a file is loaded
to validate that the index and entity schema agree. This is still data-level
scene reconstruction, not Xash3D visual scene playback.

The launcher UI exposes the already specified 30/60/120 FPS export choices
and independent output width/height fields. These are currently presentation
controls only: the Xash3D-source render-frame bridge, entity-state scene
adapter, and FFmpeg encoder/mux pipeline still need to be connected before
visual playback or MP4 export can be considered functional.

The planned Android encoder dependency is
[FFmpegKitNext](https://github.com/arthenica/ffmpeg-kit-next), the official
continuation of FFmpegKit. It is source-only (no Maven Central binaries), so
the ARM64 native libraries and local AAR must be built and pinned as part of
the Android build; the retired `com.arthenica:ffmpeg-kit-*` packages must not
be added. The final encoder configuration will be selected when the renderer
frame transport is implemented.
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
3. Launcher playback adapter: parse GMR chunks, build a compact frame index,
   resolve the required game resources, reconstruct entity state at arbitrary
   elapsed timestamps, and provide render-ready scene state to the Launcher's
   existing Xash3D-source rendering surface.
4. Launcher exporter: request fixed-rate timestamps from the playback clock,
   render each timestamp through that same rendering surface, encode the
   resulting frames, and mux the video. Export frame rate is independent of
   the game's recorded frame rate.

These playback and export modules are Launcher-side work. They must not add
GMR-specific code to Xash3D or alter its upstream source/submodule pin.


## Xash3D renderer bridge investigation (pinned FWGS 0.21)

The launcher currently starts the separately installed engine through an explicit
component intent targeting `su.xash.engine.XashActivity`. The pinned Android
activity extends SDLActivity and loads the native `SDL2` and `xash`
libraries. Its launch contract is startup-oriented (game directory, game
library directory, argv, package name, environment); it does not expose a
runtime scene submission or off-screen render API to the calling launcher.

The pinned engine renderer interface is an internal engine/ref-dll boundary:
`ref_api.h` defines `REFAPI` / `GetRefAPI`, and the render callback table
receives engine-built view-pass data. This is not a public Java/JNI API for
submitting arbitrary entity snapshots. The Android backend obtains its JNI
activity from SDL's current activity. Merely adding a SurfaceView to the
launcher, or loading the renderer library by name, therefore does not provide
a valid way to initialize the engine, load a map/resources, populate its
client entity state, or invoke a render frame.

Consequently, the current separate-process launcher architecture cannot
directly pass `GmrPlayback.Scene` objects into the existing Xash3D renderer.
A valid bridge must first establish an engine-owned rendering session in the
same process as the caller (including SDL lifecycle, native engine state,
filesystem/game resource setup, and render-thread ownership), or use a
supported playback input that the existing engine already understands. The
pinned source currently inspected does not supply a public standalone scene
renderer entry point. No speculative JNI calls or fake renderer surface are
introduced here.

Constraints retained:
- Do not modify the pinned Xash3D source/submodule or Featureful client library.
- Do not claim that GmrPlayback currently produces pixels; it reconstructs
  data-level scenes only.
- Do not treat the external XashActivity as an embedded renderer.
- Before implementation, the next investigation is whether a GMR-to-native-demo
  adapter can faithfully synthesize the existing demo/network input from the
  captured server edict fields. This must be validated against the pinned
  protocol and GMR schema; missing clientdata, resources, transient events,
  and presentation state may make a faithful conversion impossible.


### Native demo conversion feasibility

The pinned engine's demo writer stores protocol packets (including startup
messages), sequence numbers, and command timing. Its playback parser consumes
those messages and reconstructs the normal client state before rendering.
GMR v1 instead stores server-side `entvars_t` snapshots. Although these
snapshots contain useful presentation fields (model index, origin, angles,
sequence, frame, render mode, effects, and related values), they are not
already `entity_state_t` network records and are not a complete demo stream.

A faithful GMR-to-`.dem` converter would need to synthesize at least:
- valid demo header and startup/serverdata sequence for the recorded map;
- consistent model/sound resource precache indices and resource lists;
- entity baselines and packet-entity updates in the exact negotiated protocol;
- player/clientdata and view state needed by the client;
- map transitions, time synchronization, and any required signon state.

GMR v1 does not currently capture all of those inputs. Model names are present
as entity strings, but a model index alone is not enough to guarantee that the
client precache table maps to the same resource. The format also omits
clientdata and transient client presentation events. A converter that simply
writes packet-entity updates would therefore risk incorrect models, missing
players/HUD state, or invalid signon rather than producing a trustworthy
playback.

Conclusion: native-demo conversion remains an experiment, not an implemented
bridge. Before writing a converter, the protocol mapping and missing-data
requirements must be proven with a small captured fixture and the pinned
client parser. The current GMR parser/playback remains the source of truth for
timeline and interpolated snapshots.
