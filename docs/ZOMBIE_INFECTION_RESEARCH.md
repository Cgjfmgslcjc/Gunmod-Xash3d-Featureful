# Gunmod Multiplayer Zombie Infection Research

## Scope

This document covers only Gunmod's multiplayer player-infection mode. It is not a single-player Zombie Edition port and does not add NPC zombie gameplay.

The mode is enabled with the server console command:

```
zombie 1
zombie 0
```

## Reference implementations reviewed

### Half-Life: Zombie Mod X

Reference: https://forums.alliedmods.net/showthread.php?p=2652081

Relevant rules:
- A round starts with one randomly infected player.
- Zombies infect humans; humans win by eliminating the zombies.
- Zombies win when the opposing team has been infected.
- The implementation exposes separate human/zombie health, armor, gravity and speed settings.
- It is a server-side GoldSrc modification, so its round lifecycle and damage hooks are useful references.

### HL Zombie Escape

Reference: https://github.com/rtxa/HL-Zombie-Escape

Relevant ideas:
- Random initial zombie selection.
- A short pre-infection freeze period.
- A configurable delay before zombies are released.
- A minimum-player check and explicit round/restart timing.

Only its round-start timing ideas are relevant; Gunmod is not adopting the escape-map objective loop.

### Zombie Plague

Reference: https://forums.alliedmods.net/showthread.php?t=218989

Relevant ideas:
- Infection is a distinct player state, not just a model change.
- Infection is initiated through a central infection operation.
- Team assignment and HUD notification are updated together.
- Multi-infection selection must avoid choosing dead players or selecting the same player twice.

## Gunmod implementation direction

Implement this as a dedicated multiplayer GameRules mode in the server game DLL. Do not copy AMX Mod X APIs or rely on AMXX at runtime.

The first playable milestone should include:
1. `zombie 1` selects the infection mode and restarts the current map safely.
2. `zombie 0` disables the mode.
3. At round start, select one living player randomly as the first zombie; all other living players are humans.
4. Zombie melee damage infects a human through one central player-conversion function.
5. Humans win when no living zombies remain; zombies win when no living humans remain.
6. Round reset restores players to human state and selects a new initial zombie.

Keep the implementation separate from COOP and CTF state, collision, HUD, and round logic.

## Mutually exclusive multiplayer modes

The server must enforce this invariant:

- COOP active: CTF = 0, ZOMBIE = 0.
- CTF active: COOP = 0, ZOMBIE = 0.
- ZOMBIE active: COOP = 0, CTF = 0.

Enforce the invariant in the server-side mode-selection path as well as command handlers, so stale cvars or map-transition restoration cannot reactivate a second mode.

Turning a mode off must not automatically turn another mode on.

## Important integration findings

- Gunmod already has a dedicated CTF GameRules class in `port/gunmod/ctf_mode.cpp`.
- CTF selection is inserted into Featureful's `InstallGameRules` through `scripts/apply-featureful-ctf-rules.py`.
- `coop` is Featureful's native cvar; `ctf` is currently a Gunmod server command. The new implementation must account for this difference rather than treating all three selectors as ordinary cvars.
- Existing CTF map-transition restoration can restore prior COOP values. The shared mode invariant must run after transition restoration and before GameRules selection.
- The current main baseline inspected for this work is `533dcc4c3d01b5ca10ae7afae8827678cca28b7e`.

## Status

Research and architecture inspection only. This document does not claim that the zombie command, GameRules, infection conversion, or round lifecycle have been implemented or tested.
