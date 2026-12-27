#!/usr/bin/env python3
"""Inject the server-side Co-op transition barrier while keeping transition brushes invisible and interactive."""
from __future__ import annotations
import argparse
from pathlib import Path

DECL = """#ifdef GUNMOD_EXTENSION_BUILD
void GunmodCoop_BeginTransitionObserver(CBasePlayer* player);
bool GunmodCoop_IsTransitionObserver(CBasePlayer* player);
void GunmodCoop_KeepTransitionObserverOrigins();
void GunmodCoop_CaptureTransitionPositions(const char* landmarkName);
void GunmodCoop_CapturePlayerLoadouts();
bool GunmodCoop_IsHumanClient(CBasePlayer* player);
void GunmodCoop_StartTransitionVote(const char* mapName);
bool GunmodCoop_TransitionVoteActive();
bool GunmodCoop_TransitionVotePassed();
bool GunmodCoop_TransitionVoteExpired();
void GunmodCoop_CancelTransitionVote();
void GunmodCoop_CompleteTransitionVote();
bool GunmodCoop_GetForcedNextMap(char* output, int outputSize);
bool GunmodCoop_TransitionVoteEnabled();
namespace GunmodBot { void GunmodBot_CaptureCoopLoadouts(); bool GunmodBot_IsBotEntity(edict_t* entity); }
#endif
"""
PENDING = """#ifdef GUNMOD_EXTENSION_BUILD
static edict_t* g_pGunmodCoopPendingChangeLevel = NULL;
static int g_iGunmodCoopPendingChangeLevelSerial = 0;
#endif
"""
METHODS = """\tvoid ChangeLevelNow( CBaseEntity *pActivator );
#ifdef GUNMOD_EXTENSION_BUILD
\tbool BeginCoopBarrier( CBaseEntity *pActivator );
\tvoid EXPORT CoopBarrierThink( void );
\tvoid EXPORT CoopTriggerWatchThink( void );
#endif
"""
TRANSITION_RENDER = """\tpev->model = 0;
\tpev->modelindex = 0;"""
CHANGELEVEL_RENDER = """\tInitTrigger();
#ifdef GUNMOD_EXTENSION_BUILD
\t// Keep the changelevel brush visible in Co-op. BSP solids must retain
\t// MOVETYPE_PUSH or the engine rejects the entity during map loading.
\tif( g_pGameRules && (g_pGameRules->IsCoOp() && !g_pGameRules->IsDeathmatch()) )
\t{
\t\t// InitTrigger normally marks brush triggers EF_NODRAW.
\t\t// Clear it explicitly or the marker remains invisible on maps
\t\t// where showtriggers is disabled.
\t\tpev->effects &= ~EF_NODRAW;
\t\tpev->rendermode = kRenderTransTexture;
\t\tpev->renderamt = 128;
\t\tpev->rendercolor.x = 255;
\t\tpev->rendercolor.y = 255;
\t\tpev->rendercolor.z = 255;
\t}
#endif
#ifdef GUNMOD_EXTENSION_BUILD
\tif( g_pGameRules && (g_pGameRules->IsCoOp() && !g_pGameRules->IsDeathmatch()) )
\t{
\t\t// Featureful marks a changelevel that points back to the previous map
\t\t// as SOLID_BSP to suppress it. In Co-op this also prevents Touch from
\t\t// being registered, breaking valid exits on maps with return routes.
\t\t// Keep the brush as a trigger so the Co-op barrier can handle it.
\t\tpev->solid = SOLID_TRIGGER;
\t\tpev->movetype = MOVETYPE_NONE;
\t\t// In Co-op every changelevel brush must remain touch-activatable.
\t\t// Some maps mark exits USEONLY but provide no usable target/button path.
\t\tSetTouch( &CChangeLevel::TouchChangeLevel );
\t\t// Supplement engine touch callbacks with an exact BSP-hull overlap check.
\t\tSetThink( &CChangeLevel::CoopTriggerWatchThink );
\t\tpev->nextthink = gpGlobals->time + 0.1f;
\t}
\telse
#endif
\t{
\t\tif (solid == SOLID_BSP)
\t\t{
\t\t\tpev->solid = solid;
\t\t\tpev->movetype = MOVETYPE_PUSH;
\t\t}
\t\tif( !( pev->spawnflags & SF_CHANGELEVEL_USEONLY ) && pev->solid != SOLID_BSP )
\t\t\tSetTouch( &CChangeLevel::TouchChangeLevel );
\t}"""
BARRIER = r'''
#ifdef GUNMOD_EXTENSION_BUILD
void CChangeLevel::CoopTriggerWatchThink( void )
{
	if( !g_pGameRules || (!(g_pGameRules->IsCoOp() && !g_pGameRules->IsDeathmatch()) || g_pGameRules->IsDeathmatch()) )
	{
		SetThink( NULL );
		return;
	}

	// Engine touch callbacks can be missed on some brush/linking paths.
	// Trace the player's standard human hull against this exact BSP model,
	// rather than treating the trigger's axis-aligned bounds as a hit.
	for( int i = 1; i <= gpGlobals->maxClients; ++i )
	{
		CBasePlayer *pPlayer = static_cast<CBasePlayer*>( UTIL_PlayerByIndex( i ) );
		if( !pPlayer || !pPlayer->IsAlive() ||
			!GunmodCoop_IsHumanClient( pPlayer ) ||
			pPlayer->pev->solid == SOLID_NOT )
			continue;

		TraceResult trace;
		UTIL_TraceModel( pPlayer->pev->origin, pPlayer->pev->origin,
			1, edict(), &trace ); // 1 = standard human hull
		if( trace.fStartSolid && BeginCoopBarrier( pPlayer ) )
		{
			GunmodCoop_BeginTransitionObserver( pPlayer );
			return; // BeginCoopBarrier replaces this Think with CoopBarrierThink.
		}
	}

	pev->nextthink = gpGlobals->time + 0.1f;
}

bool CChangeLevel::BeginCoopBarrier( CBaseEntity *pActivator )
{
	if( !g_pGameRules || (!(g_pGameRules->IsCoOp() && !g_pGameRules->IsDeathmatch()) || g_pGameRules->IsDeathmatch()) )
		return false;
	if( m_bGunmodCoopBarrierCommitted )
		return true;

	if( !FNullEnt( g_pGunmodCoopPendingChangeLevel ) &&
		( g_pGunmodCoopPendingChangeLevel != edict() ||
		  g_iGunmodCoopPendingChangeLevelSerial != edict()->serialnumber ) )
		return false;

	if( FNullEnt( g_pGunmodCoopPendingChangeLevel ) ||
		g_iGunmodCoopPendingChangeLevelSerial != edict()->serialnumber )
	{
		// Snapshot each Cbot inventory before the map transition disconnects FakeClients.
		GunmodBot::GunmodBot_CaptureCoopLoadouts();
		g_pGunmodCoopPendingChangeLevel = edict();
		g_iGunmodCoopPendingChangeLevelSerial = edict()->serialnumber;
		m_bGunmodCoopBarrierCommitted = false;
		m_bGunmodCoopVoteStarted = false;
		m_flGunmodCoopNextUpdate = 0.0f;
		m_hActivator = pActivator;
		SetThink( &CChangeLevel::CoopBarrierThink );
		pev->nextthink = gpGlobals->time + 0.1f;
	}
	return true;
}

void CChangeLevel::CoopBarrierThink( void )
{
	if( !g_pGameRules || (!(g_pGameRules->IsCoOp() && !g_pGameRules->IsDeathmatch()) || g_pGameRules->IsDeathmatch()) ||
		g_pGunmodCoopPendingChangeLevel != edict() ||
		g_iGunmodCoopPendingChangeLevelSerial != edict()->serialnumber )
	{
		SetThink( NULL );
		return;
	}

	GunmodCoop_KeepTransitionObserverOrigins();

	int totalPlayers = 0;
	int readyPlayers = 0;
	for( int i = 1; i <= gpGlobals->maxClients; ++i )
	{
		CBasePlayer *pPlayer = static_cast<CBasePlayer*>( UTIL_PlayerByIndex( i ) );
		if( !pPlayer || !GunmodCoop_IsHumanClient( pPlayer ) )
			continue;
		++totalPlayers;
		if( pPlayer->pev->deadflag != DEAD_NO || !pPlayer->IsAlive() )
		{
			++readyPlayers;
			continue;
		}
		if( GunmodCoop_IsTransitionObserver( pPlayer ) )
		{
			++readyPlayers;
			continue;
		}
	}

	GunmodCoop_KeepTransitionObserverOrigins();

	if( gpGlobals->time >= m_flGunmodCoopNextUpdate )
	{
		for( int i = 1; i <= gpGlobals->maxClients; ++i )
		{
			CBasePlayer *pPlayer = static_cast<CBasePlayer*>( UTIL_PlayerByIndex( i ) );
			if( pPlayer && GunmodCoop_IsTransitionObserver( pPlayer ) )
			{
				ClientPrint( pPlayer->pev, HUD_PRINTCENTER,
					UTIL_VarArgs( "等待其他队员抵达... (%d/%d)\n攻击：下一位队员  副攻击：上一位队员",
						readyPlayers, totalPlayers ) );
			}
		}
		m_flGunmodCoopNextUpdate = gpGlobals->time + 0.5f;
	}

	// Only three fifths of connected human players must actually touch this
	// changelevel trigger (or already be in its transition observer state).
	// FakeClients are excluded by GunmodCoop_IsHumanClient above.
	const int requiredPlayers = (totalPlayers * 3 + 4) / 5;
	if( totalPlayers > 0 && readyPlayers >= requiredPlayers )
	{
		// Voting is opt-in. The default path preserves immediate 3/5 transitions.
		if( GunmodCoop_TransitionVoteEnabled() )
		{
			if( !m_bGunmodCoopVoteStarted )
			{
				GunmodCoop_StartTransitionVote( m_szMapName );
				m_bGunmodCoopVoteStarted = true;
				pev->nextthink = gpGlobals->time + 0.1f;
				return;
			}
			if( GunmodCoop_TransitionVoteActive() && !GunmodCoop_TransitionVotePassed() )
			{
				if( GunmodCoop_TransitionVoteExpired() )
				{
					GunmodCoop_CancelTransitionVote();
					m_bGunmodCoopVoteStarted = false;
					g_pGunmodCoopPendingChangeLevel = NULL;
					g_iGunmodCoopPendingChangeLevelSerial = 0;
					m_hActivator = NULL;
					SetThink( NULL );
					pev->nextthink = 0.0f;
					return;
				}
				pev->nextthink = gpGlobals->time + 0.1f;
				return;
			}
		}
		char forcedMap[32] = {};
		const bool forcedByAdmin = GunmodCoop_GetForcedNextMap( forcedMap, sizeof(forcedMap) );
		if( forcedByAdmin )
			strncpy( m_szMapName, forcedMap, sizeof(m_szMapName) - 1 );
		GunmodBot::GunmodBot_CaptureCoopLoadouts();
		GunmodCoop_CapturePlayerLoadouts();
		GunmodCoop_CompleteTransitionVote();
		m_bGunmodCoopBarrierCommitted = true;
		SetThink( NULL );
		CBaseEntity *pActivator = m_hActivator;
		if( !pActivator || !pActivator->IsPlayer() )
		{
			for( int i = 1; i <= gpGlobals->maxClients && !pActivator; ++i )
				pActivator = UTIL_PlayerByIndex( i );
		}
		GunmodCoop_CaptureTransitionPositions( m_szLandmarkName );
		ChangeLevelNow( pActivator );
		return;
	}

	pev->nextthink = gpGlobals->time + 0.1f;
}
#endif
'''

def once(src: str, old: str, new: str, label: str) -> str:
    if new in src:
        return src
    if src.count(old) != 1:
        raise SystemExit("Could not uniquely locate " + label)
    return src.replace(old, new, 1)

def transform(src: str) -> str:
    if "GunmodCoop_BeginTransitionObserver" not in src:
        src = once(src, '#include "gamerules.h"',
                   '#include "gamerules.h"\n' + DECL.rstrip(), "triggers includes")
    if "g_pGunmodCoopPendingChangeLevel" not in src:
        src = once(src, "#define SF_CHANGELEVEL_USEONLY\t\t0x0002",
                   PENDING.rstrip() + "\n\n#define SF_CHANGELEVEL_USEONLY\t\t0x0002", "changelevel globals")

    a = src.find("class CChangeLevel : public CBaseTrigger")
    z = src.find("\n};", a)
    if a < 0 or z < 0:
        raise SystemExit("Could not locate CChangeLevel class")
    cls = src[a:z + 3]
    if "BeginCoopBarrier" not in cls:
        cls = once(cls, "\tvoid ChangeLevelNow( CBaseEntity *pActivator );",
                   METHODS.rstrip(), "CChangeLevel methods")
    if "m_bGunmodCoopBarrierCommitted" not in cls:
        cls = once(cls, "\tfloat m_changeTargetDelay;",
                   "\tfloat m_changeTargetDelay;\n#ifdef GUNMOD_EXTENSION_BUILD\n\tbool m_bGunmodCoopBarrierCommitted;\n\tbool m_bGunmodCoopVoteStarted;\n\tfloat m_flGunmodCoopNextUpdate;\n#endif",
                   "CChangeLevel fields")
    src = src[:a] + cls + src[z + 3:]

    a = src.find("void CTriggerVolume::Spawn()")
    z = src.find("\n}", a)
    if a < 0 or z < 0:
        raise SystemExit("Could not locate trigger_transition Spawn")
    fn = src[a:z + 2]
    if "kRenderFxGlowShell" not in fn:
        fn = once(fn, "\tpev->model = 0;\n\tpev->modelindex = 0;",
                  TRANSITION_RENDER, "trigger_transition model hiding")
        src = src[:a] + fn + src[z + 2:]

    spawn = "void CChangeLevel::Spawn()\n{"
    spawn_new = spawn + """
#ifdef GUNMOD_EXTENSION_BUILD
\tm_bGunmodCoopBarrierCommitted = false;
\tm_bGunmodCoopVoteStarted = false;
\tm_flGunmodCoopNextUpdate = 0.0f;
\tif (FNullEnt(g_pGunmodCoopPendingChangeLevel) ||
\t\tg_iGunmodCoopPendingChangeLevelSerial != g_pGunmodCoopPendingChangeLevel->serialnumber)
\t{
\t\tg_pGunmodCoopPendingChangeLevel = NULL;
\t\tg_iGunmodCoopPendingChangeLevelSerial = 0;
\t}
#endif"""
    src = once(src, spawn, spawn_new, "CChangeLevel::Spawn")
    src = once(src, "\tInitTrigger();\n\tif (solid == SOLID_BSP)",
               CHANGELEVEL_RENDER, "trigger_changelevel render setup")

    use = """void CChangeLevel::UseChangeLevel( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value )
{
\tChangeLevelNow( pActivator );
}"""
    use_new = """void CChangeLevel::UseChangeLevel( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value )
{
#ifdef GUNMOD_EXTENSION_BUILD
	// This extra guard is for server-owned single-player companions only.
	// Multiplayer keeps the original changelevel activation behavior below.
	if( g_pGameRules && !g_pGameRules->IsMultiplayer() &&
		pActivator && pActivator->IsPlayer() &&
		GunmodBot::GunmodBot_IsBotEntity( pActivator->edict() ) )
		return;
\tif( g_pGameRules && (g_pGameRules->IsCoOp() && !g_pGameRules->IsDeathmatch()) )
\t{
\t\t// FakeClient Cbots may touch/use map transition entities, but must
\t\t// never initiate a level transition. A human must activate the exit.
\t\tif( pActivator && pActivator->IsPlayer() &&
\t\t\t!GunmodCoop_IsHumanClient( static_cast<CBasePlayer*>(pActivator) ) )
\t\t\treturn;
\t\tCBaseEntity *pBarrierActivator = pActivator;
\t\tif( !pBarrierActivator || !pBarrierActivator->IsPlayer() || !pBarrierActivator->IsAlive() )
\t\t{
\t\t\tpBarrierActivator = NULL;
\t\t\tfor( int i = 1; i <= gpGlobals->maxClients && !pBarrierActivator; ++i )
\t\t\t{
\t\t\t\tCBasePlayer *pCandidate = static_cast<CBasePlayer*>( UTIL_PlayerByIndex( i ) );
\t\t\t\tif( pCandidate && pCandidate->IsAlive() &&
\t\t\t\t\tGunmodCoop_IsHumanClient( pCandidate ) )
\t\t\t\t\tpBarrierActivator = pCandidate;
\t\t\t}
\t\t}
\t\tif( pBarrierActivator && BeginCoopBarrier( pBarrierActivator ) )
\t\t\tGunmodCoop_BeginTransitionObserver( static_cast<CBasePlayer*>(pBarrierActivator) );
\t\treturn;
\t}
\tif( g_pGameRules && !g_pGameRules->IsMultiplayer() )
\t\tGunmodBot::GunmodBot_CaptureCoopLoadouts();
#endif
\tChangeLevelNow( pActivator );
}"""
    src = once(src, use, use_new, "CChangeLevel::UseChangeLevel")

    touch = """void CChangeLevel::TouchChangeLevel( CBaseEntity *pOther )
{
\tif( !pOther->IsPlayer() )
\t\treturn;

\tChangeLevelNow( pOther );
}"""
    touch_new = """void CChangeLevel::TouchChangeLevel( CBaseEntity *pOther )
{
\tif( !pOther->IsPlayer() )
\t\treturn;
#ifdef GUNMOD_EXTENSION_BUILD
\t// Single-player companions must not activate exits themselves.
\t// Leave the original multiplayer touch behavior untouched.
\tif( g_pGameRules && !g_pGameRules->IsMultiplayer() &&
\t\tGunmodBot::GunmodBot_IsBotEntity( pOther->edict() ) )
\t\treturn;
\tif( g_pGameRules && (g_pGameRules->IsCoOp() && !g_pGameRules->IsDeathmatch()) )
\t{
\t\t// Cbots are FakeClients. Ignore their trigger touches completely;
\t\t// only a real client reaching the checkpoint may start the barrier.
\t\tif( !GunmodCoop_IsHumanClient( static_cast<CBasePlayer*>(pOther) ) )
\t\t\treturn;
\t\t// Count the actual changelevel trigger touch as readiness. Do not
\t\t// depend on a separate trigger_transition landmark volume, which may
\t\t// not overlap the map's changelevel trigger.
\t\tif( BeginCoopBarrier( pOther ) )
\t\t\tGunmodCoop_BeginTransitionObserver( static_cast<CBasePlayer*>(pOther) );
\t\treturn;
\t}
\tif( g_pGameRules && !g_pGameRules->IsMultiplayer() )
\t\tGunmodBot::GunmodBot_CaptureCoopLoadouts();
#endif
\tChangeLevelNow( pOther );
}"""
    src = once(src, touch, touch_new, "CChangeLevel::TouchChangeLevel")

    if "void CChangeLevel::CoopBarrierThink" not in src:
        anchor = "void CChangeLevel::ChangeLevelNow( CBaseEntity *pActivator )"
        if src.count(anchor) != 1:
            raise SystemExit("Could not locate CChangeLevel::ChangeLevelNow")
        src = src.replace(anchor, BARRIER + "\n" + anchor, 1)
    return src

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("triggers_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original = args.triggers_cpp.read_text(encoding="utf-8-sig")
    updated = transform(original)
    if args.check:
        print("OK: Co-op transition barrier and visible transition markers can be applied")
    else:
        args.triggers_cpp.write_text(updated, encoding="utf-8")
        print("Applied server-side Co-op transition barrier and visible markers")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
