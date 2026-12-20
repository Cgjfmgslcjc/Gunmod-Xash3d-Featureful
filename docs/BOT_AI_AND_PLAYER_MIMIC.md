# Server-side Bot AI and Player Behavior Mimic

## Scope

Implement a native Gunmod bot system inspired by ZBot's behavior, not by transplanting ZBot source. All bot creation, movement, perception, decision-making, combat, and behavior imitation must remain server-authoritative. Do not add bot code, bot metadata, prediction, HUD code, or input handlers to the client game library. Do not modify the pinned Featureful SDK sources persistently.

The first target is Xash3D FWGS 0.21 on Android arm64-v8a. Keep the implementation portable across the other existing Android ABI targets.

## Architecture

- BotManager: create/remove bots, maintain quota, difficulty, team and lifecycle.
- BotPlayer: bot state, identity, health/damage tracking and command generation.
- BotAI: state machine and high-level decisions.
- BotPerception: enemy visibility, sound/event awareness and threat selection.
- BotNavigation: waypoint graph, route selection, jump/crouch/ladder annotations.
- BotCombat: weapon selection, aim, fire, reload, retreat and positioning.
- PlayerBehaviorRecorder: observe server-visible player movement and action state.
- PlayerBehaviorLibrary: retain bounded, normalized action patterns for the current map/session.
- PlayerBehaviorMimic: choose, adapt, execute and safely abort a learned pattern.

Keep the normal combat/navigation AI as the fallback controller at all times.

## Behavior learning

Observe only server-visible state: origin, velocity, view direction where available, movement buttons, grounded/falling state, duck state, weapon/fire state, health and damage events. Do not require client changes or capture video.

Convert observations into compact action patterns rather than replaying world-space coordinates or blindly copying raw input for a fixed duration. A pattern should include:
- start conditions and movement context;
- normalized movement/action phases and timing;
- expected displacement, speed and landing state;
- required environmental affordances (ground, ledge, wall, ladder, clearance);
- success/failure conditions and confidence.

Discard incomplete, noisy or unsafe samples. Prefer patterns repeated successfully by a player. Keep samples map-local and session-bounded initially; do not persist player identity or long-term personal behavior profiles.

## KZ and movement imitation

Prioritize recognizable movement techniques:
- bunny hop and chained jumps;
- air-strafing and directional air control;
- long-jump preparation, takeoff and landing;
- crouch-jump and edge jumps;
- wall/ladder movement where supported by the map and engine.

A pattern is eligible only when the BotNavigation/environment checks confirm that the required geometry and clearance exist. Recompute movement targets against the current bot position and local geometry; never replay the source player's absolute coordinates. If the bot cannot reproduce the required speed, timing, clearance or landing conditions, abandon the attempt and return control to BotAI.

## Opportunistic mimic policy

Mimicry is an occasional behavior, not the default controller:
- use a configurable low baseline chance;
- increase confidence for patterns observed succeeding repeatedly;
- select only patterns compatible with current movement state, health, threat level and terrain;
- do not imitate while under immediate combat pressure, trapped, or on an invalid route;
- assign each bot a bounded mimic tendency so bots do not all behave identically;
- add cooldowns and failure backoff to prevent repeated attempts at the same obstacle.

Combat survival and navigation goals always outrank mimicry.

## Mandatory health/death safety gate

Interpret the 40 HP rule as the bot's own health loss while it is performing a mimic attempt.

At mimic start, reset an attempt-local cumulative damage counter. Increment it from actual server damage events received by that bot during the attempt; do not rely only on start-health minus current-health, because healing could otherwise hide damage already taken.

Immediately abort the mimic attempt when cumulative damage is **greater than 40 HP** (strictly greater, not greater-than-or-equal), or immediately on death. Abort also on invalid movement state, failed landing, stuck detection, or a newly urgent combat threat.

On abort:
1. stop issuing mimic actions immediately;
2. clear the active pattern execution state;
3. preserve normal bot/player health, inventory and movement state (do not heal or reset anything);
4. hand control back to the normal BotAI recovery/escape logic;
5. apply a cooldown to the failed pattern.

The damage counter is scoped to one mimic attempt and is reset only when a new attempt begins.

## Initial controls

Expose server console commands/CVars, with exact names finalized during implementation:
- add/remove bot, including remove-all;
- desired bot quota and difficulty;
- pause/resume bot AI;
- enable/disable behavior mimicry;
- mimic chance, cooldown and maximum concurrent mimic attempts;
- optional debug output for recorder decisions, selected pattern and abort reason.

## Implementation gates

1. Audit the pinned engine/Featureful FakeClient and user-command interfaces before selecting the bot creation path.
2. Prove server-side bot creation and clean removal without client modifications.
3. Implement basic movement and waypoint navigation.
4. Implement perception and combat using existing Gunmod/Featureful server weapon rules.
5. Add behavior recording and normalized pattern storage.
6. Add KZ pattern selection/execution and the mandatory damage/death abort gate.
7. Add debug instrumentation and ARM64 native build checks.
8. Mark gameplay complete only after runtime multiplayer tests; a successful compile alone is not runtime validation.

## Non-goals

- Do not hard-port ZBot or depend on ReGameDLL_CS.
- Do not change the stock client to support bots.
- Do not make bots replay arbitrary player input or coordinates without environment checks.
- Do not let imitation override combat survival or the 40 HP/death safety gate.


## Navigation without map files: autonomous terrain exploration

Waypoint/navigation files are optional accelerators, never a hard requirement. If a map has no navigation file, bots must switch to a server-side local exploration mode and still be able to move, find routes and fight.

### Local terrain sensing

Before committing to a movement direction, build a short-range traversability assessment from server-side traces and hull checks:
- multiple horizontal directions and heights to detect walls, low ceilings, overhangs and narrow passages;
- player-sized hull sweeps, not point traces alone, to verify clearance;
- downward floor probes at the current position and candidate landing/step positions;
- floor normal and height-difference checks to classify flat ground, stairs and slopes;
- drop/fall-risk estimates based on floor distance and the bot's current health/state;
- checks for doors, ladders, water, breakable obstacles and moving entities where detectable.

Use the actual player hull and movement limits. Never assume a route is traversable merely because a ray is clear.

### Local navigation graph

Build a lightweight, temporary graph from safe local samples:
- nodes represent verified standable positions or safe movement states;
- edges represent tested walk, step, crouch, jump or ladder transitions;
- store clearance, floor normal, height delta, estimated traversal cost and failure count;
- invalidate edges when doors/entities/geometry change or repeated movement tests fail;
- bound memory and graph size, and expire stale observations.

Explore incrementally: evaluate a small set of candidate directions, prefer safe reachable space, and expand the graph only as the bot moves. Use deterministic tie-breaking with per-bot variation to avoid all bots following identical paths.

### Wall and stuck avoidance

Do not repeatedly push into an obstruction. Detect low progress by comparing intended movement with actual displacement over a time window. When stuck:
1. stop the current route edge;
2. try a small set of locally sensed alternatives (back up, sidestep, crouch, step/jump only if clearance and landing are verified);
3. mark the failed edge with a temporary penalty;
4. replan from the last safe position;
5. if no safe move exists, wait briefly or choose another exploration target rather than oscillating.

Use hysteresis and cooldowns so the bot does not flip direction every update. Avoid wall-hugging caused by a single trace: combine hull clearance, floor continuity and progress feedback.

### Exploration policy

Select goals from reachable unexplored regions, visible landmarks, safe corridors and valid player spawn areas. Penalize dead ends, dangerous drops, repeated failed edges and areas already explored recently. Prefer routes with verified floor support and adequate width. Exploration must yield immediately to combat, retreat, damage recovery and player-behavior mimic safety rules.

### Learning and reuse

During the current map session, cache verified local geometry and successful transitions. Optionally serialize a map-specific navigation cache only after validation, using a versioned format and safe file handling. A generated cache must never be treated as trusted: revalidate important edges at runtime. If cache loading fails or is stale, fall back to fresh local exploration.

### Relationship to KZ mimicry

The terrain system is also the safety gate for mimicked movement. A learned KZ pattern can only be attempted when local sensing verifies its required run-up, takeoff clearance, landing surface and recovery space. If any check fails, the bot skips that pattern and continues normal navigation. During execution, continuously recheck the next movement phase and abort on unexpected geometry, stuck detection, death, or cumulative damage greater than 40 HP in that mimic attempt.

### Performance constraints

Throttle sensing and graph expansion across bot think intervals; do not issue a large fan-out of traces for every bot every server frame. Stagger bot updates, reuse recent local samples, cap traces per think, and expose debug counters for trace budget, graph size, invalidated edges and stuck recoveries. Keep all of this in the server extension layer; do not alter the stock client.
