#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "weapons.h"
#include "gunmod_rules.h"
#include "gunmod_weapon_ids.h"
#include "player.h"
#include "gamerules.h"
#include "soundent.h"
#include "skill.h"

namespace
{
constexpr int MAX_GOB_SPAWNERS = 7;
constexpr float GOB_BOLT_AIR_SPEED = 2700.0f;
constexpr float GOB_BOLT_WATER_SPEED = 2000.0f;

enum GateOfBabylonAnim
{
	GOB_IDLE = 0,
	GOB_DRAW,
	GOB_HOLSTER,
	GOB_ATTACK1_HIT,
	GOB_ATTACK1_MISS,
	GOB_ATTACK2_MISS,
	GOB_ATTACK2_HIT,
	GOB_ATTACK3_MISS,
	GOB_ATTACK3_HIT
};

class CGateOfBabylon;
class CGateOfBabylonSpawner;

class CGateOfBabylonBolt : public CBaseEntity
{
public:
	static CGateOfBabylonBolt* Create();

	void Spawn() override;
	void Precache() override;
	void EXPORT BubbleThink();
	void EXPORT BoltTouch(CBaseEntity* other);
	void EXPORT RemoveThink();
	float TouchGravGun(CBaseEntity* attacker, int stage);

#ifndef CLIENT_DLL
	int Save(CSave& save) override;
	int Restore(CRestore& restore) override;
	static TYPEDESCRIPTION m_SaveData[];
#endif

private:
	void SendTrail();
	int m_iTrailSprite{0};
};

class CGateOfBabylonSpawner : public CBaseEntity
{
public:
	static CGateOfBabylonSpawner* Create(CGateOfBabylon* weapon, int number);

	void Spawn() override;
	void Precache() override;
	void EXPORT FollowPlayerThink();
	bool FireBolts();
	bool Intersects(const CGateOfBabylonSpawner* other);

#ifndef CLIENT_DLL
	int Save(CSave& save) override;
	int Restore(CRestore& restore) override;
	static TYPEDESCRIPTION m_SaveData[];
#endif

private:
	void UpdatePosition();
	void Animate();

	EHANDLE m_hWeapon;
	Vector m_vecOffset;
	float m_flNextFire{0.0f};
	float m_flLastAnimation{0.0f};
	int m_iNumber{0};
	int m_iMaxFrames{0};

	friend class CGateOfBabylon;
};

class CGateOfBabylon : public CBasePlayerWeapon
{
public:
	void Spawn() override;
	void Precache() override;
	int WeaponId() const override { return WEAPON_GATEOFBABYLON; }
	bool IsEnabledInMod() override
	{
#ifndef CLIENT_DLL
		GunmodRules_RegisterCVars();
		return GunmodRules_CustomWeaponsEnabled();
#else
		return true;
#endif
	}
	int ObjectCaps() override { return FCAP_ACROSS_TRANSITION; }
	bool UseDecrement() override { return false; }
	bool GetItemInfo(ItemInfo* info) override;
	WeaponParameters GetDefaultParameters() const override;
	bool AddToPlayer(CBasePlayer* player) override;
	bool Deploy() override;
	void Holster() override;
	void PrimaryAttack() override;
	void SecondaryAttack() override;
	void Reload() override {}
	void WeaponIdle() override;
	bool IntersectsOtherSpawner(CGateOfBabylonSpawner* spawner);

#ifndef CLIENT_DLL
	int Save(CSave& save) override;
	int Restore(CRestore& restore) override;
	static TYPEDESCRIPTION m_SaveData[];
#endif

private:
	void RemoveSpawners();

	EHANDLE m_hSpawners[MAX_GOB_SPAWNERS];
	int m_iSpawnerCount{0};

	friend class CGateOfBabylonSpawner;
};

LINK_ENTITY_TO_CLASS(gateofbabylon_bolt, CGateOfBabylonBolt)
LINK_ENTITY_TO_CLASS(gateofbabylon_spawner, CGateOfBabylonSpawner)
LINK_WEAPON_TO_CLASS(weapon_gateofbabylon, CGateOfBabylon)

#ifndef CLIENT_DLL
TYPEDESCRIPTION CGateOfBabylonBolt::m_SaveData[] =
{
	DEFINE_FIELD(CGateOfBabylonBolt, m_iTrailSprite, FIELD_INTEGER),
};
IMPLEMENT_SAVERESTORE(CGateOfBabylonBolt, CBaseEntity)

TYPEDESCRIPTION CGateOfBabylonSpawner::m_SaveData[] =
{
	DEFINE_FIELD(CGateOfBabylonSpawner, m_hWeapon, FIELD_EHANDLE),
	DEFINE_FIELD(CGateOfBabylonSpawner, m_vecOffset, FIELD_VECTOR),
	DEFINE_FIELD(CGateOfBabylonSpawner, m_flNextFire, FIELD_TIME),
	DEFINE_FIELD(CGateOfBabylonSpawner, m_flLastAnimation, FIELD_TIME),
	DEFINE_FIELD(CGateOfBabylonSpawner, m_iNumber, FIELD_INTEGER),
	DEFINE_FIELD(CGateOfBabylonSpawner, m_iMaxFrames, FIELD_INTEGER),
};
IMPLEMENT_SAVERESTORE(CGateOfBabylonSpawner, CBaseEntity)

TYPEDESCRIPTION CGateOfBabylon::m_SaveData[] =
{
	DEFINE_FIELD(CGateOfBabylon, m_iSpawnerCount, FIELD_INTEGER),
	DEFINE_ARRAY(CGateOfBabylon, m_hSpawners, FIELD_EHANDLE, MAX_GOB_SPAWNERS),
};
IMPLEMENT_SAVERESTORE(CGateOfBabylon, CBasePlayerWeapon)
#endif

CGateOfBabylonBolt* CGateOfBabylonBolt::Create()
{
	CGateOfBabylonBolt* bolt = GetClassPtr(static_cast<CGateOfBabylonBolt*>(nullptr));
	bolt->pev->classname = MAKE_STRING("gateofbabylon_bolt");
	bolt->Spawn();
	return bolt;
}

void CGateOfBabylonBolt::Precache()
{
	PRECACHE_MODEL("models/w_crowbar.mdl");
	PRECACHE_SOUND("weapons/xbow_hitbod1.wav");
	PRECACHE_SOUND("weapons/xbow_hitbod2.wav");
	PRECACHE_SOUND("weapons/xbow_fly1.wav");
	PRECACHE_SOUND("weapons/xbow_hit1.wav");
	PRECACHE_SOUND("weapons/xbow_hit2.wav");
	PRECACHE_SOUND("fvox/beep.wav");
	m_iTrailSprite = PRECACHE_MODEL("sprites/lgtning.spr");
}

void CGateOfBabylonBolt::Spawn()
{
	Precache();
	pev->movetype = MOVETYPE_FLY;
	pev->solid = SOLID_BBOX;
	pev->gravity = 0.5f;
	pev->renderamt = 255;
	pev->rendermode = kRenderTransColor;
	SET_MODEL(ENT(pev), "models/w_crowbar.mdl");
	UTIL_SetOrigin(pev, pev->origin);
	UTIL_SetSize(pev, g_vecZero, g_vecZero);
	SetTouch(&CGateOfBabylonBolt::BoltTouch);
	SetThink(&CGateOfBabylonBolt::BubbleThink);
	pev->nextthink = gpGlobals->time + 0.1f;
}

void CGateOfBabylonBolt::SendTrail()
{
	MESSAGE_BEGIN(MSG_BROADCAST, SVC_TEMPENTITY);
		WRITE_BYTE(TE_BEAMFOLLOW);
		WRITE_SHORT(entindex());
		WRITE_SHORT(m_iTrailSprite);
		WRITE_BYTE(10);
		WRITE_BYTE(5);
		if (RANDOM_LONG(0, 1) == 0)
		{
			WRITE_BYTE(255); WRITE_BYTE(128); WRITE_BYTE(14);
		}
		else
		{
			WRITE_BYTE(192); WRITE_BYTE(128); WRITE_BYTE(14);
		}
		WRITE_BYTE(255);
	MESSAGE_END();
}

void CGateOfBabylonBolt::BubbleThink()
{
	pev->nextthink = gpGlobals->time + 0.1f;
	SendTrail();
	if (pev->waterlevel != 0)
		UTIL_BubbleTrail(pev->origin - pev->velocity * 0.1f, pev->origin, 1);
}

void CGateOfBabylonBolt::RemoveThink()
{
	pev->nextthink = gpGlobals->time + 0.1f;
	pev->renderamt -= 2;
	if (pev->renderamt <= 0)
		UTIL_Remove(this);
}

void CGateOfBabylonBolt::BoltTouch(CBaseEntity* other)
{
	if (!other || (other->pev->owner == pev->owner &&
		FClassnameIs(other->pev, "gateofbabylon_bolt")))
		return;

	TraceResult trace = UTIL_GetGlobalTrace();
	SetTouch(nullptr);
	SetThink(nullptr);

	if (other->pev->takedamage != DAMAGE_NO)
	{
		entvars_t* ownerVars = FNullEnt(pev->owner) ? pev : VARS(pev->owner);
		const float damage = (other->IsPlayer()
			? GetSkillValue("plr_xbow_bolt_client")
			: GetSkillValue("plr_xbow_bolt_monster")) / 3.5f;
		const int damageBits = other->IsPlayer() ? DMG_GENERIC : DMG_BULLET;
		DamageInfo damageInfo(damage, damageBits);
		damageInfo.SetGibPolicy(GIB_ALWAYS);
		other->ApplyTraceAttack(pev, ownerVars,
			damageInfo, pev->velocity.Normalize(), &trace);
		pev->velocity = g_vecZero;
		const char* hitSound = RANDOM_LONG(0, 1) == 0
			? "weapons/xbow_hitbod1.wav" : "weapons/xbow_hitbod2.wav";
		EMIT_SOUND(ENT(pev), CHAN_BODY, hitSound, 1.0f, ATTN_NORM);
		if (!g_pGameRules->IsMultiplayer())
			UTIL_Remove(this);
		return;
	}

	const char* hitSound = RANDOM_LONG(0, 1) == 0
		? "weapons/xbow_hit1.wav" : "weapons/xbow_hit2.wav";
	EMIT_SOUND_DYN(ENT(pev), CHAN_BODY, hitSound,
		RANDOM_FLOAT(0.95f, 1.0f), ATTN_NORM, 0, 98 + RANDOM_LONG(0, 7));

	const float roll = pev->angles.z;
	SetThink(&CGateOfBabylonBolt::RemoveThink);
	pev->nextthink = gpGlobals->time;

	if (FClassnameIs(other->pev, "worldspawn"))
	{
		const Vector direction = pev->velocity.Normalize();
		// Gunmod's BULLET_PLAYER_CROWBAR maps to the DMG_CLUB decal family.
		DecalSmack(trace);
		UTIL_SetOrigin(pev, pev->origin - direction * RANDOM_FLOAT(10.0f, 15.0f));
		pev->angles = UTIL_VecToAngles(-direction);
		pev->angles.z = roll;
		pev->solid = SOLID_NOT;
		pev->movetype = MOVETYPE_FLY;
		pev->velocity = g_vecZero;
		pev->avelocity.z = 0;
		pev->nextthink = gpGlobals->time + 10.0f;
	}
	else if (other->pev->movetype == MOVETYPE_PUSH ||
		other->pev->movetype == MOVETYPE_PUSHSTEP)
	{
		const Vector direction = pev->velocity.Normalize();
		UTIL_SetOrigin(pev, pev->origin - direction * RANDOM_FLOAT(10.0f, 15.0f));
		pev->angles = UTIL_VecToAngles(-direction);
		pev->angles.z = roll;
		pev->solid = SOLID_NOT;
		pev->velocity = g_vecZero;
		pev->avelocity.z = 0;
		pev->nextthink = gpGlobals->time + 10.0f;
		// Featureful implements simple MoveWith through MOVETYPE_COMPOUND.
		// Preserve Gunmod's moving-brush attachment without its obsolete
		// physics-interface initialization guard.
		pev->movetype = MOVETYPE_COMPOUND;
		pev->aiment = other->edict();
	}

	if (UTIL_PointContents(pev->origin) != CONTENTS_WATER)
		UTIL_Sparks(pev->origin);
}

float CGateOfBabylonBolt::TouchGravGun(CBaseEntity* attacker, int stage)
{
	if (!attacker || stage < 2)
		return 2000.0f;

	pev->movetype = MOVETYPE_FLY;
	pev->solid = SOLID_BBOX;
	pev->nextthink = gpGlobals->time + 60.0f;
	SetTouch(&CGateOfBabylonBolt::BoltTouch);
	UTIL_MakeVectors(attacker->pev->v_angle + attacker->pev->punchangle);
	pev->angles = UTIL_VecToAngles(-gpGlobals->v_forward);
	UTIL_SetOrigin(pev, pev->origin);
	SetThink(&CGateOfBabylonBolt::BubbleThink);
	return 2000.0f;
}

CGateOfBabylonSpawner* CGateOfBabylonSpawner::Create(CGateOfBabylon* weapon, int number)
{
	CGateOfBabylonSpawner* spawner = GetClassPtr(static_cast<CGateOfBabylonSpawner*>(nullptr));
	spawner->pev->classname = MAKE_STRING("gateofbabylon_spawner");
	spawner->m_hWeapon = weapon;
	spawner->m_iNumber = number;

	int attempts = 0;
	do
	{
		spawner->m_vecOffset.x = RANDOM_FLOAT(10.0f, 50.0f) * ((number & 1) ? 1.0f : -1.0f);
		spawner->m_vecOffset.y = RANDOM_FLOAT(10.0f, 60.0f);
		++attempts;
	}
	while (weapon->IntersectsOtherSpawner(spawner) && attempts <= 10);

	spawner->Spawn();
	return spawner;
}

void CGateOfBabylonSpawner::Precache()
{
	PRECACHE_MODEL("sprites/tele1.spr");
}

void CGateOfBabylonSpawner::Spawn()
{
	Precache();
	SET_MODEL(ENT(pev), "sprites/tele1.spr");
	m_iMaxFrames = MODEL_FRAMES(pev->modelindex) - 1;
	pev->movetype = MOVETYPE_NOCLIP;
	pev->solid = SOLID_NOT;
	pev->scale = RANDOM_FLOAT(0.25f, 0.4f);
	pev->rendermode = kRenderTransAdd;
	pev->renderamt = 255;
	pev->framerate = 10.0f;
	m_flNextFire = 0.0f;
	m_flLastAnimation = 0.0f;
	UTIL_SetSize(pev, g_vecZero, g_vecZero);
	SetTouch(nullptr);
	SetThink(&CGateOfBabylonSpawner::FollowPlayerThink);
	pev->nextthink = gpGlobals->time + 0.001f;
}

void CGateOfBabylonSpawner::UpdatePosition()
{
	CGateOfBabylon* weapon = static_cast<CGateOfBabylon*>(static_cast<CBaseEntity*>(m_hWeapon));
	if (!weapon || !weapon->m_pPlayer)
		return;

	CBasePlayer* player = weapon->m_pPlayer;
	UTIL_MakeVectors(player->pev->angles);
	pev->origin = player->pev->origin +
		gpGlobals->v_right * m_vecOffset.x +
		gpGlobals->v_up * m_vecOffset.y;
	UTIL_SetOrigin(pev, pev->origin);
	pev->angles = player->pev->angles;
	pev->angles.x = 0;
}

void CGateOfBabylonSpawner::Animate()
{
	pev->frame += pev->framerate * (gpGlobals->time - m_flLastAnimation);
	if (pev->frame > m_iMaxFrames && m_iMaxFrames > 0)
		pev->frame = fmod(pev->frame, static_cast<float>(m_iMaxFrames));
	m_flLastAnimation = gpGlobals->time;
}

void CGateOfBabylonSpawner::FollowPlayerThink()
{
	pev->nextthink = gpGlobals->time + 0.01f;
	CGateOfBabylon* weapon = static_cast<CGateOfBabylon*>(static_cast<CBaseEntity*>(m_hWeapon));
	if (!weapon || !weapon->m_pPlayer || !weapon->m_pPlayer->m_pActiveItem ||
		weapon->m_pPlayer->pev->deadflag > DEAD_NO)
	{
		UTIL_Remove(this);
		return;
	}

	CBasePlayer* player = weapon->m_pPlayer;
	if (!player->m_pActiveItem || player->m_pActiveItem->WeaponId() != WEAPON_GATEOFBABYLON)
	{
		pev->effects |= EF_NODRAW;
		return;
	}

	pev->effects &= ~EF_NODRAW;
	UpdatePosition();
	Animate();
}

bool CGateOfBabylonSpawner::FireBolts()
{
	CGateOfBabylon* weapon = static_cast<CGateOfBabylon*>(static_cast<CBaseEntity*>(m_hWeapon));
	if (!weapon || !weapon->m_pPlayer)
	{
		UTIL_Remove(this);
		return false;
	}

	if (m_flNextFire > gpGlobals->time)
		return false;
	m_flNextFire = gpGlobals->time + RANDOM_FLOAT(0.5f, 1.0f);

	CBasePlayer* player = weapon->m_pPlayer;
	UTIL_MakeVectors(player->pev->v_angle);
	const Vector source = pev->origin + gpGlobals->v_up * 2.0f;
	TraceResult trace;
	UTIL_TraceLine(source,
		player->GetGunPosition() + gpGlobals->v_forward * 8192.0f,
		dont_ignore_monsters, ignore_glass, player->edict(), &trace);

	if (trace.fStartSolid || trace.flFraction == 1.0f)
		return false;

	Vector direction = (player->GetGunPosition() +
		gpGlobals->v_forward * (trace.vecEndPos - source).Length()) - source;
	direction = direction.Normalize();
	direction += gpGlobals->v_right * RANDOM_FLOAT(0.0f, 0.02f);
	direction -= gpGlobals->v_up * RANDOM_FLOAT(0.0f, 0.02f);

	CGateOfBabylonBolt* bolt = CGateOfBabylonBolt::Create();
	bolt->pev->origin = source;
	bolt->pev->angles = UTIL_VecToAngles(-gpGlobals->v_forward);
	bolt->pev->angles.z = RANDOM_FLOAT(0.0f, 360.0f);
	bolt->pev->owner = player->edict();

	const float speed = player->pev->waterlevel == 3
		? GOB_BOLT_WATER_SPEED : GOB_BOLT_AIR_SPEED;
	bolt->pev->velocity = direction * speed;
	bolt->pev->speed = speed;
	bolt->pev->avelocity.z = 10.0f;
	return true;
}

bool CGateOfBabylonSpawner::Intersects(const CGateOfBabylonSpawner* other)
{
	if (!other)
		return false;
	CGateOfBabylon* weapon = m_hWeapon.Entity<CGateOfBabylon>();
	const float threshold = weapon ? 16.0f * weapon->pev->scale : 0.0f;
	// Gunmod evaluates the spacing threshold against the owning weapon's scale.
	// Keep its OR rejection semantics: either nearly aligned axis rejects a spot.
	return fabs(m_vecOffset.x - other->m_vecOffset.x) < threshold ||
		fabs(m_vecOffset.y - other->m_vecOffset.y) < threshold;
}

void CGateOfBabylon::Spawn()
{
	pev->classname = MAKE_STRING("weapon_gateofbabylon");
	Precache();
	SetMyModel();
	SetInitialAmmoAmount();
	InitMaxClip();
	m_iSpawnerCount = 0;
	for (int i = 0; i < MAX_GOB_SPAWNERS; ++i)
		m_hSpawners[i] = nullptr;
	FallInit();
}

void CGateOfBabylon::Precache()
{
	GunmodRules_RegisterCVars();
	PRECACHE_MODEL("models/w_crowbar.mdl");
	PRECACHE_MODEL("models/v_crowbar.mdl");
	PRECACHE_MODEL("models/p_crowbar.mdl");
	PRECACHE_SOUND("weapons/xbow_fire1.wav");
	PRECACHE_SOUND("weapons/xbow_reload1.wav");
	UTIL_PrecacheOther("gateofbabylon_bolt");
	UTIL_PrecacheOther("gateofbabylon_spawner");
}

bool CGateOfBabylon::GetItemInfo(ItemInfo* info)
{
	info->iSlot = 0;
	info->iPosition = 3;
	return true;
}

WeaponParameters CGateOfBabylon::GetDefaultParameters() const
{
	WeaponParameters params;
	params.maxClip = WEAPON_NOCLIP;
	params.worldModel = "models/w_crowbar.mdl";
	params.viewModel = "models/v_crowbar.mdl";
	params.playerModel = "models/p_crowbar.mdl";
	params.playerAnimExt = "crowbar";
	params.priority = 9999;
	return params;
}

bool CGateOfBabylon::AddToPlayer(CBasePlayer* player)
{
	if (!AddToPlayerDefault(player))
		return false;

	// A dropped/reacquired weapon must not inherit portals attached to its
	// previous owner.
	RemoveSpawners();
	return true;
}

bool CGateOfBabylon::Deploy()
{
	const WeaponParameters& params = MyParameters();
	return DefaultDeploy(ViewModelToDeploy(params.ViewModel()),
		params.PlayerModel(), GOB_DRAW, params.PlayerAnimExt());
}

void CGateOfBabylon::RemoveSpawners()
{
	for (int i = 0; i < MAX_GOB_SPAWNERS; ++i)
	{
		if (m_hSpawners[i])
			UTIL_Remove(m_hSpawners[i]);
		m_hSpawners[i] = nullptr;
	}
	m_iSpawnerCount = 0;
}

void CGateOfBabylon::Holster()
{
	if (m_pPlayer)
		m_pPlayer->m_flNextAttack = UTIL_WeaponTimeBase() + 0.01f;
	SendWeaponAnim(GOB_HOLSTER);
}

void CGateOfBabylon::PrimaryAttack()
{
	m_pPlayer->m_iWeaponVolume = NORMAL_GUN_VOLUME;
	if (m_iSpawnerCount <= 0)
	{
		PlayEmptySound(false);
		return;
	}

	bool fired = false;
	for (int attempt = 0; attempt <= m_iSpawnerCount; ++attempt)
	{
		const int index = RANDOM_LONG(0, m_iSpawnerCount - 1);
		if (!m_hSpawners[index])
			continue;
		CGateOfBabylonSpawner* spawner =
			static_cast<CGateOfBabylonSpawner*>(static_cast<CBaseEntity*>(m_hSpawners[index]));
		if (spawner && spawner->FireBolts())
		{
			fired = true;
			break;
		}
	}

	if (fired)
	{
		SendWeaponAnim(RANDOM_LONG(GOB_ATTACK1_HIT, GOB_ATTACK3_HIT));
		m_pPlayer->SetAnimation(PLAYER_ATTACK1);
	}
	else
		PlayEmptySound(false);

	m_flNextPrimaryAttack = UTIL_WeaponTimeBase() + 0.1f;
	m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + 1.0f;
}

void CGateOfBabylon::SecondaryAttack()
{
	if (m_iSpawnerCount == MAX_GOB_SPAWNERS)
	{
		RemoveSpawners();
	}
	else if (m_iSpawnerCount < MAX_GOB_SPAWNERS)
	{
		const int index = m_iSpawnerCount;
		if (m_hSpawners[index])
			UTIL_Remove(m_hSpawners[index]);
		m_hSpawners[index] = CGateOfBabylonSpawner::Create(this, index);
		if (m_hSpawners[index])
			++m_iSpawnerCount;
	}

	pev->nextthink = UTIL_WeaponTimeBase() + 1.0f;
	m_flNextSecondaryAttack = UTIL_WeaponTimeBase() + 1.0f;
}

void CGateOfBabylon::WeaponIdle()
{
	ResetEmptySound();
	if (m_flTimeWeaponIdle >= UTIL_WeaponTimeBase())
		return;
	m_flTimeWeaponIdle = UTIL_WeaponTimeBase() +
		UTIL_SharedRandomFloat(m_pPlayer->random_seed, 10.0f, 15.0f);
	SendWeaponAnim(GOB_IDLE);
}

bool CGateOfBabylon::IntersectsOtherSpawner(CGateOfBabylonSpawner* spawner)
{
	for (int i = 0; i < m_iSpawnerCount; ++i)
	{
		if (!m_hSpawners[i])
			continue;
		const CGateOfBabylonSpawner* other =
			static_cast<const CGateOfBabylonSpawner*>(static_cast<CBaseEntity*>(m_hSpawners[i]));
		if (other && other != spawner && spawner->Intersects(other))
			return true;
	}
	return false;
}

} // namespace

// Expose the Gate bolt interaction to the Gravity Gun without adding a
// virtual hook to Featureful CBaseEntity or changing the SDK entity ABI.
float GunmodGateOfBabylon_TouchGravGun(CBaseEntity* target, CBaseEntity* attacker, int stage)
{
	if (!target || !target->pev || !FClassnameIs(target->pev, "gateofbabylon_bolt"))
		return 0.0f;
	return static_cast<CGateOfBabylonBolt*>(target)->TouchGravGun(attacker, stage);
}
