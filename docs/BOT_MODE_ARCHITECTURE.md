# Gunmod Bot mode architecture

The three game modes have separate behavior and entity lifecycles. Shared code is
limited to generic AI scheduling, low-level movement/navigation primitives,
common weapon execution, entity tracking, and mode dispatch.

## Mode ownership

- **Deathmatch** (`bot_ai_mode_dm.cpp`): hostile-player selection and DM combat
  policy. DM is the multiplayer foundation and takes precedence over stale Co-op
  flags. Bots use the legacy server-owned `gunmod_bot` CBasePlayer entity,
  outside the client-slot range. The server-owned frame uses PreThink,
  WalkMove and PostThink rather than FakeClient networking.
- **Co-op** (`bot_ai_mode_coop.cpp`, `coop.cpp`): hostile NPC selection weighted
  by nearby human pressure, Co-op-only utility-weapon restrictions, teammate
  support, shared pickups, and Co-op transition behavior. Bots retain the
  FakeClient lifecycle for multiplayer participation.
- **Single-player** (`bot_ai_mode_singleplayer.cpp`): hostile NPC selection,
  local-player discovery, companion entity creation, server-side movement and
  death/respawn handling. Companions use the `monster_gunmod_bot`
  NPC-classified entity. It derives from CBasePlayer only to retain an
  independent weapon/ammo inventory and health; it reports `IsPlayer() == false`
  and keeps player-aligned classification for NPC relationships. It never
  enters ClientConnect/ClientPutInServer.

## Inventory and health ownership

Single-player companions own their own entity health, weapons, ammo and item
state. They are not inserted into the human client's inventory and do not
consume an engine client slot. Co-op shared-pickup callbacks require active
Co-op mode and cannot run in single-player. Persistent Bot loadout snapshots
are Co-op-only; snapshots filter forbidden utility weapons before restore.

## Shared core

`bot_ai.cpp` owns the generic Bot registry, scheduling, common combat execution,
shared navigation primitives, and dispatch into the active mode. Entity
creation, target selection, death handling and movement lifecycle are delegated
to the corresponding mode module where they differ.

New mode-specific rules must be implemented in their owning module. Do not add
Co-op policy to DM or Single-player modules, or Single-player lifecycle behavior
to the shared core.

## Required invariants

1. If `deathmatch != 0`, DM is active even when `coop` remains set.
2. Co-op is active only when the explicit Co-op flag and Co-op game rules agree.
3. Co-op Bots cannot possess or equip the Gravity Gun or Portal Gun, including
   after loadout restoration or world pickup.
4. DM Bots use server-owned entities and do not allocate FakeClient slots.
5. Single-player companions use an NPC-classified edict and do not require
   additional maxplayers/client slots.
6. Single-player health, inventory and ammo are independent from the human player.
7. Only Co-op Bots capture or restore persistent Co-op loadout snapshots.

Native compilation and source audits do not replace in-game validation of
spawning, damage, death/respawn, weapon policy, or map transitions.
