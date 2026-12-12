#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "weapons.h"
#include "gunmod_rules.h"
#include "gunmod_weapon_ids.h"
#include "player.h"
#include "ammunition.h"
#include "ammoregistry.h"
#include "soundent_bits.h"
#include "ar2ball.h"

#define AR2_BEAM_SPRITE "sprites/xbeam1.spr"
#ifndef CLIENT_DLL
// GoldSrc beam render-mode flag: sine wave (CBeam::SetFlags stores flags in 0xF0).
static constexpr int AR2_BEAM_FLAG_SINE = 0x10;
#endif

namespace
{
enum AR2Animation
{
	AR2_LONGIDLE = 0,
	AR2_IDLE1,
	AR2_LAUNCH,
	AR2_RELOAD,
	AR2_DEPLOY,
	AR2_FIRE1,
	AR2_FIRE2,
	AR2_FIRE3,
};
}

class CAR2 : public CConfigurableWeapon
{
public:
	void Spawn() override;
	void PrecacheDefaultModelSounds() override;
	int WeaponId() const override { return WEAPON_AR2; }
	bool IsEnabledInMod() override
	{
#ifndef CLIENT_DLL
		// UTIL_PrecacheOtherWeapon checks this before calling Precache(), so
		// register the extension CVar here rather than waiting for the weapon's
		// precache callback.
		GunmodRules_RegisterCVars();
		return GunmodRules_CustomWeaponsEnabled();
#else
		// The client keeps the weapon class registered for shared weapon
		// metadata; the server decides whether the classname is precached.
		return true;
#endif
	}
	bool UseDecrement() override { return false; }
	bool GetItemInfo(ItemInfo* info) override;
	WeaponParameters GetDefaultParameters() const override;
	void PrimaryAttack() override;
	void SecondaryAttack() override;
	void Reload() override;
	void WeaponIdle() override;
};

LINK_WEAPON_TO_CLASS(weapon_ar2, CAR2)

void CAR2::Spawn()
{
	CConfigurableWeapon::Spawn();
}

void CAR2::PrecacheDefaultModelSounds()
{
#ifndef CLIENT_DLL
	GunmodRules_RegisterCVars();
	// Register extension-owned ammo types here; no edits to Featureful's
	// global RegisterAmmoTypes() implementation are required.
	static bool registered = false;
	if (!registered)
	{
		g_AmmoRegistry.Register("AR2", 120);
		g_AmmoRegistry.Register("AR2grenades", 3);
		UTIL_PrecacheOther("ammo_ar2");
		UTIL_PrecacheOther("ammo_ar2_altfire");
		registered = true;
	}
#endif
	PRECACHE_GENERIC("sprites/weapon_ar2.txt");
	PRECACHE_MODEL(AR2_BEAM_SPRITE);
	PRECACHE_SOUND("items/9mmclip1.wav");
	PRECACHE_SOUND("items/clipinsert1.wav");
	PRECACHE_SOUND("items/cliprelease1.wav");
	PRECACHE_SOUND("ar2s1.wav");
	PRECACHE_SOUND("ar2launch.wav");
	PRECACHE_SOUND("weapons/357_cock1.wav");
}

bool CAR2::GetItemInfo(ItemInfo* info)
{
	info->iSlot = 2;
	info->iPosition = 3;
	return true;
}

WeaponParameters CAR2::GetDefaultParameters() const
{
	WeaponParameters params;

	params.initialAmmoAmount = 30;
	params.maxClip = 30;
	params.ammoName = "AR2";
	params.secondaryAmmoName = "AR2grenades";

	params.worldModel = "models/w_ar2.mdl";
	params.viewModel = "models/v_ar2.mdl";
	params.playerModel = "models/p_ar2.mdl";
	params.playerAnimExt = "mp5";
	params.priority = 25;

	params.deploy.animIndex = AR2_DEPLOY;
	params.holster.animIndex = AR2_DEPLOY;
	params.idleAnims.main = WeaponParameters::IdleAnimArray{
		WeaponParameters::IdleAnim{AR2_LONGIDLE, 0.5f, 41.0f / 8.0f},
		WeaponParameters::IdleAnim{AR2_IDLE1, 0.5f, 111.0f / 35.0f},
	};

	params.reload.animIndex.main = WeaponParameters::ReloadAnimArray{WeaponParameters::ReloadAnim(AR2_RELOAD)};
	params.reload.duration = 1.0f;

	params.dropAmmo.classname = "ammo_ar2";
	params.dropAmmoSecondary.classname = "ammo_ar2_altfire";

	return params;
}

void CAR2::PrimaryAttack()
{
	if (!m_pPlayer)
		return;

	if (m_pPlayer->pev->waterlevel == 3 || m_iClip <= 0)
	{
		PlayEmptySound(false);
		m_flNextPrimaryAttack = gpGlobals->time + 0.15f;
		return;
	}

	m_pPlayer->m_iWeaponVolume = NORMAL_GUN_VOLUME;
	m_pPlayer->m_iWeaponFlash = NORMAL_GUN_FLASH;
	--m_iClip;
	m_pPlayer->pev->effects |= EF_MUZZLEFLASH;
	m_pPlayer->SetAnimation(PLAYER_ATTACK1);

	const Vector source = m_pPlayer->GetGunPosition();
	const Vector aiming = m_pPlayer->GetAutoaimVector(AUTOAIM_10DEGREES);
	DamageInfoPatch bulletDamage;
	bulletDamage.damage = 3.0f;
	bulletDamage.type = DMG_BULLET;
	bulletDamage.typePolicy = DamageInfoPatch::REPLACE_DAMAGE_TYPE;
	m_pPlayer->FireBulletsPlayer(
		5,
		source,
		aiming,
		VECTOR_CONE_3DEGREES,
		8192.0f,
		bulletDamage,
		1.0f,
		0,
		m_pPlayer->pev,
		m_pPlayer->random_seed
	);

	SendWeaponAnim(RANDOM_LONG(AR2_FIRE1, AR2_FIRE3));

#ifndef CLIENT_DLL
	// Recreate Gunmod's short-lived attachment beam. CBeam is server-created
	// and replicated, so all clients see the same impact-to-muzzle effect.
	CBeam* beam = CBeam::BeamCreate(AR2_BEAM_SPRITE, 40);
	if (beam)
	{
		beam->PointEntInit(pev->origin, m_pPlayer->entindex());
		beam->SetFlags(AR2_BEAM_FLAG_SINE);
		beam->pev->spawnflags |= SF_BEAM_TEMPORARY;
		beam->pev->owner = m_pPlayer->edict();
		beam->SetEndAttachment(1);
		beam->SetStartPos(gpGlobals->trace_endpos);
		beam->SetWidth(15);
		beam->SetBrightness(255);
		beam->LiveForTime(0.05f);
	}
#endif
	EMIT_SOUND(ENT(pev), CHAN_WEAPON, "ar2s1.wav", 1.0f, ATTN_NORM);

	if (m_iClip == 0 && m_pPlayer->m_rgAmmo[m_iPrimaryAmmoType] <= 0)
		m_pPlayer->SetSuitUpdate("!HEV_AMO0", 0.0f);

	m_flNextPrimaryAttack = gpGlobals->time + 0.1f;
	m_flNextSecondaryAttack = gpGlobals->time + 0.1f;
	m_flTimeWeaponIdle = gpGlobals->time +
		UTIL_SharedRandomFloat(m_pPlayer->random_seed, 10.0f, 15.0f);
}

void CAR2::SecondaryAttack()
{
	if (!m_pPlayer)
		return;

	if (m_pPlayer->pev->waterlevel == 3 ||
		m_iSecondaryAmmoType <= 0 ||
		m_pPlayer->m_rgAmmo[m_iSecondaryAmmoType] <= 0)
	{
		PlayEmptySound(true);
		m_flNextPrimaryAttack = gpGlobals->time + 0.15f;
		m_flNextSecondaryAttack = gpGlobals->time + 0.15f;
		return;
	}

	UTIL_MakeVectors(m_pPlayer->pev->v_angle + m_pPlayer->pev->punchangle);
	const Vector forward = gpGlobals->v_forward;
	Vector source = m_pPlayer->pev->origin + m_pPlayer->pev->view_ofs;

	TraceResult trace;
	UTIL_TraceLine(source, source + forward * 16.0f,
		ignore_monsters, m_pPlayer->edict(), &trace);
	if (trace.flFraction != 1.0f)
		source = trace.vecEndPos + trace.vecPlaneNormal * 15.0f;

#ifndef CLIENT_DLL
	CAR2Ball* ball = CAR2Ball::Shoot(m_pPlayer, source, forward * 1600.0f, 5.0f);
	if (!ball)
	{
		m_flNextPrimaryAttack = gpGlobals->time + 0.2f;
		m_flNextSecondaryAttack = gpGlobals->time + 0.2f;
		return;
	}
#endif

	--m_pPlayer->m_rgAmmo[m_iSecondaryAmmoType];
	m_pPlayer->m_iWeaponVolume = NORMAL_GUN_VOLUME;
	m_pPlayer->m_iWeaponFlash = BRIGHT_GUN_FLASH;
	m_pPlayer->m_iExtraSoundTypes = bits_SOUND_DANGER;
	m_pPlayer->m_flStopExtraSoundTime = gpGlobals->time + 0.7f;
	m_pPlayer->SetAnimation(PLAYER_ATTACK1);

	if (m_pPlayer->m_rgAmmo[m_iSecondaryAmmoType] > 0)
		EMIT_SOUND(ENT(pev), CHAN_VOICE, "ar2launch.wav", 0.75f, ATTN_NORM);

	SendWeaponAnim(AR2_LAUNCH);
	m_flNextPrimaryAttack = gpGlobals->time + 1.0f;
	m_flNextSecondaryAttack = gpGlobals->time + 2.0f;
	m_flTimeWeaponIdle = gpGlobals->time + 5.0f;

	if (m_pPlayer->m_rgAmmo[m_iSecondaryAmmoType] == 0)
		m_pPlayer->SetSuitUpdate("!HEV_AMO0", 0.0f);
}

void CAR2::Reload()
{
	if (!m_pPlayer || m_iClip >= 30 || m_iPrimaryAmmoType <= 0 ||
		m_pPlayer->m_rgAmmo[m_iPrimaryAmmoType] <= 0)
		return;

	DefaultReload(30, AR2_RELOAD, 1.0f);
}

void CAR2::WeaponIdle()
{
	if (!m_pPlayer)
		return;

	ResetEmptySound();
	m_pPlayer->GetAutoaimVector(AUTOAIM_5DEGREES);

	if (m_flTimeWeaponIdle > gpGlobals->time)
		return;

	SendWeaponAnim(RANDOM_LONG(0, 1) == 0 ? AR2_LONGIDLE : AR2_IDLE1);
	m_flTimeWeaponIdle = gpGlobals->time +
		UTIL_SharedRandomFloat(m_pPlayer->random_seed, 10.0f, 15.0f);
}

#ifndef CLIENT_DLL
class CAR2Ammo : public CBasePlayerAmmo
{
public:
	void Spawn() override
	{
		CBasePlayerAmmo::Spawn();
		// Match the original Gunmod cartridge orientation and pickup hull.
		pev->angles = Vector(-90, 0, 0);
		UTIL_SetSize(pev, Vector(-16, -16, -3), Vector(16, 16, 13));
	}

	const char* DefaultModel() override { return "models/combine_rifle_cartridge01.mdl"; }
	const char* AmmoName() override { return "AR2"; }
	int DefaultAmount() override { return 30; }

	void Precache() override
	{
		CBasePlayerAmmo::Precache();
		PRECACHE_SOUND("items/9mmclip1.wav");
	}

	bool AddAmmo(CBaseEntity* other) override
	{
		if (other->GiveAmmo(MyAmount(), AmmoName()) == -1)
			return false;
		EMIT_SOUND(ENT(pev), CHAN_ITEM, "items/9mmclip1.wav", 1.0f, ATTN_NORM);
		return true;
	}
};

LINK_ENTITY_TO_CLASS(ammo_ar2, CAR2Ammo)

class CAR2AltAmmo : public CBasePlayerAmmo
{
public:
	const char* DefaultModel() override { return "models/combine_rifle_ammo01.mdl"; }
	const char* AmmoName() override { return "AR2grenades"; }
	int DefaultAmount() override { return 1; }

	void Precache() override
	{
		CBasePlayerAmmo::Precache();
		PRECACHE_SOUND("items/9mmclip1.wav");
	}

	bool AddAmmo(CBaseEntity* other) override
	{
		if (other->GiveAmmo(MyAmount(), AmmoName()) == -1)
			return false;
		EMIT_SOUND(ENT(pev), CHAN_ITEM, "items/9mmclip1.wav", 1.0f, ATTN_NORM);
		return true;
	}
};

LINK_ENTITY_TO_CLASS(ammo_ar2_altfire, CAR2AltAmmo)

#endif // CLIENT_DLL
