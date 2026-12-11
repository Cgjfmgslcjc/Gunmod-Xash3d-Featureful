#!/usr/bin/env python3
"""Apply the non-Co-op Gunmod spawn-rule integration to pinned Featureful.

Uses exact semantic anchors and is idempotent. Co-op behavior is deliberately
left to the final porting phase.
"""
from pathlib import Path
import argparse
import os
import sys

ROOT = Path(__file__).resolve().parents[1]
FEATUREFUL = Path(os.environ.get("GUNMOD_FEATUREFUL_DIR", ROOT / "upstream" / "halflife-featureful"))


def replace_once(text: str, old: str, new: str, label: str) -> str:
    # Check the complete replacement first: most insertions retain the old
    # anchor as part of the new text, so checking old first duplicates them.
    if new in text:
        return text
    if old in text:
        if text.count(old) != 1:
            raise SystemExit(f"{label}: expected one anchor, found {text.count(old)}")
        return text.replace(old, new, 1)
    raise SystemExit(f"{label}: source anchor not found")


def transform_cmake(text: str) -> str:
    anchor = "include_directories (. wpn_shared ../common ../engine ../pm_shared ../game_shared ../public)"
    insertion = """set(GUNMOD_PORT_DIR "${CMAKE_CURRENT_LIST_DIR}/../../../port/gunmod")
if(GUNMOD_PORT_ENABLE_GRAVGUN)
	include_directories("${GUNMOD_PORT_DIR}")
	list(APPEND SVDLL_SOURCES "${GUNMOD_PORT_DIR}/gunmod_rules.cpp" "${GUNMOD_PORT_DIR}/big_cock.cpp" "${GUNMOD_PORT_DIR}/flying_crowbar.cpp" "${GUNMOD_PORT_DIR}/bottle.cpp" "${GUNMOD_PORT_DIR}/gateofbabylon.cpp" "${GUNMOD_PORT_DIR}/gmgrenade.cpp")
endif()

"""
    return replace_once(text, anchor, insertion + anchor, "dlls/CMakeLists.txt source registration")




def transform_client_cmake(text: str) -> str:
    # Big Cock is a CConfigurableWeapon and must be linked into the client DLL
    # so EV_FireConfigurableWeapon can resolve WEAPON_BIG_COCK parameters.
    anchor = "add_library (${CLDLL_LIBRARY} SHARED ${CLDLL_SOURCES})"
    insertion = """set(GUNMOD_PORT_DIR "${CMAKE_CURRENT_LIST_DIR}/../../../port/gunmod")
list(APPEND CLDLL_SOURCES "${GUNMOD_PORT_DIR}/big_cock.cpp")
add_library (${CLDLL_LIBRARY} SHARED ${CLDLL_SOURCES})"""
    return replace_once(text, anchor, insertion, "cl_dll/CMakeLists.txt Big Cock client registration")

def transform_cbase_save(text: str) -> str:
    anchor = "\tDEFINE_FIELD( CBaseEntity, m_EFlags, FIELD_CHARACTER ),\n"
    insertion = anchor + "\tDEFINE_FIELD( CBaseEntity, m_iGravGunOwner, FIELD_INTEGER ),\n"
    return replace_once(text, anchor, insertion, "Persist Gravity Gun held-entity owner marker")


def transform_player_header(text: str) -> str:
    text = replace_once(text, "\tbool m_bunnyhop;\n};", "\tbool m_bunnyhop;\n\t// Gunmod bottle interaction state.\n\tbool m_bSitted;\n\t// Transient marker for mp_semclip collision restoration.\n\tbool m_bSemclipDisabled;\n};", "player.h bottle-sitting and semiclipping state")
    return replace_once(text, "\tvirtual void PostThink();\n", "\tvirtual void PostThink();\n#ifndef CLIENT_DLL\n\tvoid Touch(CBaseEntity* pOther) override;\n#endif\n", "server-only player.h semiclipping Touch override")


def transform_player_cpp(text: str) -> str:
    text = replace_once(text, '#include "weapon_carry_categories.h"\n', '#include "weapon_carry_categories.h"\n\nstatic float g_flSemclipTime = -1.0f;\n', "player.cpp semiclipping timestamp")
    text = replace_once(text, '\tpev->classname = MAKE_STRING( "player" );\n', '\tpev->classname = MAKE_STRING( "player" );\n\tm_bSitted = false;\n\tm_bSemclipDisabled = false;\n\tif (g_flSemclipTime > gpGlobals->time) g_flSemclipTime = -1.0f;\n', "player.cpp reset bottle-sitting and semiclipping state")
    text = replace_once(text, '\t//DEFINE_FIELD( CBasePlayer, m_fOnTarget, FIELD_BOOLEAN ), // Don\'t need to restore\n', '\tDEFINE_FIELD( CBasePlayer, m_bSitted, FIELD_BOOLEAN ),\n\tDEFINE_FIELD( CBasePlayer, m_bSemclipDisabled, FIELD_BOOLEAN ),\n\t//DEFINE_FIELD( CBasePlayer, m_fOnTarget, FIELD_BOOLEAN ), // Don\'t need to restore\n', "player.cpp save bottle-sitting state")

    prethink_anchor = "\tif( m_afPhysicsFlags & PFLAG_ONBARNACLE )\n\t{\n\t\tpev->velocity = g_vecZero;\n\t}\n"
    prethink_addition = prethink_anchor + """\n\t// Gunmod optional stuck-crouch recovery.\n\tif (CVAR_GET_FLOAT("mp_unduck") != 0.0f && (pev->button & IN_DUCK) && !(pev->button & IN_JUMP))\n\t{\n\t\tTraceResult tr;\n\t\tUTIL_TraceHull(pev->origin, pev->origin, ignore_monsters, human_hull, edict(), &tr);\n\t\tif (tr.fStartSolid)\n\t\t{\n\t\t\tpev->view_ofs.z = 12;\n\t\t\tpev->flags |= FL_DUCKING;\n\t\t\tFixPlayerCrouchStuck(edict());\n\t\t\tUTIL_SetSize(pev, VEC_DUCK_HULL_MIN, VEC_DUCK_HULL_MAX);\n\t\t}\n\t}\n\n\t// Gunmod semiclipping window after player contact.\n\tif (CVAR_GET_FLOAT("mp_semclip") != 0.0f && g_flSemclipTime >= 0.0f && gpGlobals->time - g_flSemclipTime < 0.5f)\n\t{\n\t\tfor (int i = 1; i <= gpGlobals->maxClients; ++i)\n\t\t{\n\t\t\tCBasePlayer* player = static_cast<CBasePlayer*>(UTIL_PlayerByIndex(i));\n\t\t\tif (player && player->IsPlayer() && player->pev->solid == SOLID_SLIDEBOX)\n\t\t\t{\n\t\t\t\tplayer->pev->solid = SOLID_NOT;\n\t\t\t\tplayer->m_bSemclipDisabled = true;\n\t\t\t}\n\t\t}\n\t}\n"""
    text = replace_once(text, prethink_anchor, prethink_addition, "player.cpp mp_unduck and mp_semclip PreThink behavior")

    touch_impl = """void CBasePlayer::Touch(CBaseEntity* pOther)\n{\n\tif (!pOther || !pOther->IsPlayer() || CVAR_GET_FLOAT("mp_semclip") == 0.0f)\n\t\treturn;\n\n\tfor (int i = 1; i <= gpGlobals->maxClients; ++i)\n\t{\n\t\tCBasePlayer* player = static_cast<CBasePlayer*>(UTIL_PlayerByIndex(i));\n\t\tif (player && player->IsPlayer() && player->pev->solid == SOLID_SLIDEBOX)\n\t\t{\n\t\t\tplayer->pev->solid = SOLID_NOT;\n\t\t\tplayer->m_bSemclipDisabled = true;\n\t\t}\n\t}\n\tg_flSemclipTime = gpGlobals->time;\n}\n\n"""
    text = replace_once(text, "void CBasePlayer::PostThink()\n", touch_impl + "void CBasePlayer::PostThink()\n", "player.cpp semiclipping player contact handler")

    postthink_anchor = "\tif( !IsAlive() )\n\t\tgoto pt_end;\n"
    postthink_addition = postthink_anchor + """\n\t// Always unwind a collision change we made, even if mp_semclip was disabled mid-window.\n\tfor (int i = 1; i <= gpGlobals->maxClients; ++i)\n\t{\n\t\tCBasePlayer* player = static_cast<CBasePlayer*>(UTIL_PlayerByIndex(i));\n\t\tif (player && player->IsPlayer() && player->m_bSemclipDisabled)\n\t\t{\n\t\t\t// Restore only collision we disabled; do not resurrect dead players\n\t\t\t// or entities whose solid mode changed independently.\n\t\t\tif (player->pev->solid == SOLID_NOT && player->IsAlive())\n\t\t\t{\n\t\t\t\tplayer->pev->solid = SOLID_SLIDEBOX;\n\t\t\t\tUTIL_SetOrigin(player->pev, player->pev->origin);\n\t\t\t}\n\t\t\tplayer->m_bSemclipDisabled = false;\n\t\t}\n\t}\n"""
    return replace_once(text, postthink_anchor, postthink_addition, "player.cpp semiclipping collision restore")


def transform_game(text: str) -> str:
    text = replace_once(
        text,
        '#include "weapon_ids.h"\n',
        '#include "weapon_ids.h"\n#include "gunmod_rules.h"\n',
        "game.cpp Gunmod rules include",
    )
    text = replace_once(
        text,
        '\tCVAR_REGISTER( &allow_spectators );\n',
        '\tCVAR_REGISTER( &allow_spectators );\n\tGunmodRules_RegisterCVars();\n',
        "game.cpp Gunmod rules initialization",
    )
    return replace_once(
        text,
        """bool ModFeatures::IsWeaponEnabled(int weaponId) const
{
\treturn weapons[weaponId];
}""",
        """bool ModFeatures::IsWeaponEnabled(int weaponId) const
{
\tif (!GunmodRules_CustomWeaponsEnabled())
\t{
\t\tswitch (weaponId)
\t\t{
\t\tcase WEAPON_GRAVGUN:
\t\tcase WEAPON_AR2:
\t\tcase WEAPON_BIG_COCK:
\t\tcase WEAPON_GATEOFBABYLON:
\t\tcase WEAPON_GRAPPLE:
\t\tcase WEAPON_M249:
\t\tcase WEAPON_DISPLACER:
\t\tcase WEAPON_SHOCKRIFLE:
\t\tcase WEAPON_KNIFE:
\t\t\treturn false;
\t\t}
\t}
\treturn weapons[weaponId];
}""",
        "game.cpp mp_gunmod custom weapon precache/availability gate",
    )


def transform_multiplay(text: str) -> str:
    text = replace_once(
        text,
        '#include\t"trains.h"\n',
        '#include\t"trains.h"\n#include\t"gunmod_rules.h"\n',
        "multiplay_gamerules.cpp Gunmod rules include",
    )
    anchor = """\tif( addDefault )
\t{
\t\tif (g_modFeatures.IsWeaponEnabled(WEAPON_MEDKIT) && IsCoOp())
"""
    insertion = """\t// Match Gunmod's non-Co-op weapon/ammo allow-lists. The Co-op
\t// inventory and spawn rules are intentionally ported in a later phase.
\tif (!IsCoOp() && GunmodRules_UseCustomSpawnLoadout())
\t{
\t\tGunmodRules_GiveSpawnLoadout(pPlayer);
\t\taddDefault = false;
\t}

"""
    return replace_once(text, anchor, insertion + anchor, "multiplay_gamerules.cpp spawn loadout hook")


def transform_big_cock_client_tracers(text: str) -> str:
    # Gunmod's glock1/glock2 client events pass tracerFreq=0; the server
    # independently emits the original tracer stream at frequency 5.
    old_call = "fire.tracerFreq.Get(altMode), &g_tracerCount[idx - 1], spreadX, spreadY);"
    new_call = "clientTracerFreq, &g_tracerCount[idx - 1], spreadX, spreadY);"
    declaration = "const int clientTracerFreq = weaponId == WEAPON_BIG_COCK ? 0 : fire.tracerFreq.Get(altMode);"
    if declaration in text and new_call in text:
        return text
    if text.count(old_call) != 1:
        raise SystemExit(f"Big Cock server/client tracer separation: expected one event call anchor, found {text.count(old_call)}")
    text = text.replace(old_call, new_call, 1)

    function_start = text.find("static void EV_PerformWeaponFire")
    bullets_start = text.find("if (fireType == WeaponParameters::Fire::BULLETS)", function_start)
    vector_call = "Vector vecSrc = EV_GetGunPosition(args, origin);"
    vector_start = text.find(vector_call, bullets_start)
    if function_start < 0 or bullets_start < 0 or vector_start < 0:
        raise SystemExit("Big Cock server/client tracer separation: configurable bullet event block not found")
    line_start = text.rfind("\n", 0, vector_start) + 1
    indent = text[line_start:vector_start]
    insertion = indent + declaration + "\n"
    return text[:vector_start + len(vector_call) + 1] + insertion + text[vector_start + len(vector_call) + 1:]


def transform_m249(text: str) -> str:
    text = replace_once(text, "int WeaponId() const override { return WEAPON_M249; }", "int WeaponId() const override { return WEAPON_M249; }\n\tbool UseDecrement() override { return false; }\n\tvoid PrimaryAttack() override\n\t{\n#ifndef CLIENT_DLL\n\t\tconst int clipBefore = m_iClip;\n#endif\n\t\tCConfigurableWeapon::PrimaryAttack();\n#ifndef CLIENT_DLL\n\t\tif (m_iClip < clipBefore)\n\t\t{\n\t\t\tUTIL_MakeVectors(m_pPlayer->pev->v_angle);\n\t\t\tm_pPlayer->pev->velocity -= gpGlobals->v_forward * (50 + RANDOM_LONG(1, 2) * 2);\n\t\t}\n#endif\n\t}", "M249 server-authoritative prediction and exact Gunmod random pushback")
    pairs = [
        ("p->iPosition = 3;", "p->iPosition = 4;"),
        ("params.priority = 15;", "params.priority = 5;"),
        ("params.holster.animIndex = M249_HOLSTER;", "params.holster.animIndex = -1;"),
        ("params.holster.attackDelay = 0.5f;", "params.holster.attackDelay = 0.0f;"),
        ("params.holster.idleDelay = FloatRange(10.0f, 15.0f);", "params.holster.idleDelay = FloatRange(0.0f, 0.0f);"),
        ("WeaponParameters::IdleAnim{M249_SLOWIDLE, 0.8f, 5.0f}",
         "WeaponParameters::IdleAnim{M249_SLOWIDLE, 0.5f, FloatRange(10.0f, 15.0f)}"),
        ("WeaponParameters::IdleAnim{M249_IDLE2, 0.2f, 155.0f / 25.0f}",
         "WeaponParameters::IdleAnim{M249_IDLE2, 0.5f, FloatRange(10.0f, 15.0f)}"),
        ("params.initialAmmoAmount = 50;", "params.initialAmmoAmount = 100;"),
        ('params.fire.damageInfo.main.damage = ::GetSkillValueRange("plr_556_bullet");',
         "params.fire.damageInfo.main.damage = 3.0f;"),
        ("params.fire.anims = {M249_SHOOT1, M249_SHOOT2, M249_SHOOT3};",
         "params.fire.anims = {M249_SHOOT1, M249_SHOOT2};"),
        ("params.fire.idleDelay = 0.2f;", "params.fire.idleDelay = FloatRange(10.0f, 15.0f);"),
        ("params.fire.clientPunchPitch = FloatRange(-2.0f, 2.0f);",
         "params.fire.clientPunchPitch = FloatRange(-1.0f, 1.0f);"),
        ("params.fire.clientPunchYaw = FloatRange(-1.0f, 1.0f);",
         "params.fire.clientPunchYaw = FloatRange(-2.0f, 2.0f);"),
        ("params.fire.pushbackForce = 35.0f;", "params.fire.pushbackForce = 0.0f;"),
        ('params.fire.shellModel = "models/saw_shell.mdl";', "params.fire.shellModel = nullptr;"),
        ('params.fire.shellModelAlternating = "models/saw_link.mdl";',
         "params.fire.shellModelAlternating = nullptr;"),
        ("params.fire.gunSmokeAttachment = 1;", "params.fire.gunSmokeAttachment = 0;"),
        ("params.reload.animIndex = {WeaponParameters::ReloadAnim(M249_RELOAD)};", "params.reload.animIndex = {WeaponParameters::ReloadAnim(M249_RELOAD_END)};"),
        ("params.reload.duration = 1.33f;", "params.reload.duration = 3.85f;"),
        ("params.reload.idleDelay = 3.78f;", "params.reload.idleDelay = 4.0f;"),
        ("params.endReload.animIndex = M249_RELOAD_END;", "params.endReload.animIndex = -1;"),
        ("params.endReload.attackDelay = 2.4f;", "params.endReload.attackDelay = 0.0f;"),
    ]
    for index, (old, new) in enumerate(pairs):
        text = replace_once(text, old, new, f"M249 parity parameter {index + 1}")

    text = replace_once(
        text,
        "params.fire.fireType = WeaponParameters::Fire::BULLETS;\n",
        "params.fire.fireType = WeaponParameters::Fire::BULLETS;\n\tparams.fire.bulletCount = 4;\n",
        "M249 four-pellet fire count",
    )
    text = replace_once(
        text,
        "if (bIsMultiplayer())\n\t{\n\t\tparams.fire.spread.SetStaticSpread(false, {\n\t\t\tWeaponSpreadRule::Static(VECTOR_CONE_3DEGREES, PlayerMovementConditions::Ducking()),\n\t\t\tWeaponSpreadRule::Static(VECTOR_CONE_15DEGREES, PlayerMovementConditions::Moving()),\n\t\t\tWeaponSpreadRule::Static(VECTOR_CONE_6DEGREES, PlayerMovementConditions())\n\t\t});\n\t}\n\telse\n\t{\n\t\tparams.fire.spread.SetStaticSpread(false, {\n\t\t\tWeaponSpreadRule::Static(VECTOR_CONE_2DEGREES, PlayerMovementConditions::Ducking()),\n\t\t\tWeaponSpreadRule::Static(VECTOR_CONE_10DEGREES, PlayerMovementConditions::Moving()),\n\t\t\tWeaponSpreadRule::Static(VECTOR_CONE_4DEGREES, PlayerMovementConditions())\n\t\t});\n\t}",
        "params.fire.spread.SetStaticSpread(false, VECTOR_CONE_6DEGREES);",
        "M249 static 6-degree spread",
    )
    # Gunmod's CM249 never changes the viewmodel body when the clip changes.
    # Keep the original static rounds body instead of Featureful's added belt animation.
    old_ammo_body = """params.ammoToBody = {
\t\t{0, 8},
\t\t{1, 8},
\t\t{2, 7},
\t\t{3, 6},
\t\t{4, 5},
\t\t{5, 4},
\t\t{6, 3},
\t\t{7, 2},
\t\t{8, 1},
\t};"""
    text = replace_once(text, old_ammo_body, "params.ammoToBody.clear();", "M249 original static viewmodel body")

    old_sound = """params.fire.sound = {
\t\tCHAN_WEAPON,
\t\t{"weapons/saw_fire1.wav"},
\t\t1.0f,
\t\tATTN_NORM,
\t\tIntRange(94, 109)
\t};"""
    new_sound = """params.fire.sound = {
\t\tCHAN_WEAPON,
\t\t{"weapons/saw_fire1.wav", "weapons/saw_fire2.wav", "weapons/saw_fire3.wav"},
\t\t1.0f,
\t\tATTN_NORM,
\t\tPITCH_NORM
\t};"""
    return replace_once(text, old_sound, new_sound, "M249 randomized three-sound fire set")


def transform_squeakgrenade(text: str) -> str:
    anchor = "\tvoid GibMonster() override;\n\tvoid ReportAIState(ALERT_TYPE level) override;\n"
    insertion = anchor + "\tfloat TouchGravGun(CBaseEntity* attacker, int stage) override\n\t{\n\t\tif (!attacker)\n\t\t\treturn 0.0f;\n\t\tif (stage == 2)\n\t\t\tpev->sequence = WSQUEAK_IDLE1;\n\t\tm_flDie = gpGlobals->time + 30.0f;\n\t\tm_hOwner = attacker;\n\t\treturn 700.0f;\n\t}\n"
    return replace_once(text, anchor, insertion, "Snark Gravity Gun owner/lifetime interaction")


def transform_ggrenade_header(text: str) -> str:
    anchor = "\tvoid EXPORT TumbleThink();\n"
    insertion = anchor + "\tfloat TouchGravGun(CBaseEntity* attacker, int stage) override;\n"
    return replace_once(text, anchor, insertion, "Grenade Gravity Gun ownership hook declaration")


def transform_ggrenade_cpp(text: str) -> str:
    implementation = """float CGrenade::TouchGravGun(CBaseEntity* attacker, int stage)
{
\t(void)stage;
\tif (!attacker)
\t\treturn 0.0f;
\tpev->owner = attacker->edict();
\treturn 1000.0f;
}

"""
    return replace_once(text, "void CGrenade::Spawn()\n", implementation + "void CGrenade::Spawn()\n",
                        "Grenade Gravity Gun owner assignment and throw speed")


def transform_rpgrocket_header(text: str) -> str:
    anchor = "\tvoid Explode(const TraceResult *pTrace) override;\n"
    insertion = anchor + "\tfloat TouchGravGun(CBaseEntity* attacker, int stage) override;\n"
    return replace_once(text, anchor, insertion, "RPG rocket Gravity Gun hook declaration")


def transform_rpg_cpp(text: str) -> str:
    implementation = """float CRpgRocket::TouchGravGun(CBaseEntity* attacker, int stage)
{
\tif (!attacker)
\t\treturn 0.0f;
\tpev->owner = attacker->edict();
\tif (stage >= 2)
\t{
\t\tUTIL_MakeVectors(attacker->pev->v_angle + attacker->pev->punchangle);
\t\tpev->angles = UTIL_VecToAngles(gpGlobals->v_forward);
\t}
\treturn 1000.0f;
}

"""
    return replace_once(text, "CConfigurableWeapon *CRpgRocket::GetLauncher()\n",
                        implementation + "CConfigurableWeapon *CRpgRocket::GetLauncher()\n",
                        "RPG rocket Gravity Gun owner and release orientation")


def transform_weaponbox_header(text: str) -> str:
    anchor = "\tvoid TouchOrUse( CBaseEntity* other, bool use );\n"
    insertion = anchor + """\tfloat TouchGravGun(CBaseEntity*, int) override
\t{
\t\tpev->framerate = 1;
\t\tpev->movetype = MOVETYPE_BOUNCE;
\t\tpev->gravity = 1;
\t\tif (pev->velocity.z > 20)
\t\t\tpev->velocity.z = 20;
\t\treturn 200.0f;
\t}
"""
    return replace_once(text, anchor, insertion, "Weapon box Gravity Gun bounce behavior")


def transform_crossbow_cpp(text: str) -> str:
    anchor = "\tvoid EXPORT ExplodeThink();\n"
    declaration = anchor + "\tfloat TouchGravGun(CBaseEntity* attacker, int stage) override;\n"
    text = replace_once(text, anchor, declaration, "Crossbow bolt Gravity Gun hook declaration")
    implementation = """float CCrossbowBolt::TouchGravGun(CBaseEntity* attacker, int stage)
{
\tif (!attacker)
\t\treturn 0.0f;
\tif (stage >= 2)
\t{
\t\tpev->movetype = MOVETYPE_FLY;
\t\tpev->solid = SOLID_BBOX;
\t\tpev->nextthink = gpGlobals->time + 60.0f;
\t\tSetTouch(&CCrossbowBolt::BoltTouch);
\t\tUTIL_MakeVectors(attacker->pev->v_angle + attacker->pev->punchangle);
\t\tpev->angles = UTIL_VecToAngles(gpGlobals->v_forward);
\t\tSetThink(&CCrossbowBolt::BubbleThink);
\t}
\treturn 2000.0f;
}

"""
    return replace_once(text, "LINK_ENTITY_TO_CLASS( crossbow_bolt, CCrossbowBolt )\n",
                        implementation + "LINK_ENTITY_TO_CLASS( crossbow_bolt, CCrossbowBolt )\n",
                        "Crossbow bolt Gravity Gun flight reset")


def transform_mega_charge(text: str) -> str:
    implementation = r'''
class CMegaCharge : public CRecharge
{
public:
    int ChargerCapacity() override { return (int)GetSkillValue("suitcharger"); }
    void Use(CBaseEntity* pActivator, CBaseEntity* pCaller, USE_TYPE useType, float value) override;
};

LINK_ENTITY_TO_CLASS(func_megacharge, CMegaCharge)

void CMegaCharge::Use(CBaseEntity* pActivator, CBaseEntity* pCaller, USE_TYPE useType, float value)
{
    (void)pCaller;
    (void)useType;
    (void)value;

    if (!pActivator || !pActivator->IsPlayer())
        return;

    if (m_iJuice <= 0)
    {
        pev->frame = 1;
        Off();
    }

    CBasePlayer* player = static_cast<CBasePlayer*>(pActivator);
    if (m_iJuice <= 0 || !player->HasSuit())
    {
        if (m_flSoundTime <= gpGlobals->time)
        {
            m_flSoundTime = gpGlobals->time + 0.62f;
            EMIT_SOUND(ENT(pev), CHAN_ITEM, "items/suitchargeno1.wav", 0.85f, ATTN_NORM);
        }
        return;
    }

    pev->nextthink = pev->ltime + 0.25f;
    SetThink(&CWallCharger::Off);

    if (m_flNextCharge >= gpGlobals->time)
        return;

    if (!m_iOn)
    {
        ++m_iOn;
        EMIT_SOUND(ENT(pev), CHAN_ITEM, "items/suitchargeok1.wav", 0.85f, ATTN_NORM);
        m_flSoundTime = 0.56f + gpGlobals->time;
    }
    if (m_iOn == 1 && m_flSoundTime <= gpGlobals->time)
    {
        ++m_iOn;
        EMIT_SOUND(ENT(pev), CHAN_STATIC, "items/suitcharge1.wav", 0.85f, ATTN_NORM);
    }

    if (player->pev->health < 100.0f)
    {
        player->pev->health += 50.0f;
        if (player->pev->health > 100.0f)
            player->pev->health = 100.0f;
        m_iJuice -= 5;
    }
    else if (player->pev->armorvalue < 200.0f)
    {
        player->pev->armorvalue += 50.0f;
        if (player->pev->armorvalue > 200.0f)
            player->pev->armorvalue = 200.0f;
        m_iJuice -= 5;
    }

    m_flNextCharge = gpGlobals->time + 0.1f;
}
'''
    anchor = "LINK_ENTITY_TO_CLASS( func_recharge, CRecharge )\n"
    return replace_once(text, anchor, anchor + implementation,
                        "h_battery.cpp Gunmod mega health/armor charger")


def transform_teleport_button(text: str) -> str:
    implementation = r'''
class CBaseTeleportButton : public CBaseButton
{
public:
    void Spawn() override;
    void ButtonActivate();
    void EXPORT ButtonTouch(CBaseEntity* pOther);
    void EXPORT ButtonReturn();
    void EXPORT ButtonBackHome();
    void EXPORT TriggerAndWait();
    void EXPORT ButtonUse(CBaseEntity* pActivator, CBaseEntity* pCaller, USE_TYPE useType, float value);
};

LINK_ENTITY_TO_CLASS(func_teleport_button, CBaseTeleportButton)

void CBaseTeleportButton::Spawn()
{
    // Reuse Featureful's button setup, sound precache, movement and keyvalue handling.
    CBaseButton::Spawn();

    if (FBitSet(pev->spawnflags, SF_BUTTON_TOUCH_ONLY))
    {
        SetUse(nullptr);
        // The base callback statically calls CBaseButton::ButtonActivate.
        // Dispatch through this derived callback to reach the teleport behavior.
        SetTouch(&CBaseTeleportButton::ButtonTouch);
    }
    else
    {
        SetTouch(nullptr);
        SetUse(&CBaseTeleportButton::ButtonUse);
    }
}

void CBaseTeleportButton::ButtonActivate()
{
    if (!PrepareActivation(true))
        return;

    ASSERT(m_toggle_state == TS_AT_BOTTOM);
    m_toggle_state = TS_GOING_UP;

    if (m_fNonMoving)
        TriggerAndWait();
    else
    {
        SetMoveDone(&CBaseTeleportButton::TriggerAndWait);
        if (!m_fRotating)
            LinearMove(m_vecPosition2, pev->speed);
        else
            AngularMove(m_vecAngle2, pev->speed);
    }
}

void CBaseTeleportButton::ButtonTouch(CBaseEntity* pOther)
{
    if (!pOther || !pOther->IsPlayer())
        return;

    m_hActivator = pOther;
    if (m_toggle_state == TS_GOING_UP || m_toggle_state == TS_GOING_DOWN ||
        (m_toggle_state == TS_AT_TOP &&
         (m_fStayPushed || !FBitSet(pev->spawnflags, SF_BUTTON_TOGGLE))))
        return;

    if (!UTIL_IsMasterTriggered(m_sMaster, pOther))
    {
        PlayLockSounds(pev, &m_ls, true, true);
        return;
    }

    if (m_toggle_state == TS_AT_TOP)
    {
        EMIT_SOUND(ENT(pev), CHAN_VOICE, STRING(pev->noise), 1.0f, ATTN_NORM);
        SUB_UseTargets(m_hActivator, USE_TOGGLE, 0);
        ButtonReturn();
    }
    else
    {
        SetTouch(nullptr);
        ButtonActivate();
    }
}

void CBaseTeleportButton::ButtonUse(CBaseEntity* pActivator, CBaseEntity* pCaller,
                                    USE_TYPE useType, float value)
{
    (void)pCaller;
    (void)useType;
    (void)value;

    if (!pActivator || m_toggle_state == TS_GOING_UP || m_toggle_state == TS_GOING_DOWN)
        return;

    m_hActivator = pActivator;
    if (m_toggle_state == TS_AT_TOP)
    {
        if (!m_fStayPushed && FBitSet(pev->spawnflags, SF_BUTTON_TOGGLE))
        {
            EMIT_SOUND(ENT(pev), CHAN_VOICE, STRING(pev->noise), 1.0f, ATTN_NORM);
            ButtonReturn();
        }
    }
    else
        ButtonActivate();
}

void CBaseTeleportButton::ButtonReturn()
{
    ASSERT(m_toggle_state == TS_AT_TOP);
    m_toggle_state = TS_GOING_DOWN;

    if (m_fNonMoving)
        ButtonBackHome();
    else
    {
        SetMoveDone(&CBaseTeleportButton::ButtonBackHome);
        if (!m_fRotating)
            LinearMove(m_vecPosition1, pev->speed);
        else
            AngularMove(m_vecAngle1, pev->speed);
    }

    pev->frame = 0;
}

void CBaseTeleportButton::ButtonBackHome()
{
    // Preserve Featureful's multisource, trigger-on-return and spark handling.
    CBaseButton::ButtonBackHome();
    if (FBitSet(pev->spawnflags, SF_BUTTON_TOUCH_ONLY))
        SetTouch(&CBaseTeleportButton::ButtonTouch);
}

void CBaseTeleportButton::TriggerAndWait()
{
    ASSERT(m_toggle_state == TS_GOING_UP);
    if (!UTIL_IsMasterTriggered(m_sMaster, m_hActivator))
        return;

    m_toggle_state = TS_AT_TOP;
    if (m_fStayPushed || FBitSet(pev->spawnflags, SF_BUTTON_TOGGLE))
    {
        if (!FBitSet(pev->spawnflags, SF_BUTTON_TOUCH_ONLY))
            SetTouch(nullptr);
        else
            SetTouch(&CBaseTeleportButton::ButtonTouch);
    }
    else
    {
        pev->nextthink = pev->ltime + m_flWait;
        SetThink(&CBaseTeleportButton::ButtonReturn);
    }

    pev->frame = 1;

    edict_t* target = FIND_ENTITY_BY_TARGETNAME(nullptr, STRING(pev->target));
    if (FNullEnt(target))
    {
        ALERT(at_console, "func_teleport_button: target '%s' was not found\n", STRING(pev->target));
        return;
    }

    Vector destination = VARS(target)->origin;
    UTIL_CleanSpawnPoint(destination, 50.0f);

    CBaseEntity* activator = m_hActivator;
    if (!activator || activator->edict()->free)
        return;

    if (activator->IsPlayer())
        destination.z -= activator->pev->mins.z;
    destination.z += 1.0f;

    activator->pev->flags &= ~FL_ONGROUND;
    UTIL_SetOrigin(activator->pev, destination);
    activator->pev->angles = VARS(target)->angles;
    if (activator->IsPlayer())
        activator->pev->v_angle = VARS(target)->angles;
    activator->pev->fixangle = true;
}
'''
    anchor = "LINK_ENTITY_TO_CLASS( func_button, CBaseButton )\n"
    return replace_once(text, anchor, implementation + "\n" + anchor,
                        "buttons.cpp Gunmod teleport button entity")



def transform_displacer(text: str) -> str:
    text = replace_once(
        text,
        "int WeaponId() const override { return WEAPON_DISPLACER; }",
        "int WeaponId() const override { return WEAPON_DISPLACER; }\n\tbool UseDecrement() override { return false; }",
        "Displacer must remain server-authoritative like Gunmod CBasePlayerWeaponU",
    )
    # Match Gunmod: 30 starting uranium, 20 primary / 30 return teleport,
    # original inventory position and player animation extension.
    text = replace_once(
        text,
        "#if FEATURE_OPFOR_WEAPON_SLOTS\n\tp->iSlot = 5;\n\tp->iPosition = 1;\n#else\n\tp->iSlot = 3;\n\tp->iPosition = 6;\n#endif",
        "p->iSlot = 3;\n\tp->iPosition = 4;",
        "Displacer Gunmod inventory slot and position",
    )
    text = replace_once(text, "params.initialAmmoAmount = 40;", "params.initialAmmoAmount = 30;", "Displacer Gunmod starting uranium amount")
    text = replace_once(text, 'params.playerAnimExt = "egon";', 'params.playerAnimExt = "gauss";', "Displacer Gunmod player animation extension")
    text = replace_once(text, "params.fire.ammoPerFire.alt = 60;", "params.fire.ammoPerFire.alt = 30;", "Displacer Gunmod secondary teleport ammo cost")
    return replace_once(text, "params.fire.delayAfterEmpty = 0.5f;", "params.fire.delayAfterEmpty = 0.3f;", "Displacer Gunmod empty-ammo retry delay")


def transform_grapple(text: str) -> str:
    text = replace_once(
        text,
        "int WeaponId() const override { return WEAPON_GRAPPLE; }",
        "int WeaponId() const override { return WEAPON_GRAPPLE; }\n\tbool UseDecrement() override { return false; }",
        "Grapple must disable client weapon prediction like Gunmod",
    )
    text = replace_once(
        text,
        '#include "grapple_tonguetip.h"\n',
        '''#include "grapple_tonguetip.h"

// Preserve Gunmod's explicit grapple target classes while retaining
// Featureful's configurable SizeForGrapple() fallback for newer entities.
static int GunmodGrappleTargetSize(CBaseEntity* pTarget)
{
    if (!pTarget)
        return GRAPPLE_NOT_A_TARGET;

    const char* classname = STRING(pTarget->pev->classname);
    static const char* smallTargets[] =
    {
        "monster_bloater", "monster_snark", "monster_rat", "monster_babycrab",
        "monster_cockroach", "monster_flyer_flock", "monster_headcrab",
        "monster_leech", "prop", "monster_satchel", "monster_tripmine", "grenade"
    };
    static const char* mediumTargets[] =
    {
        "monster_alien_controller", "monster_alien_slave", "monster_barney",
        "monster_bullchicken", "monster_houndeye", "monster_human_assassin",
        "monster_human_grunt", "monster_scientist", "monster_zombie"
    };
    static const char* largeTargets[] =
    {
        "monster_alien_grunt", "monster_bigmomma", "monster_gargantua",
        "monster_grunt_repel", "monster_ichthyosaur", "monster_nihilanth"
    };
    static const char* fixedTargets[] =
    {
        "monster_barnacle", "monster_sitting_scientist", "monster_tentacle", "ammo_spore"
    };

    for (size_t i = 0; i < ARRAYSIZE(smallTargets); ++i)
        if (FStrEq(classname, smallTargets[i]))
            return GRAPPLE_SMALL;
    for (size_t i = 0; i < ARRAYSIZE(mediumTargets); ++i)
        if (FStrEq(classname, mediumTargets[i]))
            return GRAPPLE_MEDIUM;
    for (size_t i = 0; i < ARRAYSIZE(largeTargets); ++i)
        if (FStrEq(classname, largeTargets[i]))
            return GRAPPLE_LARGE;
    for (size_t i = 0; i < ARRAYSIZE(fixedTargets); ++i)
        if (FStrEq(classname, fixedTargets[i]))
            return GRAPPLE_FIXED;

    return GRAPPLE_NOT_A_TARGET;
}

TYPEDESCRIPTION CBarnacleGrappleTip::m_SaveData[] =
{
    DEFINE_FIELD(CBarnacleGrappleTip, m_GrappleType, FIELD_INTEGER),
    DEFINE_FIELD(CBarnacleGrappleTip, m_bIsStuck, FIELD_BOOLEAN),
    DEFINE_FIELD(CBarnacleGrappleTip, m_bMissed, FIELD_BOOLEAN),
    DEFINE_FIELD(CBarnacleGrappleTip, m_hGrappleTarget, FIELD_EHANDLE),
    DEFINE_FIELD(CBarnacleGrappleTip, m_vecOriginOffset, FIELD_VECTOR),
};

int CBarnacleGrappleTip::Save(CSave& save)
{
    if (!CBaseEntity::Save(save))
        return 0;
    return save.WriteFields("CBarnacleGrappleTip", this, m_SaveData, ARRAYSIZE(m_SaveData));
}

int CBarnacleGrappleTip::Restore(CRestore& restore)
{
    if (!CBaseEntity::Restore(restore))
        return 0;
    return restore.ReadFields("CBarnacleGrappleTip", this, m_SaveData, ARRAYSIZE(m_SaveData));
}
''',
        "Grapple tip save/restore registration",
    )
    text = replace_once(
        text,
        "\tm_bIsStuck = false;\n\tm_bMissed = false;",
        "\tm_GrappleType = GRAPPLE_NOT_A_TARGET;\n\tm_bIsStuck = false;\n\tm_bMissed = false;\n\tm_hGrappleTarget = nullptr;\n\tm_vecOriginOffset = g_vecZero;",
        "Initialize Grapple tip state before first save",
    )
    text = replace_once(
        text,
        "p->iPosition = 3;",
        "p->iPosition = 2;",
        "Restore Gunmod Grapple inventory position",
    )
    text = replace_once(
        text,
        'float flDamage = GetSkillValue("plr_grapple");',
        "float flDamage = 30.0f;",
        "Restore Gunmod fixed grapple damage",
    )
    text = replace_once(
        text,
        """else if (pTarget->SizeForGrapple() != GRAPPLE_NOT_A_TARGET)
\t{
\t\tif (pTarget->SizeForGrapple() == GRAPPLE_FIXED) {
\t\t\tbIsFixed = true;
\t\t} else {
\t\t\tm_hGrappleTarget = pTarget;
\t\t\tm_vecOriginOffset = pev->origin - pTarget->pev->origin;
\t\t\treturn pTarget->SizeForGrapple();
\t\t}
\t}""",
        """else
\t{
\t\tconst int gunmodTargetSize = GunmodGrappleTargetSize(pTarget);
\t\tif (gunmodTargetSize == GRAPPLE_FIXED)
\t\t\tbIsFixed = true;
\t\telse if (gunmodTargetSize != GRAPPLE_NOT_A_TARGET)
\t\t{
\t\t\tm_hGrappleTarget = pTarget;
\t\t\tm_vecOriginOffset = pev->origin - pTarget->pev->origin;
\t\t\treturn gunmodTargetSize;
\t\t}
\t\telse if (pTarget->SizeForGrapple() != GRAPPLE_NOT_A_TARGET)
\t\t{
\t\t\tif (pTarget->SizeForGrapple() == GRAPPLE_FIXED)
\t\t\t\tbIsFixed = true;
\t\t\telse
\t\t\t{
\t\t\t\tm_hGrappleTarget = pTarget;
\t\t\t\tm_vecOriginOffset = pev->origin - pTarget->pev->origin;
\t\t\t\treturn pTarget->SizeForGrapple();
\t\t\t}
\t\t}
\t}""",
        "Restore all original Gunmod grapple target classes with Featureful fallback",
    )
    # Match Gunmod's dead-target and physics-prop lifecycle behavior.
    text = replace_once(
        text,
        """if( !pTarget )
			{
				EndAttack();
				return;
			}""",
        """if (!pTarget || ((pTarget->IsPlayer() || !strcmp(STRING(pTarget->pev->classname), "prop")) && !pTarget->IsAlive()))
			{
				EndAttack();
				return;
			}""",
        "Grapple releases dead player and prop targets",
    )
    text = replace_once(
        text,
        'EMIT_SOUND_DYN(ENT(m_pPlayer->pev), CHAN_VOICE, pszSample, VOL_NORM, ATTN_NORM, 0, 125 );',
        '''EMIT_SOUND_DYN(ENT(m_pPlayer->pev), CHAN_VOICE, pszSample, VOL_NORM, ATTN_NORM, 0, 125 );
							if (!strcmp(STRING(pHit->pev->classname), "prop"))
							{
								EndAttack();
								EMIT_SOUND_DYN(ENT(m_pPlayer->pev), CHAN_STATIC, "weapons/bgrapple_cough.wav", VOL_NORM, ATTN_NORM, 0, PITCH_NORM);
								SendWeaponAnim(BGRAPPLE_COUGH);
								m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + 4.5f;
								m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + 10.0f;
								return;
							}''',
        "Grapple prop chew releases hook with Gunmod cough penalty",
    )
    text = replace_once(
        text,
        "gpGlobals->v_up * -8.0;",
        "gpGlobals->v_up * -10.0;",
        "Grapple tip origin matches Gunmod muzzle offset",
    )

    text = replace_once(
        text,
        "void DestroyEffect();\n",
        "void DestroyEffect();\n#if !CLIENT_DLL\n\tvoid CreateBeam();\n#endif\n",
        "Grapple temporary beam recreation helper declaration",
    )
    text = replace_once(
        text,
        '''TYPEDESCRIPTION\tCBarnacleGrapple::m_SaveData[] =
{
\tDEFINE_FIELD( CBarnacleGrapple, m_pBeam, FIELD_CLASSPTR ),
\tDEFINE_FIELD( CBarnacleGrapple, m_flShootTime, FIELD_TIME ),
\tDEFINE_FIELD( CBarnacleGrapple, m_fireState, FIELD_INTEGER ),
};
IMPLEMENT_SAVERESTORE( CBarnacleGrapple, CBasePlayerWeapon )''',
        '''TYPEDESCRIPTION\tCBarnacleGrapple::m_SaveData[] =
{
\tDEFINE_FIELD( CBarnacleGrapple, m_pTip, FIELD_CLASSPTR ),
\tDEFINE_FIELD( CBarnacleGrapple, m_flShootTime, FIELD_TIME ),
\tDEFINE_FIELD( CBarnacleGrapple, m_flDamageTime, FIELD_TIME ),
\tDEFINE_FIELD( CBasePlayerWeapon, m_fireState, FIELD_INTEGER ),
\tDEFINE_FIELD( CBarnacleGrapple, m_bGrappling, FIELD_BOOLEAN ),
\tDEFINE_FIELD( CBarnacleGrapple, m_bMissed, FIELD_BOOLEAN ),
\tDEFINE_FIELD( CBarnacleGrapple, m_bMomentaryStuck, FIELD_BOOLEAN ),
};

int CBarnacleGrapple::Save(CSave& save)
{
\tif (!CBasePlayerWeapon::Save(save))
\t\treturn 0;
\treturn save.WriteFields("CBarnacleGrapple", this, m_SaveData, ARRAYSIZE(m_SaveData));
}

int CBarnacleGrapple::Restore(CRestore& restore)
{
\tif (!CBasePlayerWeapon::Restore(restore))
\t\treturn 0;
\tconst int result = restore.ReadFields("CBarnacleGrapple", this, m_SaveData, ARRAYSIZE(m_SaveData));
\t// The beam is SF_BEAM_TEMPORARY and is discarded by the engine on load.
\tm_pBeam = nullptr;
\treturn result;
}''',
        "Grapple weapon persistent state save/restore",
    )
    text = replace_once(
        text,
        '''\tif( !m_pBeam )
\t{
\t\tm_pBeam = CBeam::BeamCreate( "sprites/tongue.spr", 16 );

\t\tm_pBeam->EntsInit( m_pTip->entindex(), m_pPlayer->entindex() );

\t\tm_pBeam->SetFlags( BEAM_FSOLID );

\t\tm_pBeam->SetBrightness( 100.0 );

\t\tm_pBeam->SetEndAttachment( 1 );

\t\tm_pBeam->pev->spawnflags |= SF_BEAM_TEMPORARY;
\t}''',
        '''\tCreateBeam();''',
        "Grapple effect uses shared beam creation helper",
    )
    text = replace_once(
        text,
        '''void CBarnacleGrapple::UpdateEffect()
{
#if !CLIENT_DLL
\tif( !m_pBeam || !m_pTip )
\t\tCreateEffect();
#endif
}''',
        '''#if !CLIENT_DLL
void CBarnacleGrapple::CreateBeam()
{
\tif (m_pBeam || !m_pTip || !m_pPlayer)
\t\treturn;

\tm_pBeam = CBeam::BeamCreate("sprites/tongue.spr", 16);
\tif (!m_pBeam)
\t\treturn;

\tm_pBeam->EntsInit(m_pTip->entindex(), m_pPlayer->entindex());
\tm_pBeam->SetFlags(BEAM_FSOLID);
\tm_pBeam->SetBrightness(100.0);
\tm_pBeam->SetEndAttachment(1);
\tm_pBeam->pev->spawnflags |= SF_BEAM_TEMPORARY;
}
#endif

void CBarnacleGrapple::UpdateEffect()
{
#if !CLIENT_DLL
\tif (!m_pTip)
\t{
\t\tCreateEffect();
\t\treturn;
\t}

\t// Recreate only the transient beam after restore; keep the restored tip
\t// and its grapple target/offset state intact.
\tif (!m_pBeam)
\t\tCreateBeam();
#endif
}''',
        "Grapple beam is recreated without replacing restored tip",
    )
    text = replace_once(
        text,
        '''\tUTIL_RemoveAndClean(m_pBeam);

\tif( m_pTip )''',
        '''\tUTIL_RemoveAndClean(m_pBeam);
\tm_pBeam = nullptr;

\tif( m_pTip )''',
        "Grapple beam pointer cleared after cleanup",
    )
    return text


def transform_grapple_tonguetip(text: str) -> str:
    return replace_once(
        text,
        "public:\n\tvoid Precache() override;",
        "public:\n\tint Save(CSave& save) override;\n\tint Restore(CRestore& restore) override;\n\tstatic TYPEDESCRIPTION m_SaveData[];\n\tvoid Precache() override;",
        "Grapple tip declares save/restore",
    )


def transform_displacerball(text: str) -> str:
    anchor = "\tvoid EXPORT BallTouch(CBaseEntity *pOther);\n"
    addition = """\tvoid EXPORT BallTouch(CBaseEntity *pOther);
\t// Gunmod triggers the Displacer Ball during the Gravity Gun stage-2 hold interaction.
\tfloat TouchGravGun(CBaseEntity* attacker, int stage) override
\t{
\t\tif (!attacker)
\t\t\treturn 0.0f;
\t\tpev->owner = attacker->edict();
\t\tif (stage == 2)
\t\t{
\t\t\tm_iGravUse = 1;
\t\t\tBallTouch(attacker);
\t\t}
\t\treturn 300.0f;
\t}
"""
    text = replace_once(text, anchor, addition, "Displacer Ball Gravity Gun interaction hook")
    text = replace_once(
        text,
        "int m_iBeams;",
        "int m_iBeams;\n\tint m_iGravUse;",
        "Displacer Ball Gravity Gun touch state",
    )
    return replace_once(
        text,
        "#define DISPLACERBALL_SPEED 500.0f",
        "#define DISPLACERBALL_SPEED 300.0f",
        "Displacer Ball projectile speed matches Gunmod",
    )


def transform_displacerball_cpp(text: str) -> str:
    # Restore Gunmod's green TE_BEAMFOLLOW smoke trail on the Displacer Ball.
    text = replace_once(
        text,
        "PrecacheEntityResourcesWithOwnVisual(spriteVisual);",
        'PrecacheEntityResourcesWithOwnVisual(spriteVisual);\n\tPRECACHE_MODEL("sprites/smoke.spr");',
        "Displacer Ball Gunmod smoke trail precache",
    )
    text = replace_once(
        text,
        "\tm_iBeams = 0;\n}",
        """\tm_iBeams = 0;

\tMESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
\t\tWRITE_BYTE(TE_BEAMFOLLOW);
\t\tWRITE_SHORT(entindex());
\t\tWRITE_SHORT(g_engfuncs.pfnModelIndex("sprites/smoke.spr"));
\t\tWRITE_BYTE(6);
\t\tWRITE_BYTE(4);
\t\tWRITE_BYTE(0);
\t\tWRITE_BYTE(224);
\t\tWRITE_BYTE(155);
\t\tWRITE_BYTE(255);
\tMESSAGE_END();
}""",
        "Displacer Ball Gunmod green smoke trail",
    )
    text = replace_once(
        text,
        "void CDisplacerBall::BallTouch(CBaseEntity *pOther)\n{\n\tpev->velocity = g_vecZero;",
        """void CDisplacerBall::BallTouch(CBaseEntity *pOther)
{
    // Do not collide with the launcher/owner unless this is the explicit
    // Gravity Gun stage-2 handoff.
    if (pev->owner && !m_iGravUse &&
        (ENT(pOther->pev) == pev->owner || ENT(pOther->pev) == VARS(pev->owner)->owner))
        return;
    m_iGravUse = 0;
\tpev->velocity = g_vecZero;""",
        "Displacer Ball owner collision and Gravity Gun handoff",
    )
    return text



def transform_shockbeam(text: str) -> str:
    anchor = "\tvoid Touch(CBaseEntity *pOther) override;\n"
    addition = """\tvoid Touch(CBaseEntity *pOther) override;
\tint m_iTrail;
\t// Gunmod lets the Gravity Gun redirect and throw the shock projectile.
\tfloat TouchGravGun(CBaseEntity* attacker, int stage) override
\t{
\t\tif (!attacker)
\t\t\treturn 0.0f;
\t\tpev->owner = attacker->edict();
\t\tif (stage == 2)
\t\t{
\t\t\tUTIL_MakeVectors(attacker->pev->v_angle + attacker->pev->punchangle);
\t\t\tVector target = UTIL_VecToAngles(gpGlobals->v_forward);
\t\t\tpev->angles.x = UTIL_AngleMod(pev->angles.x);
\t\t\tpev->angles.y = UTIL_AngleMod(pev->angles.y);
\t\t\tpev->angles.z = UTIL_AngleMod(pev->angles.z);
\t\t\ttarget.x = UTIL_AngleMod(target.x);
\t\t\ttarget.y = UTIL_AngleMod(target.y);
\t\t\ttarget.z = UTIL_AngleMod(target.z);
\t\t\tpev->avelocity.x = UTIL_AngleDiff(target.x, pev->angles.x) * 10;
\t\t\tpev->avelocity.y = UTIL_AngleDiff(target.y, pev->angles.y) * 10;
\t\t\tpev->avelocity.z = UTIL_AngleDiff(target.z, pev->angles.z) * 10;
\t\t}
\t\treturn 2000.0f;
\t}
"""
    text = replace_once(text, anchor, addition, "Shock Beam Gravity Gun redirect hook")
    return replace_once(
        text,
        "void SendMessages(CBaseEntity* pClient) override {\n\t\tSendProjectileTracer(pClient);\n\t}",
        "void SendMessages(CBaseEntity*) override {}",
        "Shock Beam original temporary trail needs no generic tracer resend",
    )


def transform_shockbeam_cpp(text: str) -> str:
    text = replace_once(
        text,
        '#include\t"shockbeam.h"\n',
        '#include\t"shockbeam.h"\n#include "shake.h"\n',
        "Shock Beam screen fade include",
    )
    text = replace_once(
        text,
        'PRECACHE_MODEL("models/shock_effect.mdl");',
        'PRECACHE_MODEL("models/shock_effect.mdl");\n\tm_iTrail = PRECACHE_MODEL("sprites/lgtning.spr");',
        "Shock Beam original trail sprite precache",
    )
    text = replace_once(
        text,
        '.RenderProps(kRenderTransAdd, Color3(255, 255, 255), 255, kRenderFxDistort);',
        '.RenderProps(kRenderTransAdd, Color3(255, 255, 255), 70, kRenderFxNoDissipation);',
        "Shock Beam original sprite transparency",
    )
    text = replace_once(
        text,
        '.Alpha(180)\n\t\t.BeamParams(60, 0, 10)\n\t\t.RenderColor(0, 253, 253)',
        '.Alpha(190)\n\t\t.BeamParams(30, 20, 20)\n\t\t.RenderColor(0, 255, 255)',
        "Shock Beam primary beam appearance",
    )
    text = replace_once(
        text,
        '.Alpha(180)\n\t\t.BeamParams(20, 30, 30)\n\t\t.RenderColor(255, 255, 157)',
        '.Alpha(190)\n\t\t.BeamParams(30, 65, 20)\n\t\t.RenderColor(255, 255, 173)',
        "Shock Beam noise beam appearance",
    )
    text = replace_once(
        text,
        '.Radius(80)\n\t\t.RenderColor(8, 253, 253)\n\t\t.Life(0.5f)\n\t\t.Decay(100.0f);',
        '.Radius(80)\n\t\t.RenderColor(0, 255, 255)\n\t\t.Life(1.0f)\n\t\t.Decay(100.0f);',
        "Shock Beam original dynamic light",
    )
    text = replace_once(
        text,
        'DamageInfo damageInfo = GetProjectileDirectDamageInfo();\n\t\tdamageInfo.damage *= 3.0f;\n\t\tdamageInfo.SetGibPolicy(GIB_ALWAYS);\n\t\t::RadiusDamage(pev->origin, pev, pevOwner ? pevOwner : pev, RadiusDamageInfo(damageInfo, 144) );',
        'DamageInfo damageInfo{100.0f, DMG_SHOCK};\n\t\tdamageInfo.SetGibPolicy(GIB_ALWAYS);\n\t\t::RadiusDamage(pev->origin, pev, pevOwner ? pevOwner : pev, RadiusDamageInfo(damageInfo, 150.0f) );',
        "Shock Beam underwater discharge damage and radius",
    )
    text = replace_once(
        text,
        'if (pMonster && pMonster->IsAlive())',
        'if (pMonster)',
        "Shock Beam glow shell on all monsters",
    )
    text = replace_once(
        text,
        '\tClearEffects();\n\tif (!pOther->pev->takedamage)',
        '\tClearEffects();\n\tif (pOther->IsPlayer())\n\t\tUTIL_ScreenFade(pOther, Vector(0, 200, 200), 0.3f, 0.3f, 255, FFADE_IN);\n\tif (!pOther->pev->takedamage)',
        "Shock Beam player hit screen fade",
    )
    text = replace_once(
        text,
        '\t\tconst int baseDecal = gDecals[DECAL_OPFOR_SCORCH1].index >= 0 ? DECAL_OPFOR_SCORCH1 : DECAL_SMALLSCORCH1;\n\t\tUTIL_DecalTrace(&tr, baseDecal + RANDOM_LONG(0, 2));',
        '\t\tUTIL_DecalTrace(&tr, DECAL_SMALLSCORCH1 + RANDOM_LONG(0, 2));',
        "Shock Beam original small scorch decals",
    )
    text = replace_once(
        text,
        '\t\tDamageInfo damageInfo = GetProjectileDirectDamageInfo();\n\t\tif (pMonster && !pMonster->IsAlive())\n\t\t{\n\t\t\tdamageInfo.type |= DMG_CLUB;\n\t\t}',
        '\t\tDamageInfo damageInfo = GetProjectileDirectDamageInfo();',
        "Shock Beam original direct-hit damage type",
    )
    text = replace_once(
        text,
        'DamageInfo damageInfo{0.0f, DMG_SHOCK};\n\tif (!FNullEnt(pev->owner) && (pev->owner->v.flags & FL_CLIENT))\n\t{\n\t\tif (g_pGameRules->IsMultiplayer())\n\t\t\tdamageInfo.damage = GetSkillValue("plr_shockroachm");\n\t\telse\n\t\t\tdamageInfo.damage = GetSkillValue("plr_shockroachs");\n\t}\n\telse\n\t{\n\t\tdamageInfo.damage = GetSkillValue("shockroach");\n\t}\n\treturn damageInfo;',
        'DamageInfo damageInfo{10.0f, DMG_ENERGYBEAM};\n\tdamageInfo.SetGibPolicy(GIB_ALWAYS);\n\treturn damageInfo;',
        "Shock Beam original 10-damage energy projectile",
    )
    text = replace_once(
        text,
        'm_pSprite->SetAttachment( edict(), 0 );',
        'm_pSprite->SetAttachment( edict(), 1 );',
        "Shock Beam original sprite attachment",
    )
    text = replace_once(
        text,
        '\tm_pNoise->pev->spawnflags |= SF_BEAM_TRANSIT;\n\t}\n}',
        '\tm_pNoise->pev->spawnflags |= SF_BEAM_TRANSIT;\n\t}\n\tMESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);\n\t\tWRITE_BYTE(TE_BEAMFOLLOW);\n\t\tWRITE_SHORT((entindex() & 0x0FFF) | ((2 & 0xF) << 12));\n\t\tWRITE_SHORT(m_iTrail);\n\t\tWRITE_BYTE(3);\n\t\tWRITE_BYTE(2);\n\t\tWRITE_BYTE(0);\n\t\tWRITE_BYTE(224);\n\t\tWRITE_BYTE(255);\n\t\tWRITE_BYTE(255);\n\tMESSAGE_END();\n}',
        "Shock Beam original TE_BEAMFOLLOW projectile trail",
    )
    text = replace_once(
        text,
        'LaunchAsProjectileImpl(SHOCKBEAM_SPEED, params);\n\tSetMyProjectileEffectFlags();',
        'LaunchAsProjectileImpl(SHOCKBEAM_SPEED, params);\n\tentvars_t* projectileOwner = VARS(pev->owner);\n\tif (projectileOwner)\n\t{\n\t\tVector aimAngles = projectileOwner->v_angle + projectileOwner->punchangle;\n\t\taimAngles.x = -aimAngles.x;\n\t\tpev->angles = aimAngles;\n\t}\n\tSetMyProjectileEffectFlags();',
        "Shock Beam original punch-angle projectile orientation",
    )
    return replace_once(
        text,
        '\tSendProjectileTracer();',
        '\t// Gunmod uses its original TE_BEAMFOLLOW trail instead of Featureful generic tracer packet.',
        "Shock Beam original projectile trail instead of generic tracer packet",
    )


def transform_shockrifle(text: str) -> str:
    text = replace_once(text, "int WeaponId() const override { return WEAPON_SHOCKRIFLE; }", "int WeaponId() const override { return WEAPON_SHOCKRIFLE; }\n\tbool UseDecrement() override { return false; }\n\tbool Deploy() override;\n\tvoid Holster() override;\n\tvoid PrimaryAttack() override;\n\tvoid SecondaryAttack() override;", "Shock Rifle server-authoritative prediction and complete weapon behavior adapters")
    text = replace_once(
        text,
        "#if FEATURE_OPFOR_WEAPON_SLOTS\n\tp->iSlot = 6;\n\tp->iPosition = 1;\n#else\n\tp->iSlot = 3;\n\tp->iPosition = 4;\n#endif",
        "p->iSlot = 4;\n\tp->iPosition = 4;\n\tp->iFlags = ITEM_FLAG_NOAUTOSWITCHEMPTY | ITEM_FLAG_NOAUTORELOAD;",
        "Shock Rifle Gunmod inventory slot",
    )
    text = replace_once(
        text,
        "bool CShockrifle::HandleAttackSubstitution(bool altMode)",
        """bool CShockrifle::Deploy()
{
    const bool result = CConfigurableWeapon::Deploy();
    if (result)
        m_flRechargeTime = gpGlobals->time + 1.0f;
    return result;
}

void CShockrifle::Holster()
{
#ifndef CLIENT_DLL
    MESSAGE_BEGIN(MSG_ONE, SVC_TEMPENTITY, NULL, m_pPlayer->pev);
        WRITE_BYTE(TE_KILLBEAM);
        WRITE_SHORT(m_pPlayer->entindex());
    MESSAGE_END();
#endif
    CConfigurableWeapon::Holster();
}

void CShockrifle::PrimaryAttack()
{
    Reload();
    if (m_pPlayer->m_rgAmmo[PrimaryAmmoIndex()] <= 0)
        return;

    // Gunmod recharges on its pre-existing 0.6-second schedule; firing does not restart it.
    const float rechargeTime = m_flRechargeTime;
    if (m_pPlayer->pev->waterlevel != WL_Eyes)
    {
#ifndef CLIENT_DLL
        MESSAGE_BEGIN(MSG_ONE, SVC_TEMPENTITY, NULL, m_pPlayer->pev);
            WRITE_BYTE(TE_KILLBEAM);
            WRITE_SHORT(m_pPlayer->entindex());
        MESSAGE_END();
#endif
    }
    CConfigurableWeapon::PrimaryAttack();
    m_flRechargeTime = rechargeTime;
}

void CShockrifle::SecondaryAttack()
{
    // Gunmod right-click plays an idle pose and applies a 3.3-second cooldown.
    SendWeaponAnim(SHOCK_IDLE1);
    m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + 3.3f;
    m_flTimeWeaponIdle = UTIL_WeaponTimeBase() + 3.3f;
}

bool CShockrifle::HandleAttackSubstitution(bool altMode)""",
        "Shock Rifle non-firing secondary action",
    )
    pairs = [
        ('params.worldModel = "models/w_shock_rifle.mdl";', 'params.worldModel = "models/w_shock.mdl";'),
        ("params.priority = 15;", "params.priority = 10;"),
        ("""params.idleAnims.main = WeaponParameters::IdleAnimArray{
		WeaponParameters::IdleAnim{SHOCK_IDLE3, 0.8f, 3.3f},
		WeaponParameters::IdleAnim{SHOCK_IDLE1, 0.2f, 3.3f}
	};""",
         """params.idleAnims.main = WeaponParameters::IdleAnimArray{
		WeaponParameters::IdleAnim{SHOCK_IDLE3, 1.0f, 3.3f}
	};"""),
        ('const float dmg = GetSkillValue("plr_shockroach_discharge_factor") * m_pPlayer->m_rgAmmo[PrimaryAmmoIndex()];',
         'const float dmg = 100.0f * m_pPlayer->m_rgAmmo[PrimaryAmmoIndex()];'),
        ("params.fire.projectileOffsetSide = 9.0f;", "params.fire.projectileOffsetSide = 12.0f;"),
        ("params.fire.projectileOffsetUp = -7.0f;", "params.fire.projectileOffsetUp = -12.0f;"),
        ("params.fire.projectileAdjustToCross = true;", "params.fire.projectileAdjustToCross = false;"),
        ("params.fire.projectileRespectPunchangle = true;", "params.fire.projectileRespectPunchangle = false;"),
        ("params.fire.cycleTime = bIsMultiplayer() ? 0.1f : 0.2f;", "params.fire.cycleTime = 0.33f;"),
        ("params.fire.autoAimDegree = AUTOAIM_10DEGREES;", "params.fire.autoAimDegree = 0.0f;"),
        ("params.recharge.interval = bIsMultiplayer() ? 0.25f : 0.5f;", "params.recharge.interval = 0.6f;"),
        ("params.recharge.delayAfterFire = 1.0f;", "params.recharge.delayAfterFire = 0.0f;"),
        ("params.secondaryFireType = SecondaryFireType::DISABLED;", "params.secondaryFireType = SecondaryFireType::ALTERNATIVE_FIRE;"),
        ("beamVisual.SetLife(0.08f);", "beamVisual.SetLife(1.5f);"),
        ("beamVisual.SetBeamWidth(1);", "beamVisual.SetBeamWidth(10);"),
        ("beamVisual.SetBeamNoise(75);", "beamVisual.SetBeamNoise(100);"),
        ("beamVisual.SetBeamScrollRate(30);", "beamVisual.SetBeamScrollRate(0);"),
        ("beamVisual.SetFramerate(10);", "beamVisual.SetFramerate(12);"),
        ("beamVisual.SetAlpha(190);", "beamVisual.SetAlpha(225);"),
        ("beamVisual.SetColor(Color3(0, 253, 253));", "beamVisual.SetColor(Color3(55, 255, 255));"),
        ("viewmodelBeam2.startAttachment = 1;", "viewmodelBeam2.visual = beamVisual;\n\tviewmodelBeam2.startAttachment = 1;"),
        ("viewmodelBeam3.startAttachment = 1;", "viewmodelBeam3.visual = beamVisual;\n\tviewmodelBeam3.startAttachment = 1;"),
    ]
    for index, (old, new) in enumerate(pairs):
        text = replace_once(text, old, new, f"Shock Rifle Gunmod parity parameter {index + 1}")
    return text


def transform_knife(text: str) -> str:
    text = replace_once(text, "int WeaponId() const override { return WEAPON_KNIFE; }", "int WeaponId() const override { return WEAPON_KNIFE; }\n\tbool UseDecrement() override { return false; }\n\tvoid PrimaryAttack() override;\n\tvoid SecondaryAttack() override;\n\tvoid EXPORT SwingAgainGunmod();", "Knife server-authoritative prediction and independent primary/secondary cooldowns")
    pairs = [
        ("p->iPosition = 2;", "p->iPosition = 1;"),
        ('params.fire.damageInfo.main.damage = ::GetSkillValueRange("plr_knife");',
         "params.fire.damageInfo.main.damage = 15.0f;"),
        ("params.fire.anims = {KNIFE_ATTACK1MISS, KNIFE_ATTACK2, KNIFE_ATTACK3};",
         "params.fire.anims = WeaponParameters::FireAnimArray{};"),
        ('params.fire.damageInfo.Materialize(true).damage = ::GetSkillValueRange("plr_knife_stab_base");',
         "params.fire.damageInfo.Materialize(true).damage = 40.0f;"),
        ('params.fire.damageChargedFactor.alt = ::GetSkillValueRange("plr_knife_stab_factor");',
         "params.fire.damageChargedFactor.alt = 0.0f;"),
        ('params.fire.damageChargedMax.alt = ::GetSkillValueRange("plr_knife_stab_max");',
         "params.fire.damageChargedMax.alt = 0.0f;"),
        ("params.fire.chargeEachFire.alt = true;", "params.fire.chargeEachFire.alt = false;"),
        ("params.fire.chargeDamage.alt = true;", "params.fire.chargeDamage.alt = false;"),
        ("params.fire.anims.alt = {KNIFE_STAB};", "params.fire.anims.alt = WeaponParameters::FireAnimArray{};"),
        ("params.fire.hitAnims.alt = WeaponParameters::FireAnimArray{};",
         "params.fire.hitAnims.alt = WeaponParameters::FireAnimArray{};"),
        ("params.fire.chargeAnims.alt = {KNIFE_CHARGE};",
         "params.fire.chargeAnims.alt = WeaponParameters::FireAnimArray{};"),
        ("params.fire.chargeTime.alt = 0.8f;", "params.fire.chargeTime.alt = 0.0f;"),
        ("params.fire.cycleTime.alt = 0.9f;", "params.fire.cycleTime.alt = 0.8f;"),
        ("params.fire.smackDelay.alt = 0.13f;", "params.fire.smackDelay.alt = 0.1f;"),
        ("params.fire.hitDecal.alt = false;", "params.fire.hitDecal.alt = true;"),
    ]
    for index, (old, new) in enumerate(pairs):
        text = replace_once(text, old, new, f"Knife Gunmod parity parameter {index + 1}")
    text = replace_once(
        text,
        "LINK_WEAPON_TO_CLASS(weapon_knife, CKnife)",
        """LINK_WEAPON_TO_CLASS(weapon_knife, CKnife)

void CKnife::PrimaryAttack()
{
    // Gunmod's slash only advances primary cooldown; the stab cooldown and
    // current idle timer remain independent of the slash.
    const float nextSecondaryAttack = m_flNextSecondaryAttack;
    const float timeWeaponIdle = m_flTimeWeaponIdle;
    m_swingIsAltAttack = false;
    if (!Swing(true))
    {
        const int swingIndex = m_iSwing++;
        SendWeaponAnim((swingIndex % 2) == 0 ? KNIFE_ATTACK2 : KNIFE_ATTACK3);
#ifndef CLIENT_DLL
        SetThink(&CKnife::SwingAgainGunmod);
        pev->nextthink = gpGlobals->time + 0.1f;
#endif
    }
    m_flNextSecondaryAttack = nextSecondaryAttack;
    m_flTimeWeaponIdle = timeWeaponIdle;
}

void CKnife::SwingAgainGunmod()
{
    const float nextSecondaryAttack = m_flNextSecondaryAttack;
    const float timeWeaponIdle = m_flTimeWeaponIdle;
    PlayWeaponSoundScript(MyParameters().fire.sound.Get(false));
    if (!Swing(false))
    {
        const int swingIndex = m_iSwing++;
        SendWeaponAnim((swingIndex % 2) == 0 ? KNIFE_ATTACK2 : KNIFE_ATTACK3);
    }
    m_flNextSecondaryAttack = nextSecondaryAttack;
    m_flTimeWeaponIdle = timeWeaponIdle;
}

void CKnife::SecondaryAttack()
{
    // Gunmod stab is a single trace: do not schedule SwingAgain, lock primary
    // fire, change the slash animation index, or replace the idle timer.
    const float nextPrimaryAttack = m_flNextPrimaryAttack;
    const float timeWeaponIdle = m_flTimeWeaponIdle;
    const int swingIndex = m_iSwing;
    m_swingIsAltAttack = true;
    Swing(true);
    SendWeaponAnim(KNIFE_ATTACK3);
    m_iSwing = swingIndex;
    m_flNextPrimaryAttack = nextPrimaryAttack;
    m_flTimeWeaponIdle = timeWeaponIdle;
    m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + 0.8f;
}""",
        "Knife original single-trace secondary attack timing",
    )
    return text


def transform_weapon_respawn(text: str) -> str:
    text = replace_once(
        text,
        '#include "weapons.h"\n',
        '#include "weapons.h"\n#include "gunmod_rules.h"\n#include "prop.h"\n',
        "weapons.cpp Gunmod toilet prop includes",
    )
    anchor = """\tif( time == 0 )
\t{
\t\tSetThink( &CBasePlayerWeapon::FallThink );
"""
    addition = """\tif( time == 0 )
\t{
\t\t// Original Gunmod's optional 1-in-201 toilet prop on weapon respawn.
\t\tif (GunmodRules_TolchockEnabled() && RANDOM_LONG(0, 200) == 0)
\t\t{
\t\t\tVector vecSrc = g_pGameRules->VecWeaponRespawnSpot(this);
\t\t\tvecSrc.z += 20;
\t\t\tCProp* toilet = GetClassPtr((CProp*)NULL);
\t\t\ttoilet->pev->spawnflags |= 96;
\t\t\ttoilet->pev->model = MAKE_STRING("models/xash/toilet.mdl");
\t\t\ttoilet->Spawn();
\t\t\ttoilet->pev->rendermode = 1;
\t\t\ttoilet->pev->renderamt = 255;
\t\t\ttoilet->pev->rendercolor = Vector(20, 20, 20);
\t\t\tUTIL_SetOrigin(toilet->pev, vecSrc);
\t\t\ttoilet->pev->angles = pev->angles;
\t\t\tDROP_TO_FLOOR(ENT(toilet->pev));
\t\t}
\t\tSetThink( &CBasePlayerWeapon::FallThink );
"""
    return replace_once(text, anchor, addition, "Gunmod toilet prop weapon respawn hook")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    targets = [
        (FEATUREFUL / "dlls" / "CMakeLists.txt", transform_cmake),
        (FEATUREFUL / "dlls" / "cbase.cpp", transform_cbase_save),
        (FEATUREFUL / "dlls" / "player.h", transform_player_header),
        (FEATUREFUL / "dlls" / "player.cpp", transform_player_cpp),
        (FEATUREFUL / "dlls" / "ggrenade.h", transform_ggrenade_header),
        (FEATUREFUL / "dlls" / "ggrenade.cpp", transform_ggrenade_cpp),
        (FEATUREFUL / "dlls" / "rpgrocket.h", transform_rpgrocket_header),
        (FEATUREFUL / "dlls" / "rpg.cpp", transform_rpg_cpp),
        (FEATUREFUL / "dlls" / "weapons.h", transform_weaponbox_header),
        (FEATUREFUL / "dlls" / "crossbow.cpp", transform_crossbow_cpp),
        (FEATUREFUL / "dlls" / "squeakgrenade.cpp", transform_squeakgrenade),
        (FEATUREFUL / "dlls" / "game.cpp", transform_game),
        (FEATUREFUL / "dlls" / "multiplay_gamerules.cpp", transform_multiplay),
        (FEATUREFUL / "dlls" / "m249.cpp", transform_m249),
        (FEATUREFUL / "dlls" / "displacer.cpp", transform_displacer),
        (FEATUREFUL / "dlls" / "displacerball.cpp", transform_displacerball_cpp),
        (FEATUREFUL / "dlls" / "grapple_tonguetip.h", transform_grapple_tonguetip),
        (FEATUREFUL / "dlls" / "grapple.cpp", transform_grapple),
        (FEATUREFUL / "dlls" / "displacerball.h", transform_displacerball),
        (FEATUREFUL / "dlls" / "shockbeam.h", transform_shockbeam),
        (FEATUREFUL / "dlls" / "shockbeam.cpp", transform_shockbeam_cpp),
        (FEATUREFUL / "dlls" / "shockrifle.cpp", transform_shockrifle),
        (FEATUREFUL / "dlls" / "knife.cpp", transform_knife),
        (FEATUREFUL / "dlls" / "weapons.cpp", transform_weapon_respawn),
        (FEATUREFUL / "dlls" / "h_battery.cpp", transform_mega_charge),
        (FEATUREFUL / "dlls" / "buttons.cpp", transform_teleport_button),
    ]
    for path, transform in targets:
        if not path.is_file():
            raise SystemExit(f"Required Featureful source is missing: {path}")
        original = path.read_text(encoding="utf-8-sig")
        updated = transform(original)
        if not args.check and updated != original:
            path.write_text(updated, encoding="utf-8")
        print(f"OK: {'validated' if args.check else 'applied'} {path.relative_to(FEATUREFUL)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
