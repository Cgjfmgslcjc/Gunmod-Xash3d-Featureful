# Gunmod Bot mode architecture

## Entity lifecycle by mode

- **Deathmatch:** use the legacy server-owned `gunmod_bot` CBasePlayer entity. It has its own health and inventory, does not allocate a FakeClient slot, and runs the server-owned PreThink/WalkMove/PostThink frame.
- **Co-op:** retain the FakeClient lifecycle for multiplayer participation. The Co-op policy strips Gravity Gun and Portal Gun from inventory, including restored loadouts, and rejects them during selection/pickup.
- **Single-player:** use the `monster_gunmod_bot` NPC-classified entity. It is based on CBasePlayer only to retain an independent weapon/ammo inventory and health; it reports `IsPlayer() == false`, retains player-aligned classification for NPC relationships, and never enters ClientConnect/ClientPutInServer.

The three modes must not share entity lifecycle or target-selection policy. Only low-level utilities and movement primitives may be reused. Native compilation and source audits do not replace in-game validation of spawning, damage, death/respawn, weapon policy, or map transitions.

# Gunmod Bot Mode Architecture

The three game modes have separate behavior and lifecycle modules. Shared code is
limited to generic AI scheduling, low-level movement/navigation primitives,
common weapon execution, entity tracking, and mode dispatch.

## Mode ownership

- **Deathmatch** (bot_ai_mode_dm.cpp): hostile-player selection and DM combat
  policy. DM is the multiplayer foundation and takes precedence over stale Co-op
  flags. DM Bots use the normal FakeClient lifecycle.
- **Co-op** (bot_ai_mode_coop.cpp, coop.cpp): hostile NPC selection weighted
  by nearby human pressure, Co-op-only utility-weapon restrictions, teammate
  support, shared pickups, and Co-op transition behavior. Co-op Bots retain the
  normal FakeClient lifecycle.
- **Single-player** (bot_ai_mode_singleplayer.cpp): hostile NPC selection,
  local-player discovery, companion entity creation, server-side movement and
  death/respawn handling. Single-player companions are independent
  non-networked CBasePlayer server entities (gunmod_bot), not FakeClients.

## Inventory and health ownership

Single-player companions own their own CBasePlayer edict, health, weapons,
ammo and item state. They are not inserted into the human client's inventory,
and they do not consume an engine client slot. Co-op shared-pickup callbacks
require active Co-op mode and cannot run in single-player. Persistent Bot
loadout snapshots are Co-op-only; single-player companions never restore them.

## Shared core

bot_ai.cpp owns the generic Bot registry, scheduling, common combat execution,
shared navigation primitives, and dispatch into the active mode. It keeps the
FakeClient path for DM/Co-op and delegates single-player entity creation,
movement and native death handling to bot_ai_mode_singleplayer.cpp.

New mode-specific rules must be implemented in their owning module. Do not add
Co-op policy to DM or Single-player modules, or Single-player lifecycle behavior
to the shared core.

## Required invariants

1. If deathmatch != 0, DM is active even when coop remains set.
2. Co-op is active only when the explicit Co-op flag and Co-op game rules agree.
3. Co-op Bots cannot use the Gravity Gun or Portal Gun.
4. Single-player companions do not require maxplayers 2 or any extra client slot.
5. Single-player health, inventory and ammo are independent from the human player.
6. Only Co-op Bots capture or restore persistent shared-mode loadout snapshots.
