#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "combat.h"
#include "monsters.h"
#include "soundent.h"

#include <vector>
#include "ar2ball.h"


namespace
{
std::vector<edict_t*> SnapshotExistingGibs()
{
	std::vector<edict_t*> existing;
	for (int index = 1; index < gpGlobals->maxEntities; ++index)
	{
		edict_t* entity = g_engfuncs.pfnPEntityOfEntIndex(index);
		if (!entity || entity->free || !entity->v.classname)
			continue;
		if (strcmp(STRING(entity->v.classname), "gib") == 0)
			existing.push_back(entity);
	}
	return existing;
}

bool WasExistingGib(edict_t* entity, const std::vector<edict_t*>& existing)
{
	for (edict_t* previous : existing)
	{
		if (previous == entity)
			return true;
	}
	return false;
}

// Featureful intentionally has no DMG_DISINTEGRATE handling in its shared
// monster death path. Reproduce Gunmod's short-lived glowing-gib treatment
// only for gibs created synchronously by this AR2 impact.
void ApplyAR2DisintegrationGibVisuals(const std::vector<edict_t*>& existing)
{
	for (int index = 1; index < gpGlobals->maxEntities; ++index)
	{
		edict_t* entity = g_engfuncs.pfnPEntityOfEntIndex(index);
		if (!entity || entity->free || !entity->v.classname ||
			strcmp(STRING(entity->v.classname), "gib") != 0 ||
			WasExistingGib(entity, existing))
			continue;

		CGib* gib = static_cast<CGib*>(CBaseEntity::Instance(entity));
		if (!gib || !gib->pev)
			continue;

		gib->m_lifeTime = 0.3f;
		gib->pev->renderfx = kRenderFxGlowShell;
		gib->pev->renderamt = 100;
		gib->pev->rendermode = kRenderTransTexture;
		gib->pev->solid = SOLID_NOT;
		gib->pev->nextthink = gpGlobals->time + 0.1f;
		gib->SetThink(&CBaseEntity::SUB_FadeOut);
	}
}
}

LINK_ENTITY_TO_CLASS(ar2grenade, CAR2Ball)

TYPEDESCRIPTION CAR2Ball::m_SaveData[] =
{
	DEFINE_FIELD(CAR2Ball, m_flFuseTime, FIELD_TIME),
	DEFINE_FIELD(CAR2Ball, m_flNextDirectHit, FIELD_TIME),
	DEFINE_FIELD(CAR2Ball, m_flLastSound, FIELD_TIME),
	DEFINE_FIELD(CAR2Ball, m_fRegisteredSound, FIELD_BOOLEAN),
	DEFINE_FIELD(CAR2Ball, m_fGravGunSound, FIELD_BOOLEAN),
	DEFINE_FIELD(CAR2Ball, m_iShockWaveTexture, FIELD_INTEGER),
};

IMPLEMENT_SAVERESTORE(CAR2Ball, CBaseEntity)

void CAR2Ball::Precache()
{
	m_iShockWaveTexture = PRECACHE_MODEL("sprites/shockwave.spr");
	PRECACHE_MODEL("models/ar2grenade.mdl");

	PRECACHE_SOUND("ar2/ar2launch1.wav");
	PRECACHE_SOUND("ar2/ar2launch2.wav");
	PRECACHE_SOUND("ar2/ar2gravgun.wav");
	PRECACHE_SOUND("ar2/ar2strike1.wav");
	PRECACHE_SOUND("ar2/ar2strike2.wav");
	PRECACHE_SOUND("ar2/ar2bounce1.wav");
	PRECACHE_SOUND("ar2/ar2bounce2.wav");
	PRECACHE_SOUND("ar2/ar2explosion.wav");
}

void CAR2Ball::Spawn()
{
	// Precache is performed by UTIL_PrecacheOther("ar2grenade") during
	// weapon precache. Do not call PRECACHE_* again when a sphere is fired.

	pev->classname = MAKE_STRING("ar2grenade");
	pev->movetype = MOVETYPE_BOUNCE;
	pev->solid = SOLID_BBOX;
	pev->takedamage = DAMAGE_YES;
	pev->dmg = 60.0f;
	pev->gravity = 0.0005f;
	pev->friction = 0.0f;
	pev->sequence = RANDOM_LONG(3, 6);
	pev->framerate = 1.0f;
	pev->effects |= EF_LIGHT;
	pev->rendermode = kRenderTransAdd;
	pev->renderfx = kRenderFxDistort;
	pev->renderamt = 256;

	SET_MODEL(ENT(pev), "models/ar2grenade.mdl");
	UTIL_SetSize(pev, Vector(-4, -4, -4), Vector(4, 4, 4));
	UTIL_SetOrigin(pev, pev->origin);

	pev->avelocity.x = RANDOM_LONG(-1000, 1000);
	pev->avelocity.y = RANDOM_LONG(-1000, 1000);

	m_flFuseTime = gpGlobals->time + 5.0f;
	m_flNextDirectHit = 0.0f;
	m_flLastSound = 0.0f;
	m_fRegisteredSound = false;
	m_fGravGunSound = false;

	SetTouch(&CAR2Ball::AR2Touch);
	SetThink(&CAR2Ball::AR2Think);
	pev->nextthink = gpGlobals->time + 0.1f;
}

CAR2Ball* CAR2Ball::Shoot(CBaseEntity* owner, const Vector& origin, const Vector& velocity, float fuseTime)
{
	if (!owner)
		return nullptr;

	CAR2Ball* ball = static_cast<CAR2Ball*>(CBaseEntity::Create(
		"ar2grenade", origin, UTIL_VecToAngles(velocity), owner->edict()));
	if (!ball)
		return nullptr;

	UTIL_SetOrigin(ball->pev, origin);
	ball->pev->velocity = velocity;
	ball->pev->angles = UTIL_VecToAngles(velocity);
	ball->pev->owner = owner->edict();
	ball->m_flFuseTime = gpGlobals->time + fuseTime;

	if (fuseTime < 0.1f)
	{
		ball->pev->nextthink = gpGlobals->time;
		ball->pev->velocity = g_vecZero;
	}

	switch (RANDOM_LONG(0, 2))
	{
	case 0:
		EMIT_SOUND(ENT(ball->pev), CHAN_VOICE, "ar2/ar2launch1.wav", 1.0f, ATTN_NORM);
		break;
	case 1:
		EMIT_SOUND(ENT(ball->pev), CHAN_VOICE, "ar2/ar2launch2.wav", 1.0f, ATTN_NORM);
		break;
	}

	return ball;
}

TakeDamageResult CAR2Ball::TakeDamage(entvars_t* pevInflictor, entvars_t*, const DamageInfo& damageInfo)
{
	// The sphere is damageable as a physics object: incoming damage changes
	// its trajectory rather than reducing a conventional health pool.
	if (pevInflictor)
	{
		const Vector impulseDirection = pevInflictor->origin - pev->origin;
		pev->velocity += impulseDirection * (damageInfo.damage / -7.0f);
	}
	pev->avelocity.x = pev->avelocity.x * 0.5f + RANDOM_FLOAT(-100.0f, 100.0f);
	return TakeDamageResult();
}

float CAR2Ball::TouchGravGun(CBaseEntity* attacker, int stage)
{
	if (!attacker || !attacker->pev)
		return 0.0f;

	// Transfer kill attribution when the sphere changes hands.
	pev->owner = attacker->edict();

	if (stage == 1)
	{
		m_flFuseTime = gpGlobals->time + 20.0f;
	}
	else if (stage == 2 && gpGlobals->time - m_flFuseTime < 15.0f)
	{
		// Match Gunmod's fuse refresh window while the sphere is held.
		m_flFuseTime = gpGlobals->time + 20.0f;
		if (!m_fGravGunSound)
		{
			EMIT_SOUND_DYN(ENT(pev), CHAN_VOICE, "ar2/ar2gravgun.wav",
				0.2f, ATTN_NORM, 0, 70 + RANDOM_LONG(0, 34));
			m_fGravGunSound = true;
		}
	}
	else if (stage == 3)
	{
		m_flFuseTime = gpGlobals->time + 6.0f;
		switch (RANDOM_LONG(0, 2))
		{
		case 0:
			EMIT_SOUND(ENT(pev), CHAN_VOICE, "ar2/ar2launch1.wav", 1.0f, ATTN_NORM);
			break;
		case 1:
			EMIT_SOUND(ENT(pev), CHAN_VOICE, "ar2/ar2launch2.wav", 1.0f, ATTN_NORM);
			break;
		}
		m_fGravGunSound = false;
	}

	return 1600.0f;
}

void CAR2Ball::AR2Touch(CBaseEntity* other)
{
	if (!other || other->edict() == pev->owner)
		return;

	// Keep the original touch debounce even when the touched entity is not
	// damageable. TraceAttack itself safely ignores entities with takedamage off.
	if (m_flNextDirectHit < gpGlobals->time)
	{
		entvars_t* ownerVars = FNullEnt(pev->owner) ? pev : VARS(pev->owner);
		TraceResult trace = UTIL_GetGlobalTrace();
		CBaseMonster* hitMonster = other->MyMonsterPointer();
		const bool wasLivingMonster = hitMonster &&
			hitMonster->pev->deadflag == DEAD_NO && hitMonster->pev->health > 0.0f;
		const std::vector<edict_t*> existingGibs =
			wasLivingMonster ? SnapshotExistingGibs() : std::vector<edict_t*>();

		// Preserve the original attribution with Featureful's explicit
		// inflictor/attacker API: the sphere inflicts the damage, while its
		// current owner receives kill credit (including after gravgun pickup).
		ClearMultiDamage();
		other->TraceAttack(pev, ownerVars,
			DamageInfo(2500.0f, DMG_CLUB | DMG_DISINTEGRATE),
			gpGlobals->v_forward, &trace);
		ApplyMultiDamage(pev, ownerVars);

		if (wasLivingMonster &&
			(hitMonster->pev->deadflag != DEAD_NO || hitMonster->pev->health <= 0.0f))
		{
			ApplyAR2DisintegrationGibVisuals(existingGibs);
		}

		if (other->IsPlayer() || other->IsMoving())
		{
			pev->velocity = gpGlobals->v_forward.Normalize() * 1600.0f;
			switch (RANDOM_LONG(0, 2))
			{
			case 0:
				EMIT_SOUND(ENT(pev), CHAN_VOICE, "ar2/ar2strike1.wav", 1.0f, ATTN_NORM);
				break;
			case 1:
				EMIT_SOUND(ENT(pev), CHAN_VOICE, "ar2/ar2strike2.wav", 1.0f, ATTN_NORM);
				break;
			}
			m_fGravGunSound = false;
			m_flLastSound = gpGlobals->time;
		}
		m_flNextDirectHit = gpGlobals->time + 0.03f;
	}

	if (pev->velocity.IsLengthLessThanOrEqual(0.0f))
		pev->velocity.z += 100.0f;

	if (!m_fRegisteredSound && pev->velocity.Length() <= 60.0f)
	{
		InsertAISound(bits_SOUND_DANGER, pev->origin, pev->dmg / 0.4f, 0.3f);
		m_fRegisteredSound = true;
	}

	if (gpGlobals->time - m_flLastSound > 0.12f)
	{
		switch (RANDOM_LONG(0, 2))
		{
		case 0:
			EMIT_SOUND(ENT(pev), CHAN_VOICE, "ar2/ar2bounce1.wav", 0.5f, ATTN_NORM);
			break;
		case 1:
			EMIT_SOUND(ENT(pev), CHAN_VOICE, "ar2/ar2bounce2.wav", 0.5f, ATTN_NORM);
			break;
		}
		m_fGravGunSound = false;
		m_flLastSound = gpGlobals->time;
	}

	pev->framerate = pev->velocity.Length() / 200.0f;
	if (pev->framerate > 0.8f)
		pev->framerate = 0.8f;
	if (pev->framerate < 0.1f)
		pev->framerate = 0.1f;

	pev->effects |= EF_BRIGHTLIGHT;
	pev->velocity += other->pev->velocity;
}

void CAR2Ball::AR2Think()
{
	if (!IsInWorld())
	{
		UTIL_Remove(this);
		return;
	}

	pev->nextthink = gpGlobals->time + 0.1f;

	if (m_flFuseTime - 1.0f < gpGlobals->time)
	{
		InsertAISound(bits_SOUND_DANGER,
			pev->origin + pev->velocity * (m_flFuseTime - gpGlobals->time), 400, 0.1f);
	}

	if (m_flFuseTime <= gpGlobals->time)
	{
		pev->renderfx = kRenderFxExplode;
		SetThink(&CAR2Ball::Detonate);
	}
	if (pev->waterlevel != 0)
		SetThink(&CAR2Ball::Detonate);

	pev->effects &= ~EF_BRIGHTLIGHT;
}

void CAR2Ball::Detonate()
{
	TraceResult trace;
	const Vector start = pev->origin + Vector(0, 0, 8);
	UTIL_TraceLine(start, start + Vector(0, 0, -40), ignore_monsters, ENT(pev), &trace);
	Explode(&trace);
}

void CAR2Ball::Explode(const TraceResult* trace)
{
	if (!trace)
		return;

	pev->model = iStringNull;
	pev->solid = SOLID_NOT;
	pev->takedamage = DAMAGE_NO;

	if (trace->flFraction != 1.0f)
		pev->origin = trace->vecEndPos + trace->vecPlaneNormal * (pev->dmg - 24.0f) * 0.6f;

	MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY, pev->origin);
		WRITE_BYTE(TE_BEAMCYLINDER);
		WRITE_COORD(pev->origin.x);
		WRITE_COORD(pev->origin.y);
		WRITE_COORD(pev->origin.z + 16.0f);
		WRITE_COORD(pev->origin.x);
		WRITE_COORD(pev->origin.y);
		WRITE_COORD(pev->origin.z + 16.0f + 384.0f / 0.2f);
		WRITE_SHORT(m_iShockWaveTexture);
		WRITE_BYTE(0);
		WRITE_BYTE(0);
		WRITE_BYTE(2);
		WRITE_BYTE(16);
		WRITE_BYTE(0);
		WRITE_BYTE(255);
		WRITE_BYTE(255);
		WRITE_BYTE(255);
		WRITE_BYTE(255);
		WRITE_BYTE(0);
	MESSAGE_END();

	MESSAGE_BEGIN(MSG_PAS, SVC_TEMPENTITY, pev->origin);
		WRITE_BYTE(TE_BEAMCYLINDER);
		WRITE_COORD(pev->origin.x);
		WRITE_COORD(pev->origin.y);
		WRITE_COORD(pev->origin.z + 16.0f);
		WRITE_COORD(pev->origin.x);
		WRITE_COORD(pev->origin.y);
		WRITE_COORD(pev->origin.z + 16.0f + (384.0f / 2.0f) / 0.2f);
		WRITE_SHORT(m_iShockWaveTexture);
		WRITE_BYTE(0);
		WRITE_BYTE(0);
		WRITE_BYTE(2);
		WRITE_BYTE(16);
		WRITE_BYTE(0);
		WRITE_BYTE(255);
		WRITE_BYTE(255);
		WRITE_BYTE(255);
		WRITE_BYTE(255);
		WRITE_BYTE(0);
	MESSAGE_END();

	InsertAISound(bits_SOUND_COMBAT, pev->origin, NORMAL_EXPLOSION_VOLUME, 3.0f);

	entvars_t* ownerVars = FNullEnt(pev->owner) ? nullptr : VARS(pev->owner);
	pev->owner = nullptr;

	// Preserve Gunmod's unusual two-band blast: heavy close-range damage
	// and a lighter, wider shockwave.
	::RadiusDamage(pev->origin, pev, ownerVars,
		RadiusDamageInfo(DamageInfo(30.0f, DMG_SHOCK), 200.0f));
	::RadiusDamage(pev->origin, pev, ownerVars,
		RadiusDamageInfo(DamageInfo(200.0f, DMG_SHOCK), 30.0f));

	EMIT_SOUND(ENT(pev), CHAN_VOICE, "ar2/ar2explosion.wav", 1.0f, ATTN_NORM);

	pev->effects |= EF_NODRAW;
	SetThink(&CBaseEntity::SUB_Remove);
	SetTouch(nullptr);
	pev->velocity = g_vecZero;
	pev->nextthink = gpGlobals->time + 0.3f;
}
