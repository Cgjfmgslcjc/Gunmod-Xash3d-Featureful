#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

fail() { echo "ERROR: $*" >&2; exit 1; }
check_repo() {
  local path="$1" expected="$2" label="$3"
  [[ -d "$path/.git" || -f "$path/.git" ]] || fail "$label submodule is not initialized: $path"
  local actual
  actual="$(git -C "$path" rev-parse HEAD)"
  [[ "$actual" == "$expected" ]] || fail "$label pin mismatch: expected $expected, got $actual"
  echo "OK: $label @ $actual"
}

# These are coordinated 2026-12-05 source snapshots. Xash3D's Android
# Gradle versionName is the authoritative check for the 0.21 engine line.
check_repo upstream/xash3d-fwgs 3372becffbaa5ed0cf004c153a3b8f3eca9f3f42 "Xash3D FWGS 0.21"
check_repo upstream/halflife-featureful bd4ef3abccb37023c775439ba73fdcf44c5c1e66 "Featureful"
check_repo upstream/gunmod efc110d0e90d4dc3cebcfdcc3cdecc399cbdd7d1 "Gunmod"

# Validate every integration hunk against the exact pinned Featureful source.
if grep -q 'GUNMOD_PORT_ENABLE_GRAVGUN' upstream/halflife-featureful/dlls/CMakeLists.txt; then
  grep -Fq 'weapons[WEAPON_GRAVGUN] = true;' upstream/halflife-featureful/dlls/game.cpp || fail "Featureful integration patch is only partially applied"
  grep -Fq 'weapons[WEAPON_AR2] = true;' upstream/halflife-featureful/dlls/game.cpp || fail "Featureful AR2 registration is missing"
  for weapon in GRAPPLE M249 DISPLACER SHOCKRIFLE KNIFE; do
    grep -Fq "weapons[WEAPON_$weapon] = true;" upstream/halflife-featureful/dlls/game.cpp || fail "Featureful Gunmod-compatible weapon $weapon is not enabled"
  done
  echo "OK: Featureful Gunmod/AR2 integration patch is already applied"
else
  git -C upstream/halflife-featureful apply --check "$ROOT/patches/featureful/0001-enable-gunmod-prop.patch" || fail "Featureful integration patch does not apply cleanly"
  echo "OK: Featureful Gunmod/AR2 integration patch applies cleanly"
fi

# The Gate weapon patch is intentionally based on the preceding Gunmod patch.
# Validate the ordered patch series on a disposable copy of the pinned source.
PATCH_CHECK_DIR="$(mktemp -d)"
trap 'rm -rf "$PATCH_CHECK_DIR"' EXIT
git -C upstream/halflife-featureful archive HEAD | tar -x -C "$PATCH_CHECK_DIR"
git -C "$PATCH_CHECK_DIR" init -q
git -C "$PATCH_CHECK_DIR" apply "$ROOT/patches/featureful/0001-enable-gunmod-prop.patch" || fail "Featureful base integration patch failed in disposable patch check"
git -C "$PATCH_CHECK_DIR" apply "$ROOT/patches/featureful/0003-gate-of-babylon.patch" || fail "Gate of Babylon weapon registry patch failed in disposable patch check"
GUNMOD_FEATUREFUL_DIR="$PATCH_CHECK_DIR" python3 "$ROOT/scripts/apply-gunmod-rules.py" --check >/dev/null || fail "Featureful Gunmod source adapters, including Entity Tools save hooks, do not apply cleanly"
GUNMOD_FEATUREFUL_DIR="$PATCH_CHECK_DIR" python3 "$ROOT/scripts/apply-gunmod-rules.py" >/dev/null || fail "Featureful source adapters failed on the disposable patched SDK checkout"
# Verify the transformed Displacer values against the original Gunmod contract.
for check in \
  'p->iSlot = 3;' \
  'p->iPosition = 4;' \
  'params.initialAmmoAmount = 30;' \
  'params.fire.ammoPerFire = 20;' \
  'params.fire.ammoPerFire.alt = 30;' \
  'params.fire.delayAfterEmpty = 0.3f;' \
  'params.fire.cycleTime = 1.6f;' \
  'params.fire.cycleTime.alt = 4.0f;' \
  'params.playerAnimExt = "gauss";'; do
  grep -Fq "$check" "$PATCH_CHECK_DIR/dlls/displacer.cpp" || fail "Displacer Gunmod parity is missing: $check"
done
grep -Fq 'params.secondaryFireType = SecondaryFireType::ALTERNATIVE_FIRE;' "$PATCH_CHECK_DIR/dlls/displacer.cpp" || fail "Displacer alternate fire routing is missing"
grep -Fq '#define DISPLACERBALL_SPEED 300.0f' "$PATCH_CHECK_DIR/dlls/displacerball.h" || fail "Displacer Ball projectile speed does not match Gunmod's 300 units/second"
grep -Fq 'if (stage == 2)' "$PATCH_CHECK_DIR/dlls/displacerball.h" || fail "Displacer Ball must match Gunmod's stage-2 held interaction"

# Verify the transformed Grapple lifecycle and physics-prop behavior.
for check in \
  'DEFINE_FIELD(CBarnacleGrappleTip, m_GrappleType, FIELD_INTEGER)' \
  'DEFINE_FIELD(CBarnacleGrappleTip, m_bIsStuck, FIELD_BOOLEAN)' \
  'DEFINE_FIELD(CBarnacleGrappleTip, m_bMissed, FIELD_BOOLEAN)' \
  'DEFINE_FIELD(CBarnacleGrappleTip, m_hGrappleTarget, FIELD_EHANDLE)' \
  'DEFINE_FIELD(CBarnacleGrappleTip, m_vecOriginOffset, FIELD_VECTOR)' \
  'DEFINE_FIELD( CBarnacleGrapple, m_pTip, FIELD_CLASSPTR )' \
  'DEFINE_FIELD( CBarnacleGrapple, m_flShootTime, FIELD_TIME )' \
  'DEFINE_FIELD( CBarnacleGrapple, m_flDamageTime, FIELD_TIME )' \
  'DEFINE_FIELD( CBarnacleGrapple, m_bGrappling, FIELD_BOOLEAN )' \
  'DEFINE_FIELD( CBarnacleGrapple, m_bMissed, FIELD_BOOLEAN )' \
  'DEFINE_FIELD( CBarnacleGrapple, m_bMomentaryStuck, FIELD_BOOLEAN )'; do
  grep -Fq "$check" "$PATCH_CHECK_DIR/dlls/grapple.cpp" || fail "Grapple save state is missing: $check"
done
grep -Fq 'm_pBeam = nullptr;' "$PATCH_CHECK_DIR/dlls/grapple.cpp" || fail "Grapple restore must clear the temporary beam pointer"
grep -Fq 'void CBarnacleGrapple::CreateBeam()' "$PATCH_CHECK_DIR/dlls/grapple.cpp" || fail "Grapple beam recreation helper is missing"
grep -Fq 'CBarnacleGrappleTip::Save(CSave& save)' "$PATCH_CHECK_DIR/dlls/grapple.cpp" || fail "Grapple tip Save implementation is missing"
grep -Fq 'CBarnacleGrappleTip::Restore(CRestore& restore)' "$PATCH_CHECK_DIR/dlls/grapple.cpp" || fail "Grapple tip Restore implementation is missing"
grep -Fq 'GunmodGrappleTargetSize(pTarget)' "$PATCH_CHECK_DIR/dlls/grapple.cpp" || fail "Original Gunmod grapple target classifier is missing"
grep -Fq 'pTarget->SizeForGrapple()' "$PATCH_CHECK_DIR/dlls/grapple.cpp" || fail "Featureful configurable grapple target fallback is missing"
for target in monster_bloater monster_snark monster_rat monster_babycrab monster_cockroach monster_flyer_flock monster_headcrab monster_leech prop monster_satchel monster_tripmine grenade monster_alien_controller monster_alien_slave monster_barney monster_bullchicken monster_houndeye monster_human_assassin monster_human_grunt monster_scientist monster_zombie monster_alien_grunt monster_bigmomma monster_gargantua monster_grunt_repel monster_ichthyosaur monster_nihilanth monster_barnacle monster_sitting_scientist monster_tentacle ammo_spore; do
  grep -Fq "$target" "$PATCH_CHECK_DIR/dlls/grapple.cpp" || fail "Gunmod Grapple target class is missing: $target"
done
grep -Fq 'pTarget->IsPlayer() || !strcmp(STRING(pTarget->pev->classname), "prop")' "$PATCH_CHECK_DIR/dlls/grapple.cpp" || fail "Grapple dead player/prop target cleanup is missing"
grep -Fq 'weapons/bgrapple_cough.wav' "$PATCH_CHECK_DIR/dlls/grapple.cpp" || fail "Grapple prop-chew cough penalty is missing"
grep -Fq 'm_flNextPrimaryAttack = UTIL_WeaponTimeBase() + 4.5f;' "$PATCH_CHECK_DIR/dlls/grapple.cpp" || fail "Grapple prop-chew recovery cooldown is missing"
grep -Fq 'gpGlobals->v_up * -10.0;' "$PATCH_CHECK_DIR/dlls/grapple.cpp" || fail "Grapple tip muzzle offset does not match Gunmod"

# Verify Gravity Gun persistent state and transient effect cleanup.
for check in \
  'DEFINE_FIELD(CGravGun, m_flLastCmd, FIELD_TIME)' \
  'DEFINE_FIELD(CGravGun, m_iStage, FIELD_INTEGER)' \
  'DEFINE_FIELD(CGravGun, m_iGrabFailures, FIELD_INTEGER)' \
  'DEFINE_FIELD(CGravGun, m_hAimentEntity, FIELD_EHANDLE)' \
  'DEFINE_FIELD(CGravGun, m_flNextGravgunAttack, FIELD_TIME)' \
  'DEFINE_FIELD(CGravGun, m_fireMode, FIELD_INTEGER)' \
  'DEFINE_FIELD(CGravGun, m_deployed, FIELD_BOOLEAN)' \
  'DEFINE_FIELD(CGravGun, m_fPushSpeed, FIELD_FLOAT)'; do
  grep -Fq "$check" port/gunmod/gravgun.cpp || fail "Gravity Gun save state is missing: $check"
done
grep -Fq 'm_pBeam = nullptr;' port/gunmod/gravgun.cpp || fail "Gravity Gun restore must clear its beam pointer"
grep -Fq 'm_pNoise = nullptr;' port/gunmod/gravgun.cpp || fail "Gravity Gun restore must clear its noise pointer"
grep -Fq 'm_pSprite = nullptr;' port/gunmod/gravgun.cpp || fail "Gravity Gun restore must clear its sprite pointer"
grep -Fq 'DEFINE_FIELD( CBaseEntity, m_iGravGunOwner, FIELD_INTEGER )' scripts/apply-gunmod-rules.py || fail "Gravity Gun owner index is not persisted on CBaseEntity"

# Verify CProp ownership and timing state are part of its save table.
for check in \
  'DEFINE_FIELD( CProp, m_owner2, FIELD_EHANDLE )' \
  'DEFINE_FIELD( CProp, m_attacker, FIELD_EHANDLE )' \
  'DEFINE_FIELD( CProp, m_flNextAttack, FIELD_TIME )' \
  'DEFINE_FIELD( CProp, m_flRespawnTime, FIELD_FLOAT )' \
  'DEFINE_FIELD( CProp, m_flTouchTimer, FIELD_TIME )' \
  'DEFINE_FIELD( CProp, m_iTouchCounter, FIELD_INTEGER )'; do
  grep -Fq "$check" port/gunmod/prop.cpp || fail "Physics prop save state is missing: $check"
done

echo "OK: ordered Featureful Gunmod + Gate patches and Entity Tools source adapters apply cleanly"

[[ -f port/gunmod/enttools_dump.cpp && -f port/gunmod/enttools_dump.h ]] || fail "Gunmod ent_dump source/header is missing"
grep -Fq 'virtual int WriteEntVars' "$PATCH_CHECK_DIR/dlls/saverestore.h" || fail "Featureful CSave WriteEntVars virtual hook is missing"
grep -Fq 'virtual int WriteFields' "$PATCH_CHECK_DIR/dlls/saverestore.h" || fail "Featureful CSave WriteFields virtual hook is missing"
grep -Fq 'GunmodEntTools_ClientCommand(pEntity)' scripts/apply-gunmod-rules.py || fail "Player command dispatch for ent_dump is not registered"
grep -Fq 'GunmodEntTools_RegisterCVars();' scripts/apply-gunmod-rules.py || fail "Entity Tools enable cvar registration is missing"
grep -Fq 'mp_enttools_enable' port/gunmod/enttools_dump.cpp || fail "ent_dump enable cvar is missing"
grep -Fq 'transform_cbase_header' scripts/apply-gunmod-rules.py || fail "CBaseEntity Entity Tools metadata transform is missing"
grep -Fq 'm_iEntToolsState' scripts/apply-gunmod-rules.py || fail "Entity Tools state field is missing"
grep -Fq 'm_szEntToolsOwner' scripts/apply-gunmod-rules.py || fail "Entity Tools owner ID field is missing"
grep -Fq 'DEFINE_FIELD( CBaseEntity, m_iGravGunOwner, FIELD_INTEGER )' scripts/apply-gunmod-rules.py || fail "Gravity Gun held-entity owner save descriptor is missing"
grep -Fq 'DEFINE_FIELD( CBaseEntity, m_iEntToolsState, FIELD_INTEGER )' scripts/apply-gunmod-rules.py || fail "Entity Tools state save descriptor is missing"
grep -Fq 'DEFINE_ARRAY( CBaseEntity, m_szEntToolsOwner, FIELD_CHARACTER, 33 )' scripts/apply-gunmod-rules.py || fail "Entity Tools owner ID save descriptor is missing"
grep -Fq 'GunmodEntTools_ChangeOwner' port/gunmod/enttools_dump.cpp || fail "Entity Tools owner transfer helper is missing"
grep -Fq 'GunmodEntTools_RunGC' port/gunmod/enttools_dump.cpp || fail "Entity Tools temporary GC helper is missing"
grep -Fq 'GunmodEntTools_CanFireEntity' port/gunmod/enttools_dump.cpp || fail "Entity Tools ent_fire authorization policy helper is missing"
grep -Fq 'stricmp(command, "ent_create") == 0' port/gunmod/enttools_dump.cpp || fail "GameDLL ent_create command dispatch is missing"
grep -Fq 'stricmp(command, "ent_fire") == 0' port/gunmod/enttools_dump.cpp || fail "GameDLL ent_fire command dispatch is missing"
grep -Fq 'GunmodEntTools_CanFireEntity(entity, callerOwnerId' port/gunmod/enttools_dump.cpp || fail "ent_fire is not routed through the owner policy"
grep -Fq 'CVAR_REGISTER(&mp_enttools_maxfire)' port/gunmod/enttools_dump.cpp || fail "Entity Tools max-fire cvar is not registered"
grep -Fq 'CVAR_REGISTER(&mp_enttools_checkmodels)' port/gunmod/enttools_dump.cpp || fail "Entity Tools model-check cvar is not registered"
grep -Fq 'GunmodEntTools_SetOwner(entity, GUNMOD_ENTTOOLS_TEMPORARY, ownerId)' port/gunmod/enttools_dump.cpp || fail "ent_create automatic temporary ownership assignment is missing"
grep -Fq 'cvar_t mp_enttools_maxfire' port/gunmod/enttools_dump.cpp || fail "Entity Tools max-fire cvar is missing"
grep -Fq 'CVAR_REGISTER(&mp_enttools_checkowner)' port/gunmod/enttools_dump.cpp || fail "Entity Tools owner policy cvar is not registered"
grep -Fq 'CVAR_REGISTER(&mp_enttools_lockmapentities)' port/gunmod/enttools_dump.cpp || fail "Entity Tools map lock cvar is not registered"
grep -Fq 'CVAR_REGISTER(&mp_enttools_players)' port/gunmod/enttools_dump.cpp || fail "Entity Tools player target cvar is not registered"
grep -Fq 'CVAR_DEFINE_AUTO( sv_enttools_enable, "0"' upstream/xash3d-fwgs/engine/server/sv_main.c || fail "Pinned Xash3D native Entity Tools must remain disabled by default"
grep -Fq 'sv_enttools_enable.value > 0.0f' upstream/xash3d-fwgs/engine/server/sv_client.c || fail "Pinned Xash3D native Entity Tools dispatch gate changed"
grep -Fq 'GunmodEntTools_CanFireEntity' port/gunmod/enttools_dump.h || fail "Entity Tools ent_fire authorization API declaration is missing"
grep -Fq 'pfnAddServerCommand("ent_chown"' port/gunmod/enttools_dump.cpp || fail "ent_chown server command registration is missing"
grep -Fq 'pfnAddServerCommand("ent_rungc"' port/gunmod/enttools_dump.cpp || fail "ent_rungc server command registration is missing"
grep -Fq 'enttools_dump.cpp' scripts/apply-gunmod-rules.py || fail "ent_dump server source is not added to CMake"
grep -Fq 'include_directories("${GUNMOD_PORT_DIR}")' scripts/apply-gunmod-rules.py || fail "Gunmod server include directory is missing"
grep -Fq 'set(GUNMOD_PORT_DIR "${CMAKE_CURRENT_LIST_DIR}/../../../port/gunmod")' scripts/apply-gunmod-rules.py || fail "Gunmod server source path is not defined"
echo "OK: Gunmod ent_dump source, SDK virtual hooks, player dispatch and enable cvar are registered"

python3 scripts/apply-ar2-disintegration.py --check || fail "AR2 disintegration source adapter cannot apply cleanly"
echo "OK: AR2 disintegration source adapter is compatible with the pinned Featureful snapshot"
GUNMOD_FEATUREFUL_DIR="$PATCH_CHECK_DIR" python3 scripts/apply-gunmod-rules.py --check || fail "Gunmod spawn-rule adapter cannot apply cleanly"
echo "OK: Gunmod non-Co-op spawn-rule adapter is compatible with the pinned Featureful snapshot"

python3 scripts/apply-gunmod-assets.py --check || fail "Gunmod Android launcher PAK integration cannot apply cleanly"
echo "OK: Featureful Android launcher can mount the Gunmod extras.pak through Xash3D 0.21"

python3 scripts/package-gunmod-assets.py --check || fail "Pinned Gunmod Android asset archive is incomplete"
echo "OK: pinned Gunmod Android PAK source assets are complete"

ENGINE_GRADLE="upstream/xash3d-fwgs/android/app/build.gradle.kts"
[[ -f "$ENGINE_GRADLE" ]] || fail "Xash3D Android Gradle configuration is missing"
grep -Fq 'versionName = "0.21-" + getGitHash()' "$ENGINE_GRADLE" || fail "Pinned Xash3D source does not identify itself as the 0.21 engine line"

# Verify the engine/game-DLL enginefuncs table keeps the same slot order.
# The only naming difference is Featureful's legacy CheckParm alias.
python3 - <<'PY'
from pathlib import Path
import re

featureful = Path("upstream/halflife-featureful/engine/eiface.h").read_text()
xash = Path("upstream/xash3d-fwgs/engine/eiface.h").read_text()

def interface_versions(source):
    versions = re.findall(r"^#define\s+INTERFACE_VERSION\s+([0-9]+)", source, re.M)
    if not versions:
        raise SystemExit("Could not read INTERFACE_VERSION")
    return versions

def enginefunc_slots(source):
    match = re.search(
        r"typedef\s+struct\s+enginefuncs_s\s*\{([\s\S]*?)\}\s*enginefuncs_t\s*;",
        source,
    )
    if not match:
        raise SystemExit("Could not locate enginefuncs_t")
    slots = re.findall(r"\(\s*\*(\w+)\s*\)", match.group(1))
    return ["pfnCheckParm" if name == "CheckParm" else name for name in slots]

featureful_versions = interface_versions(featureful)
xash_versions = interface_versions(xash)
if featureful_versions != xash_versions or "140" not in featureful_versions:
    raise SystemExit(
        f"Featureful/Xash3D INTERFACE_VERSION mismatch: Featureful={featureful_versions}, Xash3D={xash_versions}"
    )
featureful_slots = enginefunc_slots(featureful)
xash_slots = enginefunc_slots(xash)
if featureful_slots != xash_slots:
    for index, (left, right) in enumerate(zip(featureful_slots, xash_slots)):
        if left != right:
            raise SystemExit(
                f"enginefuncs_t slot mismatch at {index}: Featureful={left}, Xash3D={right}"
            )
    raise SystemExit(
        f"enginefuncs_t slot count mismatch: Featureful={len(featureful_slots)}, Xash3D={len(xash_slots)}"
    )
print(f"OK: enginefuncs_t has {len(featureful_slots)} matching slots in the same order (INTERFACE_VERSION 140)")
PY

for path in \
  upstream/halflife-featureful/CMakeLists.txt \
  upstream/halflife-featureful/dlls/CMakeLists.txt \
  upstream/halflife-featureful/game_shared/dmg_types.h \
  upstream/halflife-featureful/dlls/game.cpp \
  upstream/halflife-featureful/dlls/game.h \
  upstream/halflife-featureful/dlls/combat.cpp \
  upstream/halflife-featureful/dlls/player.cpp \
  upstream/halflife-featureful/dlls/monsters.h \
  upstream/halflife-featureful/dlls/weapons.cpp \
  upstream/halflife-featureful/dlls/m249.cpp \
  upstream/halflife-featureful/dlls/displacerball.h \
  upstream/halflife-featureful/dlls/shockbeam.h \
  upstream/halflife-featureful/dlls/shockrifle.cpp \
  upstream/halflife-featureful/dlls/knife.cpp \
  upstream/halflife-featureful/dlls/ammunition.cpp \
  upstream/halflife-featureful/dlls/items.cpp \
  upstream/halflife-featureful/dlls/client.cpp \
  upstream/halflife-featureful/dlls/basemonster.h \
  upstream/halflife-featureful/dlls/player.h \
  upstream/halflife-featureful/dlls/weapons.h \
  upstream/halflife-featureful/dlls/ammunition.h \
  upstream/halflife-featureful/dlls/items.h \
  upstream/halflife-featureful/dlls/func_break.h \
  upstream/halflife-featureful/dlls/hornet.h \
  upstream/halflife-featureful/cl_dll/CMakeLists.txt \
  upstream/halflife-featureful/android/app/build.gradle \
  upstream/gunmod/dlls/gunmod.cpp \
  upstream/gunmod/dlls/gravgun.cpp \
  upstream/gunmod/dlls/ar2.cpp \
  upstream/gunmod/dlls/coop.cpp \
  upstream/gunmod/dlls/enttools.cpp \
  upstream/gunmod/android/pak
do
  [[ -e "$path" ]] || fail "Required upstream input is missing: $path"
done

[[ -f "upstream/halflife-featureful/freevgui/CMakeLists.txt" ]] || fail "Featureful nested freevgui submodule is missing; initialize Featureful recursively"

# Check the AR2's original mod-owned assets without copying or publishing them
# into this integration repository. Engine/base-game assets remain external.
for asset in \
  models/v_ar2.mdl \
  models/p_ar2.mdl \
  models/w_ar2.mdl \
  models/ar2grenade.mdl \
  models/combine_rifle_cartridge01.mdl \
  models/combine_rifle_ammo01.mdl \
  sprites/ar2.spr \
  sprites/weapon_ar2.txt \
  sound/ar2launch.wav \
  sound/ar2s1.wav \
  sound/ar2/ar2launch1.wav \
  sound/ar2/ar2launch2.wav \
  sound/ar2/ar2bounce1.wav \
  sound/ar2/ar2bounce2.wav \
  sound/ar2/ar2strike1.wav \
  sound/ar2/ar2strike2.wav \
  sound/ar2/ar2explosion.wav \
  sound/ar2/ar2gravgun.wav
do
  [[ -f "upstream/gunmod/android/pak/$asset" ]] || fail "Required original AR2 mod asset is missing: $asset"
done
echo "OK: original AR2 models, HUD metadata, sprite and sound assets are present"

# Guard the adapted source interfaces and Android CMake integration.
grep -q 'TakeDamageResult CProp::TakeDamage' port/gunmod/prop.cpp || fail "CProp is missing the Featureful DamageInfo adapter"
grep -q 'KilledResult CProp::Killed' port/gunmod/prop.cpp || fail "CProp is missing the Featureful KilledResult adapter"
grep -q 'WeaponId() const override { return WEAPON_GRAVGUN; }' port/gunmod/gravgun.cpp || fail "Gravity gun is missing its Featureful weapon ID"
grep -q 'UseDecrement() override { return false; }' port/gunmod/gravgun.cpp || fail "Gravity gun must remain server-authoritative"
[[ -f port/gunmod/ar2ball.h && -f port/gunmod/ar2ball.cpp ]] || fail "AR2 energy sphere source is missing"
[[ -f port/gunmod/ar2.cpp ]] || fail "AR2 weapon and ammo pickup source is missing"
[[ -f port/gunmod/gunmod_rules.cpp && -f port/gunmod/gunmod_rules.h ]] || fail "Gunmod weapon/ammo spawn-rule adapter is missing"
[[ -f port/gunmod/big_cock.cpp ]] || fail "Gunmod Big Cock weapon source is missing"
[[ -f port/gunmod/flying_crowbar.cpp ]] || fail "Gunmod flying crowbar entity source is missing"
[[ -f port/gunmod/bottle.cpp ]] || fail "Gunmod bottle entity source is missing"
grep -Fq 'bool m_bSitted;' scripts/apply-gunmod-rules.py || fail "Bottle sitting state is not added to CBasePlayer"
grep -Fq 'DEFINE_FIELD( CBasePlayer, m_bSitted, FIELD_BOOLEAN )' scripts/apply-gunmod-rules.py || fail "Bottle sitting state is not saved/restored"
grep -Fq 'LINK_ENTITY_TO_CLASS(flying_crowbar, CFlyingCrowbar)' port/gunmod/flying_crowbar.cpp || fail "Flying crowbar classname is not registered"
grep -Fq 'TouchGravGun(CBaseEntity* attacker, int stage) override' port/gunmod/flying_crowbar.cpp || fail "Flying crowbar Gravity Gun interaction is missing"
grep -Fq 'DamageInfo(pev->dmg, DMG_GIB_CORPSE)' port/gunmod/flying_crowbar.cpp || fail "Flying crowbar does not use Featureful-compatible gib damage flags"
grep -Fq 'LINK_WEAPON_TO_CLASS(weapon_ar2, CAR2)' port/gunmod/ar2.cpp || fail "AR2 weapon classname is not registered"
grep -Fq 'WeaponId() const override { return WEAPON_AR2; }' port/gunmod/ar2.cpp || fail "AR2 weapon ID adapter is missing"
grep -Fq 'params.ammoName = "AR2";' port/gunmod/ar2.cpp || fail "AR2 primary ammo name is missing"
grep -Fq 'params.secondaryAmmoName = "AR2grenades";' port/gunmod/ar2.cpp || fail "AR2 secondary ammo name is missing"
grep -Fq 'FireBulletsPlayer(' port/gunmod/ar2.cpp || fail "AR2 five-pellet primary fire is missing"
grep -Fq 'static constexpr int AR2_BEAM_FLAG_SINE = 0x10;' port/gunmod/ar2.cpp || fail "AR2 sine beam render flag is not adapted to Featureful"
! grep -Fq 'BEAM_FSINE' port/gunmod/ar2.cpp || fail "AR2 uses an unavailable legacy beam flag"
grep -Fq 'enum gravgun_anim_e' port/gunmod/gravgun.cpp || fail "Gravity-gun animation enum still conflicts with Featureful gauss_e"
! grep -Eq '(^|[^A-Za-z_])(BOOL|TRUE|FALSE)([^A-Za-z_]|$)' port/gunmod/gravgun.cpp port/gunmod/prop.cpp port/gunmod/prop.h || fail "Legacy BOOL/TRUE/FALSE types remain in adapted physics sources"
grep -Fq 'pOther->TraceAttack(pev, pevOwner, DamageInfo(dmg, DMG_CLUB)' port/gunmod/prop.cpp || fail "Prop melee trace attack does not use Featureful DamageInfo signature"
grep -Fq 'CAR2Ball::Shoot(m_pPlayer, source, forward * 1600.0f, 5.0f)' port/gunmod/ar2.cpp || fail "AR2 secondary fire does not launch its energy sphere"
grep -Fq 'LINK_ENTITY_TO_CLASS(ammo_ar2, CAR2Ammo)' port/gunmod/ar2.cpp || fail "AR2 primary ammo pickup is not registered"
grep -Fq 'LINK_ENTITY_TO_CLASS(ammo_ar2_altfire, CAR2AltAmmo)' port/gunmod/ar2.cpp || fail "AR2 energy-ball ammo pickup is not registered"
grep -Fq 'UTIL_PrecacheOther( "ar2grenade" );' patches/featureful/0001-enable-gunmod-prop.patch || fail "AR2 energy sphere is not precached during world initialization"
grep -Fq 'const bool disintegrate = FBitSet(m_bitsDamageType, DMG_DISINTEGRATE);' patches/featureful/0002-ar2-disintegration.patch || fail "AR2 disintegration flag is not propagated into corpse gib handling"
grep -Fq 'pGib->pev->renderfx = kRenderFxGlowShell;' patches/featureful/0002-ar2-disintegration.patch || fail "AR2 disintegration gib glow/fade effect is missing"
grep -Fq '!(m_bitsDamageType & DMG_DISINTEGRATE)' patches/featureful/0002-ar2-disintegration.patch || fail "AR2 disintegration death handling is missing from player item packing"
grep -Fq 'g_AmmoRegistry.Register("AR2", 120);' patches/featureful/0001-enable-gunmod-prop.patch || fail "AR2 primary ammo carry limit must match the original Gunmod limit of 120 rounds"
grep -Fq 'g_AmmoRegistry.Register("AR2grenades", 3);' patches/featureful/0001-enable-gunmod-prop.patch || fail "AR2 secondary ammo is not registered in Featureful"
grep -Fq 'WEAPON_AR2' patches/featureful/0001-enable-gunmod-prop.patch || fail "AR2 weapon ID is not reserved in Featureful"
grep -Fq 'WeaponNameAndId("ar2", WEAPON_AR2)' patches/featureful/0001-enable-gunmod-prop.patch || fail "AR2 weapon feature name is not registered"
grep -Fq 'weapons[WEAPON_AR2] = true;' patches/featureful/0001-enable-gunmod-prop.patch || fail "AR2 is not enabled by default"
grep -Fq '#define WEAPON_BIG_COCK' patches/featureful/0001-enable-gunmod-prop.patch || fail "Big Cock weapon ID is not reserved"
grep -Fq 'WeaponNameAndId("big_cock", WEAPON_BIG_COCK)' patches/featureful/0001-enable-gunmod-prop.patch || fail "Big Cock is not registered in Featureful's weapon feature list"
grep -Fq 'LINK_WEAPON_TO_CLASS(weapon_big_cock, CBigCock)' port/gunmod/big_cock.cpp || fail "Big Cock classname is not registered"
grep -Fq 'params.fire.damageInfo.Materialize(true).damage = 25.0f;' port/gunmod/big_cock.cpp || fail "Big Cock alternate-fire damage is not adapted to Featureful optional damage storage"
grep -Fq 'return m_bFiring ? 2 : CConfigurableWeapon::ViewModelBody();' port/gunmod/big_cock.cpp || fail "Big Cock fire event must use Gunmod's body-2 firing animation without changing deploy/reload body"
grep -Fq 'params.fire.shellOffsetForward = 20;' port/gunmod/big_cock.cpp || fail "Big Cock client shell ejection forward offset must match Gunmod's glock event"
grep -Fq 'params.fire.shellOffsetSide = 4;' port/gunmod/big_cock.cpp || fail "Big Cock client shell ejection side offset must match Gunmod's glock event"
grep -Fq 'params.fire.clientPunchPitch = -2.0f;' port/gunmod/big_cock.cpp || fail "Big Cock client fire event must preserve Gunmod's -2 degree pitch punch"
grep -Fq 'def transform_big_cock_client_tracers(text: str) -> str:' scripts/apply-gunmod-rules.py || fail "Big Cock client/server tracer separation transform is missing"
grep -Fq 'const int clientTracerFreq = weaponId == WEAPON_BIG_COCK ? 0 : fire.tracerFreq.Get(altMode);' scripts/apply-gunmod-rules.py || fail "Big Cock client event must not duplicate Gunmod's server-side tracer stream"
grep -Fq 'g_modFeatures.SetMaxAmmo("9mm", 1250);' port/gunmod/gunmod_rules.cpp || fail "Big Cock five-times 9mm carry capacity is missing"
grep -Fq 'GunmodRules_TolchockEnabled()' port/gunmod/gunmod_rules.cpp || fail "mp_tolchock state accessor is missing"
grep -Fq 'GunmodRules_CustomWeaponsEnabled()' port/gunmod/gunmod_rules.cpp || fail "mp_gunmod state accessor is missing"
grep -Fq 'def transform_squeakgrenade' scripts/apply-gunmod-rules.py || fail "Snark Gravity Gun interaction adapter is missing"
grep -Fq 'm_flDie = gpGlobals->time + 30.0f;' scripts/apply-gunmod-rules.py || fail "Snark owner/lifetime reset is missing"
grep -Fq 'squeakgrenade.cpp", transform_squeakgrenade' scripts/apply-gunmod-rules.py || fail "Snark interaction adapter is not applied"
grep -Fq 'def transform_ggrenade_header' scripts/apply-gunmod-rules.py || fail "Grenade Gravity Gun owner hook is missing"
grep -Fq 'def transform_rpgrocket_header' scripts/apply-gunmod-rules.py || fail "RPG rocket Gravity Gun override is missing"
grep -Fq 'def transform_weaponbox_header' scripts/apply-gunmod-rules.py || fail "Weapon box Gravity Gun interaction is missing"
grep -Fq 'def transform_crossbow_cpp' scripts/apply-gunmod-rules.py || fail "Crossbow bolt Gravity Gun interaction is missing"
grep -Fq 'return 1000.0f;' scripts/apply-gunmod-rules.py || fail "Grenade/RPG Gravity Gun throw speed is missing"
grep -Fq 'return 2000.0f;' scripts/apply-gunmod-rules.py || fail "Crossbow bolt Gravity Gun throw speed is missing"
grep -Fq 'cvar_t mp_gravgun_players = {"mp_gravgun_players", "0", FCVAR_SERVER};' port/gunmod/gunmod_rules.cpp || fail "Gravity Gun player interaction cvar is missing"
grep -Fq 'CVAR_REGISTER(&mp_gravgun_players);' port/gunmod/gunmod_rules.cpp || fail "Gravity Gun player interaction cvar is not registered"
grep -Fq 'CVAR_GET_FLOAT("mp_gravgun_players")' patches/featureful/0001-enable-gunmod-prop.patch || fail "Player Gravity Gun hook is not wired to mp_gravgun_players"
grep -Fq 'cvar_t mp_semclip = {"mp_semclip", "0", FCVAR_SERVER};' port/gunmod/gunmod_rules.cpp || fail "Player semiclipping cvar is missing"
grep -Fq 'CVAR_REGISTER(&mp_semclip);' port/gunmod/gunmod_rules.cpp || fail "Player semiclipping cvar is not registered"
grep -Fq 'cvar_t mp_unduck = {"mp_unduck", "0", FCVAR_SERVER};' port/gunmod/gunmod_rules.cpp || fail "Player stuck-crouch cvar is missing"
grep -Fq 'CVAR_REGISTER(&mp_unduck);' port/gunmod/gunmod_rules.cpp || fail "Player stuck-crouch cvar is not registered"
grep -Fq 'def transform_mega_charge' scripts/apply-gunmod-rules.py || fail "Gunmod func_megacharge adapter is missing"
grep -Fq 'transform_mega_charge),' scripts/apply-gunmod-rules.py || fail "Gunmod func_megacharge adapter is not applied"
grep -Fq 'LINK_ENTITY_TO_CLASS(func_megacharge, CMegaCharge)' scripts/apply-gunmod-rules.py || fail "Gunmod func_megacharge registration is missing"
grep -Fq 'def transform_teleport_button' scripts/apply-gunmod-rules.py || fail "Gunmod func_teleport_button adapter is missing"
grep -Fq 'transform_teleport_button),' scripts/apply-gunmod-rules.py || fail "Gunmod func_teleport_button adapter is not applied"
grep -Fq 'LINK_ENTITY_TO_CLASS(func_teleport_button, CBaseTeleportButton)' scripts/apply-gunmod-rules.py || fail "Gunmod func_teleport_button registration is missing"
grep -Fq 'UTIL_CleanSpawnPoint(destination, 50.0f);' scripts/apply-gunmod-rules.py || fail "Teleport button spawn-point cleanup is missing"
grep -Fq 'mp_semclip' scripts/apply-gunmod-rules.py || fail "Player semiclipping behavior transform is missing"
grep -Fq 'mp_unduck' scripts/apply-gunmod-rules.py || fail "Player stuck-crouch behavior transform is missing"
grep -Fq 'Touch(CBaseEntity* pOther) override' scripts/apply-gunmod-rules.py || fail "Player semiclipping touch override is missing"
grep -Fq '#ifndef CLIENT_DLL\n\tvoid Touch(CBaseEntity* pOther) override' scripts/apply-gunmod-rules.py || fail "Player semiclipping Touch override must remain server-only"
grep -Fq 'case WEAPON_BIG_COCK:' scripts/apply-gunmod-rules.py || fail "mp_gunmod custom weapon availability gate is missing"
grep -Fq 'case WEAPON_GATEOFBABYLON:' scripts/apply-gunmod-rules.py || fail "Gate of Babylon is not controlled by mp_gunmod"
grep -Fq '#define WEAPON_GATEOFBABYLON' patches/featureful/0003-gate-of-babylon.patch || fail "Gate of Babylon weapon ID patch is missing"
grep -Fq 'WeaponNameAndId("gateofbabylon", WEAPON_GATEOFBABYLON)' patches/featureful/0003-gate-of-babylon.patch || fail "Gate of Babylon is missing from Featureful weapon allow-list"
grep -Fq 'weapons[WEAPON_GATEOFBABYLON] = true;' patches/featureful/0003-gate-of-babylon.patch || fail "Gate of Babylon is not enabled by default"
[[ -f port/gunmod/gateofbabylon.cpp ]] || fail "Gate of Babylon server source is missing"
grep -Fq 'LINK_WEAPON_TO_CLASS(weapon_gateofbabylon, CGateOfBabylon)' port/gunmod/gateofbabylon.cpp || fail "Gate of Babylon weapon classname is not registered"
grep -Fq 'LINK_ENTITY_TO_CLASS(gateofbabylon_spawner, CGateOfBabylonSpawner)' port/gunmod/gateofbabylon.cpp || fail "Gate of Babylon portal entity is not registered"
grep -Fq 'LINK_ENTITY_TO_CLASS(gateofbabylon_bolt, CGateOfBabylonBolt)' port/gunmod/gateofbabylon.cpp || fail "Gate of Babylon bolt entity is not registered"
grep -Fq 'constexpr int MAX_GOB_SPAWNERS = 7;' port/gunmod/gateofbabylon.cpp || fail "Gate of Babylon seven-portal limit is missing"
grep -Fq 'bool UseDecrement() override { return false; }' port/gunmod/gateofbabylon.cpp || fail "Gate of Babylon must remain server-authoritative"
grep -Fq 'TouchGravGun(CBaseEntity* attacker, int stage) override' port/gunmod/gateofbabylon.cpp || fail "Gate bolt Gravity Gun release hook is missing"
grep -Fq 'GetSkillValue("plr_xbow_bolt_client")' port/gunmod/gateofbabylon.cpp || fail "Gate player damage does not use Featureful skill keys"
grep -Fq 'GetSkillValue("plr_xbow_bolt_monster")' port/gunmod/gateofbabylon.cpp || fail "Gate monster damage does not use Featureful skill keys"
grep -Fq 'damageInfo.SetGibPolicy(GIB_ALWAYS)' port/gunmod/gateofbabylon.cpp || fail "Gate bolt damage does not use Featureful gib policy"
grep -Fq 'DecalSmack(trace);' port/gunmod/gateofbabylon.cpp || fail "Gate bolt impact decal does not use Featureful's melee decal API"
grep -Fq 'pev->movetype = MOVETYPE_COMPOUND;' port/gunmod/gateofbabylon.cpp || fail "Gate bolts do not attach to moving brushes using Featureful MoveWith"
grep -Fq 'pev->aiment = other->edict();' port/gunmod/gateofbabylon.cpp || fail "Gate moving-brush parent entity is not assigned"
grep -Fq 'const float threshold = weapon ? 16.0f * weapon->pev->scale : 0.0f;' port/gunmod/gateofbabylon.cpp || fail "Gate portal spacing must use the owning weapon scale like Gunmod"
grep -Fq 'fabs(m_vecOffset.x - other->m_vecOffset.x) < threshold ||' port/gunmod/gateofbabylon.cpp || fail "Gate portal placement must preserve Gunmod's either-axis overlap rejection"
grep -Fq 'fabs(m_vecOffset.y - other->m_vecOffset.y) < threshold;' port/gunmod/gateofbabylon.cpp || fail "Gate portal placement Y-axis overlap check is missing"
! grep -Eq 'gSkillData|DMG_ALWAYSGIB|gPhysicsInterfaceInitialized|m_pActiveItem->m_iId' port/gunmod/gateofbabylon.cpp || fail "Legacy Gate API references remain in the Featureful adapter"
grep -Fq 'IMPLEMENT_SAVERESTORE(CGateOfBabylon, CBasePlayerWeapon)' port/gunmod/gateofbabylon.cpp || fail "Gate weapon save/restore registration is missing"
grep -Fq '"${GUNMOD_PORT_DIR}/gateofbabylon.cpp"' scripts/apply-gunmod-rules.py || fail "Gate source is not part of the optional server target"
grep -Fq 'GunmodRules_TolchockEnabled()' scripts/apply-gunmod-rules.py || fail "mp_tolchock toilet respawn hook is missing"
grep -Fq '#include "game.h"' port/gunmod/big_cock.cpp || fail "Big Cock ammo pickup lacks Featureful mod feature declarations"
for weapon in GRAPPLE M249 DISPLACER SHOCKRIFLE KNIFE; do
  grep -Fq "weapons[WEAPON_$weapon] = true;" patches/featureful/0001-enable-gunmod-prop.patch || fail "Featureful Gunmod-compatible weapon $weapon is not enabled by the integration patch"
done
grep -Fq '${GUNMOD_PORT_DIR}/ar2.cpp' patches/featureful/0001-enable-gunmod-prop.patch || fail "AR2 weapon source is not included in the Featureful server target"
grep -Fq 'LINK_ENTITY_TO_CLASS(ar2grenade, CAR2Ball)' port/gunmod/ar2ball.cpp || fail "AR2 energy sphere entity classname is not registered"
grep -Fq 'float TouchGravGun(CBaseEntity* attacker, int stage) override;' port/gunmod/ar2ball.h || fail "AR2 energy sphere is missing Gravity Gun integration"
grep -Fq 'DEFINE_FIELD(CAR2Ball, m_flFuseTime, FIELD_TIME)' port/gunmod/ar2ball.cpp || fail "AR2 energy sphere fuse is not save/restored"
! grep -Fq 'ball->Spawn();' port/gunmod/ar2ball.cpp || fail "AR2 energy sphere must not double-spawn after Featureful Create()"
grep -Fq '#define DMG_DISINTEGRATE' patches/featureful/0001-enable-gunmod-prop.patch || fail "AR2 disintegration damage flag is not allocated in the shared damage types"
grep -Fq '1 << 11' patches/featureful/0001-enable-gunmod-prop.patch || fail "AR2 disintegration flag must not overlap Featureful time-based damage bits"
grep -Fq 'RadiusDamageInfo(DamageInfo(30.0f, DMG_SHOCK), 200.0f)' port/gunmod/ar2ball.cpp || fail "AR2 outer blast damage band is missing"
grep -Fq 'RadiusDamageInfo(DamageInfo(200.0f, DMG_SHOCK), 30.0f)' port/gunmod/ar2ball.cpp || fail "AR2 inner blast damage band is missing"
! grep -Fq 'CSoundEnt::InsertSound' port/gunmod/ar2ball.cpp || fail "AR2 ball must use Featureful's InsertAISound API"
grep -Fq '"${GUNMOD_PORT_DIR}/ar2ball.cpp"' patches/featureful/0001-enable-gunmod-prop.patch || fail "AR2 energy sphere is not included in the Featureful server target"
grep -Fq 'm_flNextGravgunAttack = gpGlobals->time + 0.5;' port/gunmod/gravgun.cpp || fail "Gravity-gun attack cooldown assignment is missing"
grep -Fq 'g_engfuncs.pfnAngleVectors(rgflVecIn, NULL, NULL, rgflVecOut);' port/gunmod/prop.cpp || fail "Prop up-vector calculation is incorrect"
python3 - <<'PY'
from pathlib import Path

source = Path("port/gunmod/prop.h").read_text()
start = source.index("float TouchGravGun(")
end = source.index("\n\tvoid CheckRotate", start)
hook = source[start:end]
expected = """if( !m_owner2 && m_attacker && ( pev->velocity.Length() < 400) )
\t\t{
\t\t\tm_attacker = attacker;
\t\t\treturn speed;
\t\t}"""
if expected not in hook:
    raise SystemExit("CProp gravity-gun ownership transfer must be conditional")
if hook.index("if( ( stage == 2 ) && ( m_attacker == attacker ) )") < hook.index(expected):
    raise SystemExit("CProp stage-2 ownership path is not reachable after the transfer check")
print("OK: gravity-gun cooldown, prop up-vector, and prop ownership regression checks")

gravgun = Path("port/gunmod/gravgun.cpp").read_text()
holster_start = gravgun.index("void CGravGun::Holster()")
holster_end = gravgun.index("bool CGravGun::GetItemInfo", holster_start)
holster = gravgun[holster_start:holster_end]
if "m_hAimentEntity->m_iGravGunOwner = 0;" not in holster:
    raise SystemExit("Holster must clear the grabbed entity's owner marker")
print("OK: holster clears grabbed-entity ownership")
PY
grep -q 'GUNMOD_PORT_ENABLE_GRAVGUN' patches/featureful/0001-enable-gunmod-prop.patch || fail "Android CMake integration patch is missing"
grep -Fq 'WeaponNameAndId("gravgun", WEAPON_GRAVGUN)' patches/featureful/0001-enable-gunmod-prop.patch || fail "Gravity gun is missing from Featureful weapon feature names"
grep -Fq 'weapons[WEAPON_GRAVGUN] = true;' patches/featureful/0001-enable-gunmod-prop.patch || fail "Gravity gun is not enabled by default in the Featureful mod integration"
grep -Fq 'diff --git a/dlls/game.cpp b/dlls/game.cpp' patches/featureful/0001-enable-gunmod-prop.patch || fail "Featureful game feature registry patch is missing"
for hook in 'diff --git a/dlls/weapons.cpp b/dlls/weapons.cpp' 'diff --git a/dlls/ammunition.cpp b/dlls/ammunition.cpp' 'diff --git a/dlls/items.cpp b/dlls/items.cpp' 'diff --git a/dlls/basemonster.h b/dlls/basemonster.h' 'diff --git a/dlls/player.h b/dlls/player.h' 'diff --git a/dlls/client.cpp b/dlls/client.cpp' 'diff --git a/dlls/func_break.h b/dlls/func_break.h' 'diff --git a/dlls/hornet.h b/dlls/hornet.h'; do
  grep -Fq "$hook" patches/featureful/0001-enable-gunmod-prop.patch || fail "Gravity-gun pickup hook patch is missing: $hook"
done
grep -Fq 'CVAR_REGISTER( &mp_gravgun_players );' patches/featureful/0001-enable-gunmod-prop.patch || fail "Optional player-grabbing cvar is not registered"
grep -Fq 'cvar_t mp_gravgun_players = {"mp_gravgun_players", "0", FCVAR_SERVER};' patches/featureful/0001-enable-gunmod-prop.patch || fail "Player-grabbing cvar must remain server-only and disabled by default"
grep -Fq 'CVAR_GET_FLOAT("mp_gravgun_players")' patches/featureful/0001-enable-gunmod-prop.patch || fail "Player-grabbing cvar is not used by the player hook"
grep -Fq 'pev->owner != attacker->edict()' patches/featureful/0001-enable-gunmod-prop.patch || fail "Hornet damage scaling is not guarded against repeated grab stages"
grep -Fq 'FBitSet(pev->flags, FL_KILLME)' patches/featureful/0001-enable-gunmod-prop.patch || fail "Pickup hooks must not override an entity removal triggered by collection"
grep -Fq 'int m_iGravGunOwner{0};' patches/featureful/0001-enable-gunmod-prop.patch || fail "Transient grabbed-entity owner state is missing"
grep -Fq 'g_engfuncs.pfnGetPlayerStats(host, &ping, &loss);' patches/featureful/0001-enable-gunmod-prop.patch || fail "Grabbed-entity client prediction compensation is missing"
grep -Fq 'ent->m_iGravGunOwner = ENTINDEX( m_pPlayer->edict() );' port/gunmod/gravgun.cpp || fail "Gravity gun does not mark the locally grabbed entity"
grep -Fq 'int SizeForGrapple() override { return GRAPPLE_SMALL; }' port/gunmod/prop.h || fail "Gunmod physics props must remain valid small Grapple targets"
grep -Fq 'virtual void PropRespawn();' port/gunmod/prop.h || fail "CProp respawn must dispatch to specialized prop classes"
grep -Fq 'void PropRespawn() override' port/gunmod/bottle.cpp || fail "Bottle respawn must restore its dedicated BottleTouch callback"

grep -Fq 'GunmodRules_RegisterCVars();' scripts/apply-gunmod-rules.py || fail "Gunmod spawn rules are not registered during GameDLLInit"
grep -Fq 'mp_allow_weapon' port/gunmod/gunmod_rules.cpp || fail "Gunmod weapon allow-list command is missing"
grep -Fq 'mp_allow_ammo' port/gunmod/gunmod_rules.cpp || fail "Gunmod ammo allow-list command is missing"
grep -Fq '{"weapon_glock", "weapon_9mmhandgun", true}' port/gunmod/gunmod_rules.cpp || fail "Gunmod Glock classname is not mapped to Featureful's handgun classname"
grep -Fq '{"weapon_python", "weapon_357", false}' port/gunmod/gunmod_rules.cpp || fail "Gunmod Python classname is not mapped to Featureful's .357 classname"
grep -Fq '{"weapon_mp5", "weapon_9mmAR", false}' port/gunmod/gunmod_rules.cpp || fail "Gunmod MP5 classname is not mapped to Featureful's 9mmAR classname"
grep -Fq 'GunmodRules_GiveSpawnLoadout(pPlayer);' scripts/apply-gunmod-rules.py || fail "Gunmod non-Co-op spawn loadout hook is missing"
grep -Fq 'params.initialAmmoAmount = 100;' scripts/apply-gunmod-rules.py || fail "M249 Gunmod starting ammo adaptation is missing"
grep -Fq 'params.fire.bulletCount = 4;' scripts/apply-gunmod-rules.py || fail "M249 four-pellet firing adaptation is missing"
grep -Fq 'params.fire.damageInfo.main.damage = 3.0f;' scripts/apply-gunmod-rules.py || fail "M249 per-bullet damage adaptation is missing"
grep -Fq 'void PrimaryAttack() override' scripts/apply-gunmod-rules.py || fail "M249 exact recoil adapter is missing"
grep -Fq 'RANDOM_LONG(1, 2) * 2' scripts/apply-gunmod-rules.py || fail "M249 52/54 randomized pushback must match Gunmod"
grep -Fq 'params.fire.pushbackForce = 0.0f' scripts/apply-gunmod-rules.py || fail "M249 generic fixed pushback must be disabled when exact recoil adapter is active"
grep -Fq 'g_AmmoRegistry.SetMaxAmmo("556", 250);' port/gunmod/gunmod_rules.cpp || fail "M249 556 ammo carry cap must be applied to the live ammo registry"
grep -Fq '("params.priority = 15;", "params.priority = 5;")' scripts/apply-gunmod-rules.py || fail "M249 weapon selection weight must match Gunmod's 5"
grep -Fq '("params.holster.animIndex = M249_HOLSTER;", "params.holster.animIndex = -1;")' scripts/apply-gunmod-rules.py || fail "M249 must preserve Gunmod base holster behavior without an extra animation"
grep -Fq '("params.holster.attackDelay = 0.5f;", "params.holster.attackDelay = 0.0f;")' scripts/apply-gunmod-rules.py || fail "M249 holster must not add a Featureful-only attack delay"
grep -Fq '("params.holster.idleDelay = FloatRange(10.0f, 15.0f);", "params.holster.idleDelay = FloatRange(0.0f, 0.0f);")' scripts/apply-gunmod-rules.py || fail "M249 holster must not add a Featureful-only idle delay"
grep -Fq 'replace_once(text, old_ammo_body, "params.ammoToBody.clear();", "M249 original static viewmodel body")' scripts/apply-gunmod-rules.py || fail "M249 viewmodel belt must retain Gunmod's static body behavior"
grep -Fq 'WeaponParameters::IdleAnim{M249_SLOWIDLE, 0.5f, FloatRange(10.0f, 15.0f)}' scripts/apply-gunmod-rules.py || fail "M249 slow-idle animation probability and delay must match Gunmod"
grep -Fq 'WeaponParameters::IdleAnim{M249_IDLE2, 0.5f, FloatRange(10.0f, 15.0f)}' scripts/apply-gunmod-rules.py || fail "M249 alternate idle animation probability and delay must match Gunmod"
grep -Fq 'params.reload.duration = 3.85f;' scripts/apply-gunmod-rules.py || fail "M249 reload duration must match Gunmod's 3.85-second reload"
grep -Fq 'params.reload.idleDelay = 4.0f;' scripts/apply-gunmod-rules.py || fail "M249 reload idle timing must match Gunmod"
grep -Fq 'params.reload.animIndex = {WeaponParameters::ReloadAnim(M249_RELOAD_END)};' scripts/apply-gunmod-rules.py || fail "M249 must use Gunmod's single reload animation sequence"
grep -Fq 'params.endReload.animIndex = -1;' scripts/apply-gunmod-rules.py || fail "M249 Featureful-only second reload animation must be disabled"
grep -Fq 'BallTouch(attacker);' scripts/apply-gunmod-rules.py || fail "Displacer Ball Gravity Gun interaction hook is missing"
grep -Fq 'return 2000.0f;' scripts/apply-gunmod-rules.py || fail "Shock Beam Gravity Gun redirect hook is missing"
grep -Fq 'int m_iTrail;' scripts/apply-gunmod-rules.py || fail "Shock Beam original trail model index is missing"
grep -Fq 'WRITE_BYTE(TE_BEAMFOLLOW);' scripts/apply-gunmod-rules.py || fail "Shock Beam original attached TE_BEAMFOLLOW trail is missing"
grep -Fq 'WRITE_SHORT(m_iTrail);' scripts/apply-gunmod-rules.py || fail "Shock Beam trail must use the lightning sprite model"
grep -Fq 'WRITE_BYTE(224);' scripts/apply-gunmod-rules.py || fail "Shock Beam trail cyan color must match Gunmod"
grep -Fq 'Shock Beam original projectile trail instead of generic tracer packet' scripts/apply-gunmod-rules.py || fail "Shock Beam Featureful generic tracer packet must be replaced by Gunmod's beam-follow trail"
grep -Fq 'Shock Beam original punch-angle projectile orientation' scripts/apply-gunmod-rules.py || fail "Shock Beam projectile orientation must retain Gunmod's view-angle plus punch-angle rotation"
grep -Fq 'void SendMessages(CBaseEntity*) override {}' scripts/apply-gunmod-rules.py || fail "Shock Beam must not resend Featureful generic tracer packets to joining clients"
grep -Fq 'params.fire.cycleTime = 0.33f;' scripts/apply-gunmod-rules.py || fail "Shock Rifle Gunmod fire interval adaptation is missing"
grep -Fq '"Shock Rifle Gunmod inventory slot"' scripts/apply-gunmod-rules.py || fail "Shock Rifle inventory slot does not match Gunmod's slot 4"
grep -Fq 'void SecondaryAttack() override;' scripts/apply-gunmod-rules.py || fail "Shock Rifle Gunmod secondary idle action declaration is missing"
grep -Fq 'params.secondaryFireType = SecondaryFireType::ALTERNATIVE_FIRE;' scripts/apply-gunmod-rules.py || fail "Shock Rifle secondary input must be routed to the Gunmod idle action"
grep -Fq 'm_flNextSecondaryAttack = UTIL_WeaponTimeBase() + 3.3f;' scripts/apply-gunmod-rules.py || fail "Shock Rifle secondary idle cooldown must match Gunmod"
grep -Fq 'params.worldModel = "models/w_shock.mdl";' scripts/apply-gunmod-rules.py || fail "Shock Rifle must use the original Gunmod world model asset"
grep -Fq 'params.worldModel = "models/w_shock_rifle.mdl";' scripts/apply-gunmod-rules.py || fail "Shock Rifle adapter must explicitly replace Featureful world model path"
grep -Fq 'p->iFlags = ITEM_FLAG_NOAUTOSWITCHEMPTY | ITEM_FLAG_NOAUTORELOAD;' scripts/apply-gunmod-rules.py || fail "Shock Rifle no-auto-switch/no-auto-reload flags must match Gunmod"
grep -Fq 'params.priority = 10;' scripts/apply-gunmod-rules.py || fail "Shock Rifle weapon weight must match Gunmod's 10"
grep -Fq 'WeaponParameters::IdleAnim{SHOCK_IDLE3, 1.0f, 3.3f}' scripts/apply-gunmod-rules.py || fail "Shock Rifle normal idle must always use SHOCK_IDLE3"
grep -Fq 'm_flRechargeTime = gpGlobals->time + 1.0f;' scripts/apply-gunmod-rules.py || fail "Shock Rifle deploy must delay first recharge by one second"
grep -Fq 'const float rechargeTime = m_flRechargeTime;' scripts/apply-gunmod-rules.py || fail "Shock Rifle shot must preserve its existing recharge schedule"
grep -Fq 'm_flRechargeTime = rechargeTime;' scripts/apply-gunmod-rules.py || fail "Shock Rifle shot must not restart the 0.6-second recharge timer"
grep -Fq 'CConfigurableWeapon::Deploy()' scripts/apply-gunmod-rules.py || fail "Shock Rifle deploy override must preserve configurable base deploy behavior"
grep -Fq 'CConfigurableWeapon::Holster();' scripts/apply-gunmod-rules.py || fail "Shock Rifle holster override must retain Featureful ammo preservation and animation"
grep -Fq 'CConfigurableWeapon::PrimaryAttack();' scripts/apply-gunmod-rules.py || fail "Shock Rifle primary override must retain configurable projectile handling"
grep -Fq 'TE_KILLBEAM' scripts/apply-gunmod-rules.py || fail "Shock Rifle must clear the previous three viewmodel beams before firing and on holster"
grep -Fq 'Reload();' scripts/apply-gunmod-rules.py || fail "Shock Rifle primary attack must perform Gunmod's recharge before the empty-ammo check"
grep -Fq 'const float dmg = 100.0f * m_pPlayer->m_rgAmmo[PrimaryAmmoIndex()];' scripts/apply-gunmod-rules.py || fail "Shock Rifle underwater discharge must retain Gunmod's fixed 100 damage per charge"
grep -Fq 'params.recharge.interval = 0.6f;' scripts/apply-gunmod-rules.py || fail "Shock Rifle Gunmod recharge interval adaptation is missing"
grep -Fq 'params.recharge.onlyWhenDeployed = true;' upstream/halflife-featureful/dlls/shockrifle.cpp || fail "Shock Rifle recharge must remain deployed-only"
grep -Fq 'm_pPlayer->m_rgAmmo[PrimaryAmmoIndex()] = 1;' upstream/halflife-featureful/dlls/weapons_shared.cpp || fail "Featureful configurable weapon holster must preserve one recharge charge"
grep -Fq 'beamVisual.SetLife(1.5f);' scripts/apply-gunmod-rules.py || fail "Shock Rifle beam lifetime must match Gunmod's 15-tick beam"
grep -Fq 'beamVisual.SetBeamWidth(10);' scripts/apply-gunmod-rules.py || fail "Shock Rifle beam width must match Gunmod"
grep -Fq 'viewmodelBeam2.visual = beamVisual;' scripts/apply-gunmod-rules.py || fail "Shock Rifle second attachment beam visual is missing"
grep -Fq 'viewmodelBeam3.visual = beamVisual;' scripts/apply-gunmod-rules.py || fail "Shock Rifle third attachment beam visual is missing"
grep -Fq 'params.fire.damageInfo.main.damage = 15.0f;' scripts/apply-gunmod-rules.py || fail "Knife primary slash damage adaptation is missing"
grep -Fq 'params.fire.damageInfo.Materialize(true).damage = 40.0f;' scripts/apply-gunmod-rules.py || fail "Knife secondary stab damage adaptation is missing"
grep -Fq 'Knife original single-trace secondary attack timing' scripts/apply-gunmod-rules.py || fail "Knife secondary attack must preserve independent 0.8-second cooldown"
grep -Fq 'params.fire.anims = WeaponParameters::FireAnimArray{};' scripts/apply-gunmod-rules.py || fail "Knife primary slash animation must be sent by the server using the per-weapon swing index"
grep -Fq 'params.fire.anims.alt = WeaponParameters::FireAnimArray{};' scripts/apply-gunmod-rules.py || fail "Knife stab animation must not advance the generic client swing counter"
grep -Fq 'params.fire.hitAnims.alt = WeaponParameters::FireAnimArray{};' scripts/apply-gunmod-rules.py || fail "Knife secondary hit animation must not duplicate the original stab animation"
grep -Fq 'const int swingIndex = m_iSwing++;' scripts/apply-gunmod-rules.py || fail "Knife miss swings must advance the weapon-local alternating animation sequence"
grep -Fq 'SendWeaponAnim(KNIFE_ATTACK3);' scripts/apply-gunmod-rules.py || fail "Knife secondary must explicitly send the single original stab animation"

grep -Fq 'void PrimaryAttack() override;' scripts/apply-gunmod-rules.py || fail "Knife primary cooldown override is missing"
grep -Fq 'const float nextSecondaryAttack = m_flNextSecondaryAttack;' scripts/apply-gunmod-rules.py || fail "Knife slash must preserve independent stab cooldown"
grep -Fq 'void EXPORT SwingAgainGunmod();' scripts/apply-gunmod-rules.py || fail "Knife delayed slash follow-up must preserve independent cooldowns"
grep -Fq 'SetThink(&CKnife::SwingAgainGunmod);' scripts/apply-gunmod-rules.py || fail "Knife primary miss must use the cooldown-preserving follow-up swing"
grep -Fq '!Swing(false)' scripts/apply-gunmod-rules.py || fail "Knife delayed follow-up swing is missing"
grep -Fq 'const int swingIndex = m_iSwing;' scripts/apply-gunmod-rules.py || fail "Knife stab must preserve the slash animation sequence index"
grep -Fq 'm_iSwing = swingIndex;' scripts/apply-gunmod-rules.py || fail "Knife stab must not advance the slash animation sequence"

grep -Fq 'PlayWeaponSoundScript(MyParameters().fire.sound.Get(false));' scripts/apply-gunmod-rules.py || fail "Knife delayed miss swing must replay the original miss sound"
grep -Fq 'M249 server-authoritative prediction' scripts/apply-gunmod-rules.py || fail "M249 prediction parity adapter is missing"
grep -Fq 'Knife server-authoritative prediction' scripts/apply-gunmod-rules.py || fail "Knife prediction parity adapter is missing"
grep -Fq 'Shock Rifle server-authoritative prediction' scripts/apply-gunmod-rules.py || fail "Shock Rifle prediction parity adapter is missing"
grep -Fq 'Displacer must remain server-authoritative' scripts/apply-gunmod-rules.py || fail "Displacer prediction parity adapter is missing"
grep -Fq 'Grapple must disable client weapon prediction' scripts/apply-gunmod-rules.py || fail "Grapple prediction parity adapter is missing"
grep -Fq 'bool UseDecrement() override { return false; }' port/gunmod/ar2.cpp || fail "AR2 prediction parity override is missing"
grep -Fq 'bool UseDecrement() override { return false; }' port/gunmod/gravgun.cpp || fail "Gravity Gun prediction parity override is missing"
grep -Fq 'bool UseDecrement() override { return false; }' port/gunmod/big_cock.cpp || fail "Big Cock prediction parity override is missing"
grep -Fq 'pfnAddServerCommand("mp_lightstyle", GM_LightStyle)' port/gunmod/gunmod_rules.cpp || fail "Gunmod mp_lightstyle server command is missing"
grep -Fq 'LIGHT_STYLE(style, CMD_ARGV(2))' port/gunmod/gunmod_rules.cpp || fail "Gunmod mp_lightstyle handler is incomplete"
grep -Fq 'pfnAddServerCommand("ent_rungc", GM_RunGarbageCollector_f)' port/gunmod/gunmod_rules.cpp || fail "Gunmod common entity GC command is missing"
grep -Fq 'strcmp(classname, "spark_shower") == 0' port/gunmod/gunmod_rules.cpp || fail "Gunmod common entity GC cleanup rules are incomplete"
# Inventory literal model/sound/sprite/map references across the pinned Gunmod source.
# References absent from android/pak are reported as unclassified, not treated as errors:
# many are expected to come from the Half-Life base game or map content.
[[ -f scripts/audit-gunmod-assets.py ]] || fail "Source-wide Gunmod asset audit script is missing"
python3 scripts/audit-gunmod-assets.py --json >/dev/null || fail "Gunmod asset reference audit failed"

echo "OK: source-wide Gunmod asset reference audit completed"

[[ -f scripts/audit-gunmod-hud.py ]] || fail "Custom Gunmod HUD audit script is missing"
python3 scripts/audit-gunmod-hud.py || fail "Custom Gunmod HUD metadata or sprite dependencies are invalid"
echo "OK: all custom Gunmod HUD manifests and sprite dependencies are valid"

echo "Upstream pins, Xash3D 0.21 identity, and staged port source verification passed."
echo "This is a source-integrity check, not a game-DLL build or runtime test."

