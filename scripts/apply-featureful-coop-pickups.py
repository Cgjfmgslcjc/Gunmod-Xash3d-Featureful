#!/usr/bin/env python3
"""Apply temporary Featureful hooks for Gunmod Co-op pickup sharing."""
from __future__ import annotations
import sys
from pathlib import Path

if len(sys.argv) not in (2, 3) or (len(sys.argv) == 3 and sys.argv[2] != "--check"):
    raise SystemExit("usage: apply-featureful-coop-pickups.py <Featureful>/dlls/multiplay_gamerules.cpp [--check]")

check_only = len(sys.argv) == 3
path = Path(sys.argv[1])
source = path.read_text(encoding="utf-8-sig")
include_marker = '#include\t"trains.h"\n'
declaration = """
#ifdef GUNMOD_EXTENSION_BUILD
void GunmodCoop_OnPlayerSpawn(CBasePlayer* player);
void GunmodCoop_OnPlayerGotWeapon(CBasePlayer* player, CBasePlayerWeapon* weapon);
void GunmodCoop_OnPlayerGotItem(CBasePlayer* player, CItem* item);
void GunmodCoop_OnPlayerGotAmmo(CBasePlayer* player, const char* ammoName, int amount);
void GunmodCoop_OnPlayerKilled(CBasePlayer* player);
void GunmodCoop_OnBeforeChangeLevel();
bool GunmodCoop_ClientCommand(CBasePlayer* player, const char* command);
bool GunmodCTF_ClientCommand(CBasePlayer* player, const char* command);
#endif
"""

hooks = (
    (
        "void CHalfLifeMultiplay::PlayerGotWeapon( CBasePlayer *pPlayer, CBasePlayerWeapon *pWeapon )\n{\n}",
        "void CHalfLifeMultiplay::PlayerGotWeapon( CBasePlayer *pPlayer, CBasePlayerWeapon *pWeapon )\n{\n#ifdef GUNMOD_EXTENSION_BUILD\n\tGunmodCoop_OnPlayerGotWeapon(pPlayer, pWeapon);\n#endif\n}"
    ),
    (
        "void CHalfLifeMultiplay::PlayerGotItem( CBasePlayer *pPlayer, CItem *pItem )\n{\n}",
        "void CHalfLifeMultiplay::PlayerGotItem( CBasePlayer *pPlayer, CItem *pItem )\n{\n#ifdef GUNMOD_EXTENSION_BUILD\n\tGunmodCoop_OnPlayerGotItem(pPlayer, pItem);\n#endif\n}"
    ),
    (
        "void CHalfLifeMultiplay::PlayerGotAmmo( CBasePlayer *pPlayer, char *szName, int iCount )\n{\n}",
        "void CHalfLifeMultiplay::PlayerGotAmmo( CBasePlayer *pPlayer, char *szName, int iCount )\n{\n#ifdef GUNMOD_EXTENSION_BUILD\n\tGunmodCoop_OnPlayerGotAmmo(pPlayer, szName, iCount);\n#endif\n}"
    ),
)

if "GunmodCoop_OnPlayerGotWeapon" not in source:
    if source.count(include_marker) != 1:
        raise SystemExit("Could not uniquely locate Featureful multiplayer include anchor")
    source = source.replace(include_marker, include_marker + declaration, 1)

for original, replacement in hooks:
    if replacement in source:
        continue
    if source.count(original) != 1:
        raise SystemExit("Could not uniquely locate Featureful callback: " + original.splitlines()[0])
    source = source.replace(original, replacement, 1)


# Story Co-op starts without an HEV suit or the multiplayer default pistol,
# crowbar and ammunition. Map-authored game_player_equip entities still run.
coop_default_loadout = """#ifdef GUNMOD_EXTENSION_BUILD
	if (IsCoOp() && !gpGlobals->deathmatch)
	{
		addDefault = false;
	}
#endif
"""
coop_spawn_anchor = """	if( addDefault )
	{
"""
if coop_default_loadout not in source:
    if source.count(coop_spawn_anchor) != 1:
        raise SystemExit("Could not uniquely locate Featureful multiplayer default loadout")
    source = source.replace(coop_spawn_anchor, coop_default_loadout + coop_spawn_anchor, 1)


player_killed_original = """void CHalfLifeMultiplay::PlayerKilled( CBasePlayer *pVictim, entvars_t *pKiller, entvars_t *pInflictor )
{"""
player_killed_replacement = """void CHalfLifeMultiplay::PlayerKilled( CBasePlayer *pVictim, entvars_t *pKiller, entvars_t *pInflictor )
{
#ifdef GUNMOD_EXTENSION_BUILD
	GunmodCoop_OnPlayerKilled(pVictim);
#endif"""

if player_killed_replacement not in source:
    if source.count(player_killed_original) != 1:
        raise SystemExit("Could not uniquely locate Featureful PlayerKilled callback")
    source = source.replace(player_killed_original, player_killed_replacement, 1)


client_command_original = """bool CHalfLifeMultiplay::ClientCommand( CBasePlayer *pPlayer, const char *pcmd )
{
\tif( g_VoiceGameMgr.ClientCommand( pPlayer, pcmd ) )
\t\treturn true;
\treturn CGameRules::ClientCommand( pPlayer, pcmd );
}"""
client_command_replacement = """bool CHalfLifeMultiplay::ClientCommand( CBasePlayer *pPlayer, const char *pcmd )
{
#ifdef GUNMOD_EXTENSION_BUILD
\tif (GunmodCoop_ClientCommand(pPlayer, pcmd) || GunmodCTF_ClientCommand(pPlayer, pcmd))
\t\treturn true;
#endif
\tif( g_VoiceGameMgr.ClientCommand( pPlayer, pcmd ) )
\t\treturn true;
\treturn CGameRules::ClientCommand( pPlayer, pcmd );
}"""

if client_command_replacement not in source:
    if source.count(client_command_original) != 1:
        raise SystemExit("Could not uniquely locate Featureful ClientCommand callback")
    source = source.replace(client_command_original, client_command_replacement, 1)


# Featureful's pinned upstream does not include Gunmod's deathmatch guard.
# Accept both pristine and guarded forms for deterministic repeated builds.
spawn_restore_original = """\tif (IsCoOp() && keepinventory.value && RestorePlayerState(pPlayer))
\t\treturn;"""
spawn_restore_guarded = """\tif (IsCoOp() && !gpGlobals->deathmatch && keepinventory.value && RestorePlayerState(pPlayer))
\t\treturn;"""
spawn_restore_replacement = """\tif (IsCoOp() && !gpGlobals->deathmatch && keepinventory.value && RestorePlayerState(pPlayer))
\t{
#ifdef GUNMOD_EXTENSION_BUILD
\t\tGunmodCoop_OnPlayerSpawn(pPlayer);
#endif
\t\treturn;
\t}"""
spawn_end_original = """\tpPlayer->m_iAutoWepSwitch = iOldAutoWepSwitch;
}"""
spawn_end_replacement = """\tpPlayer->m_iAutoWepSwitch = iOldAutoWepSwitch;
#ifdef GUNMOD_EXTENSION_BUILD
\tGunmodCoop_OnPlayerSpawn(pPlayer);
#endif
}"""

for originals, replacement, label in (
    ((spawn_restore_original, spawn_restore_guarded), spawn_restore_replacement, "Co-op keepinventory spawn path"),
    ((spawn_end_original,), spawn_end_replacement, "Co-op normal spawn path"),
):
    if replacement in source:
        continue
    matches = [original for original in originals if original in source]
    if len(matches) != 1 or source.count(matches[0]) != 1:
        raise SystemExit("Could not uniquely locate " + label)
    source = source.replace(matches[0], replacement, 1)

before_changelevel_original = """void CHalfLifeMultiplay::BeforeChangeLevel(const char *nextMap)
{"""
before_changelevel_replacement = """void CHalfLifeMultiplay::BeforeChangeLevel(const char *nextMap)
{
#ifdef GUNMOD_EXTENSION_BUILD
	GunmodCoop_OnBeforeChangeLevel();
#endif"""

if before_changelevel_replacement not in source:
    if source.count(before_changelevel_original) != 1:
        raise SystemExit("Could not uniquely locate Featureful BeforeChangeLevel callback")
    source = source.replace(before_changelevel_original, before_changelevel_replacement, 1)

if check_only:
    print("OK: Featureful Co-op pickup and spawn hooks can be applied")
else:
    path.write_text(source, encoding="utf-8")
    print("Applied Gunmod Co-op pickup, checkpoint command and spawn hooks")
