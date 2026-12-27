# Gunmod Bot Mode Architecture

The three game modes are separate behavior implementations. Shared code is limited
to engine-facing FakeClient lifecycle, common movement primitives, weapon execution,
generic navigation helpers, and low-level entity utilities.

## Mode ownership

- **Deathmatch** (bot_ai_mode_dm.cpp): hostile-player selection and DM combat policy.
  It is the base multiplayer mode and always takes precedence over a stale Co-op flag.
- **Co-op** (bot_ai_mode_coop.cpp, coop.cpp): NPC target selection weighted by
  nearby human pressure, teammate support, follow behavior, shared pickups, and
  Co-op transition behavior.
- **Single-player** (bot_ai_mode_singleplayer.cpp): NPC target selection for a
  solo companion, single-player summon/capacity policy, and single-player companion
  behavior. It must not depend on Co-op state.

## Shared core

bot_ai.cpp owns the FakeClient lifecycle, generic movement execution, common
weapon firing, generic navigation primitives, and dispatch into the active mode.
It must not become the home for new mode-specific policy.

## Current extraction status

Target acquisition has been moved into three separate mode modules. The existing
shared core still contains older Co-op-oriented follow, combat-situation, and
transition helpers. These are legacy code to be extracted into their owning mode
modules in subsequent changes; do not add more Co-op/Single-player branches to
the shared core while that migration is pending.

## Required invariants

1. If deathmatch != 0, DM is active even when coop remains set.
2. Co-op and single-player must never alter DM target selection or combat rules.
3. Co-op player support/follow/shared-pickup rules belong only to Co-op.
4. Single-player companions must not require a multiplayer human-slot reservation.
5. A mode-specific bug fix must be implemented in that mode's module unless it
   changes a genuinely shared engine interface.
