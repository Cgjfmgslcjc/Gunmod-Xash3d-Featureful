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


## Opportunistic behavior: cautious cliff inspection

Cliff inspection is a small, situational exploration behavior that makes bots appear curious without turning unsafe drops into mandatory traversal. It belongs to the autonomous exploration layer and must remain subordinate to combat, retreat, damage recovery and player safety.

### Trigger and approach

- Trigger only when forward terrain sensing finds a genuine ledge/drop-off, not merely a missing floor sample caused by a trace obstruction or temporary geometry.
- First verify a stable, standable observation area behind the edge using the bot's real player hull.
- Approach in short, controlled increments. Use crouch while approaching and inspecting, but stop at a configurable safety margin from the detected edge; do not require the bot to place its center or hull over unsupported space to look down.
- Once stationary at the observation point, pitch the view downward briefly and inspect the drop with downward traces and hull-aware landing probes. Avoid repeated head movement or repeated inspection loops; use a per-edge cooldown.

### Drop assessment

Estimate the complete descent, not just vertical distance:
- locate a continuous, sufficiently large landing surface and verify its clearance;
- estimate fall distance and likely impact velocity using current vertical velocity and gravity;
- account for the game's actual fall-damage rules where available, current health, maximum health and any relevant movement state;
- check for hazards, water, damaging triggers, moving platforms/entities and other landing obstructions where detectable;
- include a conservative safety margin because a trace prediction is not a guarantee of a safe landing.

Classify the result:
1. **Safe/low drop:** predicted impact is harmless or comfortably survivable, and a valid landing area is confirmed.
2. **Risky but survivable:** only descend when ordinary route planning has no safer reasonable alternative and the predicted damage leaves a conservative health reserve; do not descend merely for curiosity.
3. **Fatal/unknown:** treat lethal, obstructed, inconsistent or uncertain predictions as unsafe.

Never use a fixed height threshold as the sole safety test. If the engine's fall-damage calculation cannot be reproduced reliably, use a conservative maximum-drop policy and classify uncertain cases as unsafe.

### Descending behavior

- For a confirmed safe descent, move toward the edge slowly while crouched, maintaining the verified approach direction and checking floor support at each movement step.
- Do not issue a blind forward command once the hull loses floor support. Detect the transition to airborne from authoritative server movement state; immediately release crouch in that same control update and switch to normal air-control/landing logic.
- During the fall, continuously validate the landing surface and abort any optional behavior if the trajectory diverges from the prediction. The bot must not attempt mid-air crouch as a substitute for fall protection.
- On landing, verify grounded state and actual health/damage outcome before resuming exploration.

### Rejection and retreat

If the drop is fatal, too damaging, has no verified landing area, or cannot be assessed confidently:
- stop the approach before the safety margin;
- raise the view from the downward inspection posture;
- turn away from the ledge and walk back toward the last verified safe node;
- mark the edge as a rejected/dangerous transition with a temporary navigation cost or cooldown, so the bot does not immediately repeat the same inspection;
- resume exploration from a safe position.

### Interruptions and personality variation

- Abort inspection immediately for a nearby enemy, incoming damage, urgent objective, unstable geometry, stuck detection or loss of the verified observation position.
- Vary inspection frequency and pause duration slightly per bot, but keep the action bounded and deterministic enough to avoid jitter.
- The behavior must never override the mimicry damage gate, navigation safety checks or combat survival priority.
- Keep the entire behavior server-side; no client HUD, animation, prediction or input changes are required.

### Remembered drops and direct traversal

A bot should not need to perform the full crouch-and-look inspection every time it encounters a ledge it has already evaluated. Keep a map-session drop record that survives an individual bot's death and respawn (and can be shared by bots on the same server), keyed by map identity plus a quantized ledge/landing-region signature rather than world-space position alone.

Each record should contain:
- observed ledge and candidate landing-region signatures;
- estimated drop distance and landing surface/clearance;
- predicted and, when observed, actual fall damage;
- outcome (safe, survivable-with-caution, unsafe, unknown);
- confidence, last validation time and geometry-change indicators;
- whether the route has been traversed successfully and by which movement class (walk-off, controlled drop, jump, KZ-style approach).

Reuse is conditional, not blind trust:
- If a previous bot or the same bot in an earlier life successfully descended and landed safely, mark that transition as a high-confidence known route.
- On later encounters, skip the theatrical inspection and proceed directly to the appropriate traversal, provided a cheap current hull/floor/landing revalidation still agrees with the cached geometry.
- If the bot previously judged the drop unsafe, it should remember that decision across respawns and avoid repeating the inspection unless the geometry or relevant conditions have changed.
- If the map geometry is dynamic, the landing area is obstructed, the map identity differs, or current probes conflict with the record, invalidate or downgrade the cache and perform a fresh inspection.

### Visible-ground shortcut and KZ chaining

When the lower floor/landing region is already visible from the bot's current view or from a small set of downward/forward traces, the bot may assess the drop without crouching or performing a deliberate look-down animation. Visibility alone is not enough: the landing hull, clearance, hazards and fall trajectory still need validation.

For a known safe drop, or a newly confirmed safe drop with a clear run-up:
- allow the navigation planner to select a direct jump/drop transition instead of the slow crouch-walk descent;
- permit a KZ-style approach such as maintaining a bunny-hop/air-strafe sequence, then chaining a jump off the ledge into the lower area;
- choose takeoff point, approach speed and air-control target from current geometry and the bot's actual movement capability, not from a fixed scripted trajectory;
- only choose this faster route if the predicted landing remains within the safety envelope and the bot has adequate control/recovery space;
- otherwise use the cautious walk-off descent or retreat.

A remembered safe result never overrides the live safety gate. Recheck current health, velocity, landing surface, hazards and geometry before committing. If any check fails or the fall differs from prediction, switch to the normal recovery/landing controller. Combat, the mimicry damage-abort rule and survival always take priority.

## Bot chat and social interaction

All chat dispatch remains server-side and uses the existing FakeClient player entity. No client library changes are required.

- A human player is greeted after `ClientPutInServer` has spawned them. Each active Bot independently has a 90% chance to welcome the player, with staggered delivery to avoid a single-frame chat burst.
- A player saying hello/hi triggers the same roster-wide welcome behavior. Per-Bot cooldowns prevent join greetings and chat greetings from duplicating each other.
- The player name `Cgjfmgslcjc` is recognized by the Cbot module. On join, Bots use the dedicated owner-recognition replies instead of generic greetings; ordinary Bot instance names remain unchanged.
- Chat classification includes greetings, targeted insults, thanks, questions, farewells and praise. A named Bot mention is routed to that specific instance. Untargeted insults are ignored so Bots do not jump into arguments between human players.
- One Bot answers a normal question/thanks/praise/farewell or targeted insult; greetings are intentionally roster-wide.
- Bot-to-Bot idle chatter uses delayed two-or-more-line exchanges and a cooldown, including contextual Half-Life/gameplay jokes and harmless internet meme phrasing.

The server cvar `bot_language` selects the language policy for Bot chat:
- `bot_language 0`: Chinese-first. Chinese phrases are selected 80% of the time; English phrases remain possible at 20%.
- `bot_language 1`: English-only. Chinese phrases are never selected.

The panic-fall reaction phrase pool includes separate survival and death reactions. Chat dispatch is wired into Featureful's server-side `Host_Say`, `ClientPutInServer` and `StartFrame` hooks by the temporary build integration script.


## 已接入的 Bot 运行时模块

以下模块已由服务端 Bot 主循环实际调用：

- **悬崖行为**：结合移动方向的前方地面探测、落点 hull 检查、落点附近活体检查和坠落记忆，执行撤退、蹲伏观察、缓降或跳下决策。
- **坠落记忆**：每张地图维护有限容量的记忆；记录 Bot 离开边缘后的落点、方向、预测伤害和实际结果。地图切换时清空，Bot 重生不会清空。记忆只作为建议，实时碰撞与危险检查优先。
- **惊慌坠落**：仅在 Bot 被判定误判坠落路线且正在下落时按概率触发视角旋转和空中修正；落地或坠落死亡时生成反应台词。
- **分类聊天台词**：敌人出现、受伤、低生命、击杀、死亡和空闲事件调用分类台词选择器。默认中文；`gm_bot_chat_language 1` 切换英文。惊慌反应由 `gm_bot_panic_fall` 控制，触发概率由 `gm_bot_panic_chance` 控制（0–1）。

以上为服务端代码接入状态，仍需通过实际地图和多人服务器测试。
