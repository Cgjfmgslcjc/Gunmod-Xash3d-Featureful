/***
Created by Solexid
*
****/



#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "monsters.h"
#include "soundent.h"
#include "weapons.h"
#include "gunmod_weapon_ids.h"
#include "nodes.h"
#include "effects.h"
#include "customentity.h"
#include "gamerules.h"
#include "gunmod_rules.h"
#include "prop.h"
#include "ar2ball.h"
#include "flying_crowbar.h"
#include "gateofbabylon.h"

#include <vector>
#include <cmath>

#define	GRAV_BEAM_SPRITE_PRIMARY_VOLUME		30
#define GRAV_BEAM_SPRITE		"sprites/xbeam3.spr"
#define GRAV_FLARE_SPRITE		"sprites/hotglow.spr"
#define GRAV_SOUND_OFF			"buttons/latchunlocked1.wav"
#define GRAV_SOUND_RUN			"weapons/mine_activate.wav"
#define GRAV_SOUND_FAILRUN		"houndeye/he_die3.wav"
#define GRAV_SOUND_STARTUP		"weapons/gauss2.wav"
#define EGON_SWITCH_NARROW_TIME			0.75			// Time it takes to switch fire modes


static void GunmodClearGravGunOwnerMarker(CBaseEntity* target, CBaseEntity* player)
{
	if (!target || !target->pev || !player || !player->pev)
		return;

	// iuser4 is shared engine state. Clear it only when it still identifies
	// this player's Gravity Gun, never when ownership has changed.
	if (target->pev->iuser4 == ENTINDEX(player->edict()))
		target->pev->iuser4 = 0;
}

static bool GunmodIsPickupEntityClass(const char* classname)
{
	if (!classname)
		return false;

	// GoldSrc world pickups commonly use trigger solids. Restrict this
	// exception to actual pickup class families so map triggers remain
	// ineligible for Gravity Gun acquisition.
	return !strncmp(classname, "weapon_", 7) ||
		!strncmp(classname, "ammo_", 5) ||
		!strncmp(classname, "item_", 5) ||
		!strcmp(classname, "weaponbox");
}

static void GunmodAlignDroppedEntityToGround(CBaseEntity* entity)
{
	if (!entity || !entity->pev || !entity->edict())
		return;

	TraceResult trace;
	const Vector traceStart = entity->pev->origin + Vector(0.0f, 0.0f, 8.0f);
	const Vector traceEnd = entity->pev->origin - Vector(0.0f, 0.0f, 128.0f);
	UTIL_TraceLine(traceStart, traceEnd, ignore_monsters, entity->edict(), &trace);
	if (trace.flFraction >= 1.0f || trace.fAllSolid || trace.vecPlaneNormal.z < 0.25f)
		return;

	// Once the object has fully settled, align its local up axis to the
	// supporting surface while retaining its release heading projected onto
	// that surface. This restores the Gravity Gun's landing-pose correction.
	const float radiansToDegrees = 57.29577951308232f;
	const Vector normal = trace.vecPlaneNormal.Normalize();
	// Preserve the entity's CURRENT yaw, not the heading captured when it
	// was released. Gravity Gun spin/impact rotation can legitimately change
	// yaw while the object is bouncing and sliding.
	UTIL_MakeVectors(Vector(0.0f, entity->pev->angles.y, 0.0f));
	Vector yawHeading = gpGlobals->v_forward;
	Vector forward = yawHeading - normal * DotProduct(yawHeading, normal);
	if (forward.LengthSqr() < 0.0001f)
	{
		Vector rightFallback = gpGlobals->v_right - normal * DotProduct(gpGlobals->v_right, normal);
		forward = CrossProduct(normal, rightFallback);
	}
	if (forward.LengthSqr() < 0.0001f)
		return;

	forward = forward.Normalize();
	Vector right = CrossProduct(forward, normal).Normalize();
	const float horizontalLength = sqrt(forward.x * forward.x + forward.y * forward.y);
	entity->pev->angles.x = static_cast<float>(atan2(-forward.z, horizontalLength) * radiansToDegrees);
	entity->pev->angles.y = static_cast<float>(atan2(forward.y, forward.x) * radiansToDegrees);
	entity->pev->angles.z = static_cast<float>(atan2(-right.z, normal.z) * radiansToDegrees);
	entity->pev->avelocity = g_vecZero;
	entity->pev->fixangle = 1;
}

class CGravGunDropAlign : public CBaseEntity
{
public:
	EHANDLE m_hTarget;
	float m_flExpireTime;
	float m_flOriginalFriction;
	int m_iOriginalMoveType;
	int m_iOriginalSolid;
	int m_iRestFrames;
	Vector m_vecPreviousVelocity;

	void Spawn() override
	{
		pev->classname = MAKE_STRING("gunmod_gravgun_dropalign");
		pev->solid = SOLID_NOT;
		pev->movetype = MOVETYPE_NONE;
		m_flExpireTime = gpGlobals->time + 8.0f;
		m_flOriginalFriction = 1.0f;
		m_iOriginalMoveType = MOVETYPE_TOSS;
		m_iRestFrames = 0;
		m_vecPreviousVelocity = g_vecZero;
		SetThink(&CGravGunDropAlign::AlignThink);
		pev->nextthink = gpGlobals->time + 0.05f;
	}

	void RestoreMovementType()
	{
		if (!m_hTarget || !m_hTarget->pev)
			return;
		m_hTarget->pev->movetype = m_iOriginalMoveType;
		m_hTarget->pev->solid = m_iOriginalSolid;
		m_hTarget->pev->friction = m_flOriginalFriction;

		// Changing SOLID_TRIGGER/SOLID_BBOX directly leaves the edict in
		// whichever engine area-node list it was linked into previously.
		// Relink it immediately so the trigger list and clipping list agree.
		UTIL_SetOrigin(m_hTarget->pev, m_hTarget->pev->origin);
	}

	void EXPORT AlignThink()
	{
		if (!m_hTarget || !m_hTarget->pev || FBitSet(m_hTarget->pev->flags, FL_KILLME))
		{
			UTIL_Remove(this);
			return;
		}

		if (gpGlobals->time >= m_flExpireTime)
		{
			RestoreMovementType();
			UTIL_Remove(this);
			return;
		}

		const float frameTime = 0.05f;
		const Vector velocityBeforeContact = m_vecPreviousVelocity;
		Vector velocity = m_hTarget->pev->velocity;
		const Vector velocityChange = velocity - velocityBeforeContact;

		// Detect a real impact from the velocity discontinuity. Gravity alone
		// changes velocity only slightly over one monitor interval, so it does
		// not trigger this response. Apply restitution once per impact rather
		// than multiplying vertical speed on every grounded think.
		if (velocityBeforeContact.LengthSqr() > 10000.0f &&
			velocityChange.LengthSqr() > 6400.0f)
		{
			const Vector contactNormal = velocityChange.Normalize();
			const float normalSpeed = DotProduct(velocity, contactNormal);
			const Vector normalVelocity = contactNormal * normalSpeed;
			const Vector tangentVelocity = velocity - normalVelocity;
			const float restitution = 0.45f;
			const float impactFriction = 0.75f;
			velocity = normalVelocity * restitution + tangentVelocity * impactFriction;

			// Kill only tiny rebound energy; retain enough normal velocity for
			// several visible, progressively smaller hops after a hard throw.
			if (fabs(normalSpeed) < 22.0f)
				velocity -= normalVelocity * restitution;
			m_hTarget->pev->velocity = velocity;
		}

		if (FBitSet(m_hTarget->pev->flags, FL_ONGROUND))
		{
			// Some pickup entities use a trigger hull and their engine touch
			// path can report ground contact without retaining a rebound speed.
			// Recover the incoming vertical speed sampled before contact and
			// provide a small, damped floor bounce. Native MOVETYPE_BOUNCE
			// objects that already left the floor never enter this fallback.
			const float incomingZ = m_vecPreviousVelocity.z;
			if (incomingZ < -55.0f)
			{
				m_hTarget->pev->velocity.z = fabs(incomingZ) * 0.42f;
				m_hTarget->pev->flags &= ~FL_ONGROUND;
				m_iRestFrames = 0;
			}
			else
			{
				// Continuous ground drag is time-based and deliberately mild.
				// The old per-think 0.68 multiplier acted 20 times per second
				// and made objects lose all sliding energy almost immediately.
				const float groundDrag = exp(-1.5f * frameTime);
				m_hTarget->pev->velocity.x *= groundDrag;
				m_hTarget->pev->velocity.y *= groundDrag;
				m_hTarget->pev->avelocity = m_hTarget->pev->avelocity * exp(-2.0f * frameTime);

				if (fabs(m_hTarget->pev->velocity.z) < 12.0f)
					m_hTarget->pev->velocity.z = 0.0f;

				velocity = m_hTarget->pev->velocity;
				const float speedSqr = velocity.LengthSqr();
				if (speedSqr > 1.0f)
				{
					// While the object is in ground contact and still moving faster
					// than 1 unit/s, keep correcting its pose to the support plane.
					// Airborne motion is deliberately left to native bounce physics.
					GunmodAlignDroppedEntityToGround(m_hTarget);
					m_iRestFrames = 0;
				}
				else
				{
					// Below 1 unit/s, remove the remaining numerical drift and let
					// several quiet samples confirm that the object has settled.
					m_hTarget->pev->velocity = g_vecZero;
					m_hTarget->pev->avelocity = g_vecZero;
					++m_iRestFrames;
				}

				// Four consecutive quiet samples (about 0.2 s) confirm rest.
				if (m_iRestFrames >= 4)
				{
					GunmodAlignDroppedEntityToGround(m_hTarget);
					RestoreMovementType();
					UTIL_Remove(this);
					return;
				}
			}
		}
		else
		{
			m_iRestFrames = 0;
		}
		m_vecPreviousVelocity = m_hTarget->pev->velocity;

		pev->nextthink = gpGlobals->time + 0.05f;
	}
};
LINK_ENTITY_TO_CLASS(gunmod_gravgun_dropalign, CGravGunDropAlign);

static void GunmodScheduleDropAlignment(CBaseEntity* target)
{
	if (!target || !target->pev || FBitSet(target->pev->flags, FL_KILLME))
		return;

	// CProp already owns its complete bounce/touch/settling lifecycle through
	// BounceTouch() and AngleThink(). A second drop monitor would damp its
	// velocity and rewrite its orientation concurrently with that native
	// prop logic, producing conflicting landing behavior.
	const char* targetClass = STRING(target->pev->classname);
	if (targetClass && !strcmp(targetClass, "prop"))
		return;

	CGravGunDropAlign* monitor = GetClassPtr((CGravGunDropAlign*)nullptr);
	monitor->Spawn();
	monitor->m_hTarget = target;
	monitor->m_iOriginalMoveType = target->pev->movetype;
	monitor->m_iOriginalSolid = target->pev->solid;
	monitor->m_flOriginalFriction = target->pev->friction;
	monitor->m_vecPreviousVelocity = target->pev->velocity;

	// MOVETYPE_TOSS stops dead on its first ground contact. Temporarily use
	// GoldSrc's native bounce physics while the dropped object lands/slides.
	// Trigger-based pickups (weapon_*, item_*, ammo_*) do not collide with the
	// world while SOLID_TRIGGER, so promote them to SOLID_BBOX for the flight.
	if (target->pev->movetype == MOVETYPE_TOSS ||
		target->pev->movetype == MOVETYPE_FLY ||
		target->pev->movetype == MOVETYPE_STEP)
	{
		// A Gravity Gun launch is a physics impulse, not merely a velocity
		// assignment. Normalize ordinary movable entities to native bounce
		// physics so gravity, collision response and ground contact all run.
		target->pev->movetype = MOVETYPE_BOUNCE;
		if (target->pev->solid == SOLID_TRIGGER)
		{
			target->pev->solid = SOLID_BBOX;
			// Re-link after changing the solid type; otherwise Xash may keep
			// this edict in the trigger list while treating it as a clip entity.
			UTIL_SetOrigin(target->pev, target->pev->origin);
		}
		target->pev->friction = 1.0f;
	}
}



static bool GunmodHasNativeProjectilePhysics(const char* classname)
{
	return classname &&
		(!strcmp(classname, "grenade") ||
		 !strcmp(classname, "monster_satchel") ||
		 !strcmp(classname, "mp5grenade"));
}

static float GunmodTouchGravGun(CBaseEntity* target, CBaseEntity* attacker, int stage)
{
	if (!target || !target->pev || !attacker || !attacker->pev)
		return 0.0f;

	if (FBitSet(target->pev->flags, FL_KILLME) ||
		FBitSet(target->pev->effects, EF_NODRAW))
		return 0.0f;

	const char* classname = STRING(target->pev->classname);
	if (classname && !strcmp(classname, "prop"))
	{
		const float speed = static_cast<CProp*>(target)->TouchGravGun(attacker, stage);
		if (stage == 3 && speed > 0.0f)
			GunmodScheduleDropAlignment(target);
		return speed;
	}
	if (classname && !strcmp(classname, "ar2grenade"))
		return static_cast<CAR2Ball*>(target)->TouchGravGun(attacker, stage);
	if (classname && !strcmp(classname, "gateofbabylon_bolt"))
		return GunmodGateBoltTouchGravGun(target, attacker, stage);
	if (target->IsPlayer())
	{
		if (target->pev->deadflag != DEAD_NO)
			return 0.0f;
		return (stage == 3 || CVAR_GET_FLOAT("mp_gravgun_players") != 0.0f) ? 200.0f : 0.0f;
	}
	if (FBitSet(target->pev->flags, FL_MONSTER))
	{
		if (target->pev->deadflag != DEAD_NO)
			return 0.0f;
		return (target->pev->maxs - target->pev->mins).Length() > 200.0f ? 0.0f : 700.0f;
	}
	if (target->pev->movetype == MOVETYPE_FOLLOW ||
		target->pev->movetype == MOVETYPE_NONE)
		return 0.0f;
	const char* targetClass = STRING(target->pev->classname);
	const bool isPushableBrush = targetClass && !strcmp(targetClass, "func_pushable");
	const bool isPickupEntity = GunmodIsPickupEntityClass(targetClass);

	if (target->pev->movetype == MOVETYPE_PUSHSTEP)
	{
		if (!isPushableBrush)
			return 0.0f;
		target->pev->framerate = 1.0f;
		return 200.0f;
	}
	// The fallback line trace can hit world brushes and map helper entities.
	// Never let those bypass GetCrossEnt's stricter candidate filtering.
	if (target->pev->solid != SOLID_BBOX &&
		target->pev->solid != SOLID_SLIDEBOX &&
		!(isPickupEntity && target->pev->solid == SOLID_TRIGGER))
		return 0.0f;
	if (target->pev->movetype != MOVETYPE_TOSS &&
		target->pev->movetype != MOVETYPE_BOUNCE &&
		target->pev->movetype != MOVETYPE_FLY &&
		target->pev->movetype != MOVETYPE_STEP)
		return 0.0f;
	// Keep the entity's original movement type while held. Converting every
	// MOVETYPE_TOSS object to MOVETYPE_BOUNCE made thrown objects keep bouncing
	// after release instead of following their normal toss physics.
	// Do not invoke pickup Touch callbacks while holding an item: doing
	// so would immediately collect batteries/weapons instead of carrying them.
	if (!isPickupEntity && stage == 2 &&
		(attacker->pev->origin - target->pev->origin).Length() < 90.0f)
		target->Touch(attacker);
	if (FBitSet(target->pev->flags, FL_KILLME))
		return 0.0f;

	// Use the same native bounce movement as Gunmod grenades and satchels.
	// A Gravity Gun launch must enter real physics for ordinary loose
	// entities, including objects whose map defaults are FLY or STEP.
	// Keep pickups, pushable BSP brushes and Gunmod-native projectiles on
	// their class-specific movement paths.
	if (stage == 3 && !isPushableBrush &&
		!GunmodHasNativeProjectilePhysics(targetClass) &&
		(target->pev->movetype == MOVETYPE_TOSS ||
		 target->pev->movetype == MOVETYPE_FLY ||
		 target->pev->movetype == MOVETYPE_STEP))
		GunmodScheduleDropAlignment(target);
	if (stage == 2)
	{
		UTIL_MakeVectors(attacker->pev->v_angle + attacker->pev->punchangle);
		Vector angles = UTIL_VecToAngles(gpGlobals->v_forward);
		target->pev->avelocity.x = UTIL_AngleDiff(UTIL_AngleMod(angles.x), UTIL_AngleMod(target->pev->angles.x)) * 10.0f;
		target->pev->avelocity.y = UTIL_AngleDiff(UTIL_AngleMod(angles.y), UTIL_AngleMod(target->pev->angles.y)) * 10.0f;
		target->pev->avelocity.z = UTIL_AngleDiff(UTIL_AngleMod(angles.z), UTIL_AngleMod(target->pev->angles.z)) * 10.0f;
	}
	if (stage == 3)
		target->pev->avelocity.y = target->pev->avelocity.y * 1.5f + RANDOM_FLOAT(-100.0f, 100.0f);
	return 400.0f;
}

enum gravgun_anim_e {
	GRAV_ANIM_IDLE = 0,
	GRAV_ANIM_IDLE2,
	GRAV_ANIM_FIDGET,
	GRAV_ANIM_SPINUP,
	GRAV_ANIM_SPIN,
	GRAV_ANIM_FIRE,
	GRAV_ANIM_FIRE2,
	GRAV_ANIM_HOLSTER,
	GRAV_ANIM_DRAW
};


class CGravGun : public CBasePlayerWeapon
{
public:
	int WeaponId() const override { return WEAPON_GRAVGUN; }
	bool IsEnabledInMod() override
	{
#ifndef CLIENT_DLL
		GunmodRules_RegisterCVars();
		return GunmodRules_CustomWeaponsEnabled();
#else
		return true;
#endif
	}
	bool UseDecrement() override { return false; }
	WeaponParameters GetDefaultParameters() const override
	{
		WeaponParameters params;
		params.maxClip = WEAPON_NOCLIP;
		params.viewModel = "models/v_gravcannon.mdl";
		params.playerModel = "models/p_gravcannon.mdl";
		params.worldModel = "models/w_gravcannon.mdl";
		params.playerAnimExt = "gauss";
		params.priority = 20;
		// ItemPostFrame clears IN_ATTACK2 unless secondary fire is enabled.
		params.secondaryFireType = SecondaryFireType::ALTERNATIVE_FIRE;
		return params;
	}

	float m_flLastCmd;
	void Spawn() override;
	void Precache() override;
	int iItemSlot() { return 4; }
	bool GetItemInfo(ItemInfo *p) override;
	bool AddToPlayer(CBasePlayer *pPlayer) override;
	int m_iStage;
	bool Deploy() override;
	void Holster() override;
	int m_iGrabFailures;
	EHANDLE m_hAimentEntity;
	void UpdateEffect(const Vector &startPoint, const Vector &endPoint, float timeBlend);
	CBaseEntity *	TraceForward(CBaseEntity *pMe, float radius);
	void CreateEffect(void);
	void DestroyEffect(void);
	void EndAttack(void);
	void StopGrab(bool stopVelocity);
	void Attack(void);
	void Attack2(void);
	void PrimaryAttack(void) override;
	void SecondaryAttack(void) override;
	void WeaponIdle(void) override;
	void Pull(CBaseEntity* ent);
	void GravAnim(int iAnim, int skiplocal, int body);
	Vector PredictTarget( float length );
	CBaseEntity *GetCrossEnt( Vector gunpos, Vector aim, float radius );
	float m_flNextGravgunAttack;
	float m_flAmmoUseTime;// since we use < 1 point of ammo per update, we subtract ammo on a timer.
	bool m_bAttack2Latched{false}; // one grab/release toggle per physical press
	bool m_bAttack2SearchAttempted{false}; // only one target search per press


	void EXPORT GrabThink( void );
	void EXPORT PullThink( void );
	float Fire(const Vector &vecOrigSrc, const Vector &vecDir);

	bool HasAmmo(void);
	int Save(CSave& save) override;
	int Restore(CRestore& restore) override;
	static TYPEDESCRIPTION m_SaveData[];


	enum GRAV_FIREMODE { FIRE_NARROW, FIRE_WIDE };

	CBeam				*m_pBeam;
	CBeam				*m_pNoise;
	CSprite				*m_pSprite;

private:
	float				m_shootTime;
	GRAV_FIREMODE		m_fireMode;
	float				m_shakeTime;
	bool				m_deployed;
	float				m_fPushSpeed;
};

TYPEDESCRIPTION CGravGun::m_SaveData[] =
{
    DEFINE_FIELD(CGravGun, m_flLastCmd, FIELD_TIME),
    DEFINE_FIELD(CGravGun, m_iStage, FIELD_INTEGER),
    DEFINE_FIELD(CBasePlayerWeapon, m_fireState, FIELD_INTEGER),
    DEFINE_FIELD(CGravGun, m_iGrabFailures, FIELD_INTEGER),
    DEFINE_FIELD(CGravGun, m_hAimentEntity, FIELD_EHANDLE),
    DEFINE_FIELD(CGravGun, m_flNextGravgunAttack, FIELD_TIME),
    DEFINE_FIELD(CGravGun, m_fireMode, FIELD_INTEGER),
    DEFINE_FIELD(CGravGun, m_deployed, FIELD_BOOLEAN),
    DEFINE_FIELD(CGravGun, m_fPushSpeed, FIELD_FLOAT),
};

int CGravGun::Save(CSave& save)
{
    if (!CBasePlayerWeapon::Save(save))
        return 0;
    return save.WriteFields("CGravGun", this, m_SaveData, ARRAYSIZE(m_SaveData));
}

int CGravGun::Restore(CRestore& restore)
{
    if (!CBasePlayerWeapon::Restore(restore))
        return 0;

    const int result = restore.ReadFields("CGravGun", this, m_SaveData, ARRAYSIZE(m_SaveData));
    if (!result)
        return 0;

    // Beam/sprite entities are temporary and are removed during restore.
    // Clear the raw pointers before resetting the weapon state so no cleanup
    // path can dereference an entity from the previous level/save.
    m_pBeam = nullptr;
    m_pNoise = nullptr;
    m_pSprite = nullptr;

    // A held target may not survive a level transition. Release only this
    // Gravity Gun's ownership marker; do not alter the target's velocity.
    if (m_hAimentEntity && m_pPlayer)
        GunmodClearGravGunOwnerMarker(m_hAimentEntity, m_pPlayer);
    m_hAimentEntity = nullptr;

    // Restore must never resume a half-finished grab/charge using stale
    // target handles, think callbacks, or a button latch from the old map.
    m_iStage = 0;
    m_iGrabFailures = 0;
    m_fireState = FIRE_OFF;
    m_fireMode = FIRE_WIDE;
    m_flNextGravgunAttack = UTIL_WeaponTimeBase();
    m_flTimeWeaponIdle = UTIL_WeaponTimeBase();
    m_flLastCmd = gpGlobals->time;
    m_bAttack2Latched = false;
    m_bAttack2SearchAttempted = false;
    m_deployed = false;
    pev->fuser1 = 0.0f;
    SetThink(nullptr);
    pev->nextthink = 0.0f;

    return result;
}

LINK_WEAPON_TO_CLASS(weapon_gravgun, CGravGun);

void CGravGun::Spawn()
{
    m_pBeam = nullptr;
    m_pNoise = nullptr;
    m_pSprite = nullptr;
    m_hAimentEntity = nullptr;
    m_iStage = 0;
    m_iGrabFailures = 0;
    m_flLastCmd = gpGlobals->time;
    m_flNextGravgunAttack = 0.0f;
    m_flAmmoUseTime = 0.0f;
    m_shootTime = 0.0f;
    m_shakeTime = 0.0f;
    m_fPushSpeed = 0.0f;
    m_fireMode = FIRE_WIDE;
    m_fireState = FIRE_OFF;
    m_deployed = false;

	pev->classname = MAKE_STRING("weapon_gravgun");
	Precache();
	SetMyModel();
	SetInitialAmmoAmount();
	InitMaxClip();

	FallInit();// get ready to fall down.
}
#define CONST_MULT 10
#define CMD_MULT 100
Vector CGravGun::PredictTarget(float length)
{
	Vector predicted = m_pPlayer->pev->origin;
	float cmdtime = gpGlobals->time - m_flLastCmd;
	//ALERT( at_notice, "PredictTarget %f\n", cmdtime );

	// button-based prediction
	if( m_pPlayer->pev->button & IN_FORWARD )
		predicted = predicted + gpGlobals->v_forward * CONST_MULT + gpGlobals->v_forward * cmdtime * CMD_MULT;
	// do not predict back? it may hurt player
	//if( m_pPlayer->pev->button & IN_BACK )
		//predicted = predicted + gpGlobals->v_forward * -CONST_MULT / 2 + gpGlobals->v_forward * cmdtime * -CMD_MULT / 2;
	if( m_pPlayer->pev->button & IN_MOVELEFT )
		predicted = predicted + gpGlobals->v_right * -CONST_MULT + gpGlobals->v_right * cmdtime * -CMD_MULT;
	if( m_pPlayer->pev->button & IN_MOVERIGHT )
		predicted = predicted + gpGlobals->v_right * CONST_MULT + gpGlobals->v_right * cmdtime * CMD_MULT;

	// distance
	predicted = predicted + gpGlobals->v_forward * length;

	// velocity animation
	predicted = predicted + m_pPlayer->pev->velocity * cmdtime;
	return predicted;
}

void CGravGun::Precache(void)
{
	GunmodRules_RegisterCVars();
#ifndef CLIENT_DLL

#endif
	PRECACHE_MODEL("models/w_gravcannon.mdl");
	PRECACHE_MODEL("models/v_gravcannon.mdl");
	PRECACHE_MODEL("models/p_gravcannon.mdl");

	PRECACHE_MODEL("models/w_9mmclip.mdl");
	PRECACHE_SOUND("items/9mmclip1.wav");
	
	PRECACHE_SOUND(GRAV_SOUND_OFF);
	PRECACHE_SOUND(GRAV_SOUND_RUN); 
	PRECACHE_SOUND(GRAV_SOUND_FAILRUN);
	PRECACHE_SOUND(GRAV_SOUND_STARTUP);

	PRECACHE_MODEL(GRAV_BEAM_SPRITE);
	PRECACHE_MODEL("sprites/hotglow.spr");

	PRECACHE_SOUND("weapons/357_cock1.wav");
	PRECACHE_GENERIC("sprites/weapon_gravgun.txt");

}


bool CGravGun::Deploy(void)
{
	const WeaponParameters& params = MyParameters();
	m_deployed = false;
	m_bAttack2Latched = false;
	m_bAttack2SearchAttempted = false;
	m_fireState = FIRE_OFF;
	SetThink(NULL);
	return DefaultDeploy(ViewModelToDeploy(params.ViewModel()), params.PlayerModel(), GRAV_ANIM_DRAW, params.PlayerAnimExt());
}

bool CGravGun::AddToPlayer(CBasePlayer *pPlayer)
{
	return AddToPlayerDefault(pPlayer);
}



void CGravGun::Holster()
{
	StopGrab(true);
	m_flNextGravgunAttack = gpGlobals->time + 0.5;
	if (m_pPlayer)
		m_pPlayer->m_flNextAttack = gpGlobals->time + 0.5;
	GravAnim(GRAV_ANIM_HOLSTER,0,0);
	SetThink(NULL);
}

bool CGravGun::GetItemInfo(ItemInfo *p)
{
	p->iSlot = 0;
	p->iPosition = 3;
	return true;
}

bool CGravGun::HasAmmo(void)
{
	
	return true;
}



void CGravGun::Attack(void)
{
	pev->nextthink = gpGlobals->time + 1.1;
	m_flNextGravgunAttack = gpGlobals->time + 0.5;

	UTIL_MakeVectors(m_pPlayer->pev->v_angle + m_pPlayer->pev->punchangle);
	Vector vecAiming = gpGlobals->v_forward;
	Vector vecSrc = m_pPlayer->GetGunPosition();

	switch (m_fireState)
	{
	case FIRE_OFF:
	{
		m_fireMode = FIRE_WIDE;


		GravAnim(GRAV_ANIM_FIRE2, 1, 0);
		m_pPlayer->m_iWeaponVolume = 20;
		m_flTimeWeaponIdle = gpGlobals->time + 0.04;
		pev->fuser1 = gpGlobals->time + 0.1;
		
		m_iStage = 0;
		m_fireState = FIRE_CHARGE;
	}
	[[fallthrough]];

	case FIRE_CHARGE:
	{
		float dist = Fire(vecSrc, vecAiming);
		m_pPlayer->m_iWeaponVolume = 20;

		if (pev->fuser1 <= gpGlobals->time)
		{
			GravAnim(GRAV_ANIM_SPIN, 1, 0);
			pev->fuser1 = 1000;
			SetThink(NULL);
		}
		

		//CBaseEntity* crosent = TraceForward(m_pPlayer, 1000);
		CBaseEntity* crossent = m_hAimentEntity;
		if (m_hAimentEntity)
			GunmodClearGravGunOwnerMarker(m_hAimentEntity, m_pPlayer);
		m_hAimentEntity = NULL;
		if( !crossent )
			crossent = GetCrossEnt(vecSrc, gpGlobals->v_forward, dist + 30);

		// GunmodTouchGravGun(stage 3) changes movement type and angular
		// velocity; it is an action, not a pure eligibility query. Execute it
		// exactly once for each candidate so the launch impulse/spin is not
		// applied twice.
		m_fPushSpeed = crossent ? GunmodTouchGravGun(crossent, m_pPlayer, 3) : 0.0f;
		if( !crossent || m_fPushSpeed <= 0.0f )
		{
			crossent = TraceForward(m_pPlayer, 1000);
			m_fPushSpeed = crossent ? GunmodTouchGravGun(crossent, m_pPlayer, 3) : 0.0f;
		}
		if(crossent && m_fPushSpeed > 0.0f)
		{
			m_flNextGravgunAttack = gpGlobals->time + 0.8;
			DestroyEffect();
			m_fireMode = FIRE_WIDE;
			Vector origin = crossent->pev->origin;
			if(crossent->IsBSPModel())
				origin = VecBModelOrigin( crossent->pev );
			UpdateEffect( vecSrc, origin, 1 );


			EMIT_SOUND_DYN(ENT(pev), CHAN_VOICE, GRAV_SOUND_STARTUP, 0.1, ATTN_NORM, 0, 70 + RANDOM_LONG(0, 34));

			// Ordinary loose objects are switched to MOVETYPE_BOUNCE by
			// the validated stage-3 launch path above. Custom props and native
			// projectiles retain their class-specific physics.
			Vector pusher = vecAiming;
			pusher.x = pusher.x * m_fPushSpeed;
			pusher.y = pusher.y * m_fPushSpeed;
			pusher.z = pusher.z * m_fPushSpeed * 0.7;
			crossent->pev->velocity = pusher+m_pPlayer->pev->velocity;
		}
		else
		{
			EMIT_SOUND(ENT(pev), CHAN_WEAPON, "gravgun/dry.wav", 0.6, ATTN_NORM);
			crossent = NULL;
		}
		if (gpGlobals->time >= m_flNextGravgunAttack)
		{
			m_flNextGravgunAttack = gpGlobals->time + 0.7;
			EndAttack();
		}

	}
	
	m_flNextGravgunAttack = gpGlobals->time + 0.5;
	pev->nextthink = gpGlobals->time + 0.2;
	SetThink( &CGravGun::DestroyEffect );
	
	break;
	}

}
void CGravGun::GravAnim(int iAnim, int skiplocal, int body)
{

	m_pPlayer->pev->weaponanim = iAnim;



	MESSAGE_BEGIN(MSG_ONE, SVC_WEAPONANIM, NULL, m_pPlayer->pev);
	WRITE_BYTE(iAnim); // sequence number
	WRITE_BYTE(pev->body); // weaponmodel bodygroup.
	MESSAGE_END();
}

void CGravGun::Attack2(void)
{
	//if (temp) { temp = NULL; }
	//if(temp) return;
	UTIL_MakeVectors(m_pPlayer->pev->v_angle + m_pPlayer->pev->punchangle);
	Vector vecAiming = gpGlobals->v_forward;
	//Vector vecAiming = UTIL_GetAimVector(m_pPlayer->edict(), 1000);
	Vector vecSrc = m_pPlayer->GetGunPosition();

	switch (m_fireState)
	{
		case FIRE_OFF:
		{
			GravAnim(GRAV_ANIM_FIRE, 1, 0);
			m_pPlayer->m_iWeaponVolume = 20;

			m_fireState = FIRE_CHARGE;
			m_fireMode = FIRE_WIDE;

		}
		break;

		case FIRE_CHARGE:
		{
			float dist = Fire(vecSrc, vecAiming) + 30;
			m_flNextGravgunAttack = gpGlobals->time + 0.1;
			//ALERT( at_console, "dist: %f\n", dist );
			m_pPlayer->m_iWeaponVolume = 100;

			if (pev->fuser1 <= gpGlobals->time)
			{

				pev->fuser1 = 1000;
			}
			//CBaseEntity* crossent = TraceForward(m_pPlayer,500);
			CBaseEntity* crossent = GetCrossEnt(vecSrc, gpGlobals->v_forward, dist );
			if( !crossent || !(m_fPushSpeed = GunmodTouchGravGun(crossent, m_pPlayer, 0)) )
			{
				crossent = TraceForward(m_pPlayer, 1000);
				if( !crossent )
					EMIT_SOUND(ENT(pev), CHAN_WEAPON, "gravgun/dry.wav", 0.3, ATTN_NORM);
				else if( !(m_fPushSpeed = GunmodTouchGravGun(crossent, m_pPlayer, 0)) )
				{
					EMIT_SOUND(ENT(pev), CHAN_WEAPON, GRAV_SOUND_FAILRUN, 0.3, ATTN_NORM);
					crossent = NULL;
				}
			}
			if ( crossent ){
				if(m_fireMode != FIRE_NARROW)
					DestroyEffect();
				m_fireMode = FIRE_NARROW;
				Vector origin = crossent->pev->origin;
				if(crossent->IsBSPModel())
					origin = VecBModelOrigin( crossent->pev );
				UpdateEffect( vecSrc, origin, 1 );
				EMIT_SOUND_DYN(ENT(pev), CHAN_WEAPON, "gravgun/pickup.wav", 0.6, ATTN_NORM, 0, 70 + RANDOM_LONG(0, 34));
				if(GunmodTouchGravGun(crossent, m_pPlayer, 0))
				{
					m_iGrabFailures = 0;
					m_hAimentEntity = crossent;
					GravAnim(GRAV_ANIM_SPIN, 0, 0);
					SetThink( &CGravGun::PullThink );
					pev->nextthink = gpGlobals->time + 0.001;
				}

			}
			else
			{
				if( m_fireMode == FIRE_NARROW )
					DestroyEffect();

				m_fireMode = FIRE_WIDE;
			}
		}
		break;
	}

}
CBaseEntity *CGravGun::GetCrossEnt( Vector gunpos, Vector aim, float radius )
{
	edict_t		*pEdict = g_engfuncs.pfnPEntityOfEntIndex(1);
	edict_t		*pClosest = NULL;
	if (!pEdict || !m_pPlayer)
		return NULL;

	edict_t *player = m_pPlayer->edict();
	float bestForwardDistance = radius;

	for (int i = 1; i < gpGlobals->maxEntities; ++i, ++pEdict)
	{
		if (pEdict->free || pEdict == player)
			continue;

		const char* candidateClass = STRING(pEdict->v.classname);
		// Native projectiles retain their launcher/player in pev->owner.
		// They are valid Gravity Gun targets; only exclude player-owned
		// attachments and view helpers from the ordinary candidate pool.
		if (!GunmodHasNativeProjectilePhysics(candidateClass) &&
			!GunmodIsPickupEntityClass(candidateClass) &&
			(pEdict->v.owner == player || pEdict->v.aiment == player))
			continue;
		// World weapon pickups may also use weapon_* classnames. Do not
		// reject that namespace: player-held weapon entities are already
		// excluded by the owner/aiment check above.
		if (candidateClass && (!strcmp(candidateClass, "player") ||
			!strcmp(candidateClass, "viewmodel") ||
			!strcmp(candidateClass, "viewthing")))
			continue;
		const bool isPushableBrush = candidateClass && !strcmp(candidateClass, "func_pushable");
		const bool isKnownGunmodObject = candidateClass &&
			(!strcmp(candidateClass, "prop") ||
			 !strcmp(candidateClass, "ar2grenade") ||
			 !strcmp(candidateClass, "gateofbabylon_bolt"));
		const bool isPickupEntity = GunmodIsPickupEntityClass(candidateClass);
		const bool isPlayerOrMonster = (pEdict->v.flags & (FL_CLIENT | FL_MONSTER)) != 0;

		// Do not acquire arbitrary map entities (triggers, trains, invisible
		// helpers, etc.). Only accept real actors, explicit Gunmod physics
		// entities, pushable crates, or ordinary toss/bounce physics.
		if (FBitSet(pEdict->v.flags, FL_KILLME) ||
			FBitSet(pEdict->v.effects, EF_NODRAW) || pEdict->v.solid == SOLID_NOT)
			continue;
		if (!isPlayerOrMonster && !isKnownGunmodObject && !isPushableBrush &&
			pEdict->v.movetype != MOVETYPE_TOSS &&
			pEdict->v.movetype != MOVETYPE_BOUNCE &&
			pEdict->v.movetype != MOVETYPE_FLY &&
			pEdict->v.movetype != MOVETYPE_STEP)
			continue;
		if (pEdict->v.solid != SOLID_BBOX &&
			pEdict->v.solid != SOLID_SLIDEBOX &&
			!(isPickupEntity && pEdict->v.solid == SOLID_TRIGGER) &&
			!isPushableBrush)
			continue;
		// GoldSrc pushable crates use BSP/PUSHSTEP; allow only func_pushable.
		if ((pEdict->v.solid == SOLID_BSP || pEdict->v.movetype == MOVETYPE_PUSHSTEP) && !isPushableBrush)
			continue;

		Vector origin = VecBModelOrigin(&pEdict->v);
		Vector toEntity = origin - gunpos;
		const float centerDistance = toEntity.Length();
		if (centerDistance <= 0.001f || centerDistance > radius)
			continue;

		// Require the entity center itself to be in front of and closely
		// aligned with the crosshair. Testing only the nearest point on a
		// large AABB can otherwise acquire an object well above/beside the
		// actual aim ray, especially at steep downward pitch angles.
		const float forwardDistance = DotProduct(toEntity, aim);
		if (forwardDistance <= 0.0f || forwardDistance >= bestForwardDistance)
			continue;
		if (forwardDistance > radius)
			continue;
		const float perpendicularSq = (toEntity - aim * forwardDistance).LengthSqr();
		const float allowedOffset = 18.0f + centerDistance * 0.035f;
		if (perpendicularSq > allowedOffset * allowedOffset)
			continue;

		// Keep a small bounds allowance so the ray can acquire the edge of
		// a crate without allowing its far corner to dominate the aim test.
		Vector nearest = UTIL_ClampVectorToBox(toEntity, pEdict->v.size * 0.5f);
		const float nearestDistance = nearest.Length();
		if (nearestDistance <= 0.001f || nearestDistance > radius)
			continue;

		TraceResult tr;
		UTIL_TraceLine(gunpos, origin, missile, player, &tr);
		if (tr.pHit != pEdict &&
			(tr.vecEndPos - gunpos).Length() + 30.0f < centerDistance)
			continue;

		pClosest = pEdict;
		bestForwardDistance = forwardDistance;
	}

	return CBaseEntity::Instance(pClosest);
}

CBaseEntity* CGravGun::TraceForward(CBaseEntity *pMe,float radius)
{
	if (!pMe || !pMe->pev)
		return NULL;
	TraceResult tr;
	UTIL_MakeVectors(pMe->pev->v_angle + pMe->pev->punchangle);
	const Vector start = pMe->pev->origin + pMe->pev->view_ofs;
	const Vector end = start + gpGlobals->v_forward * radius;
	UTIL_TraceLine(start, end, missile, pMe->edict(), &tr);
	if (tr.flFraction == 1.0 || FNullEnt(tr.pHit))
		return NULL;

	CBaseEntity* hit = CBaseEntity::Instance(tr.pHit);
	if (!hit || !hit->pev || hit == pMe)
		return NULL;
	// Native grenades/rockets keep their launcher in pev->owner; that
	// ownership is gameplay state, not a player attachment. Preserve the
	// helper-entity exclusion for every other class.
	const char* hitClass = STRING(hit->pev->classname);
	if (!GunmodHasNativeProjectilePhysics(hitClass) &&
		!GunmodIsPickupEntityClass(hitClass) &&
		(hit->pev->owner == pMe->edict() || hit->pev->aiment == pMe->edict()))
		return NULL;
	return hit;
}

//Used for prop grab and 
void CGravGun::GrabThink()
{
	if (m_pPlayer && m_pPlayer->pev && m_pPlayer->pev->deadflag == DEAD_NO &&
		m_iGrabFailures < 5000 && m_hAimentEntity &&
		!FBitSet(m_hAimentEntity->pev->flags, FL_KILLME))
	{
			Vector origin = m_hAimentEntity->pev->origin;
			if( m_hAimentEntity->IsBSPModel() )
				origin = VecBModelOrigin(m_hAimentEntity->pev );
			if( ( origin - m_pPlayer->pev->origin).Length() > 150 )
				m_iGrabFailures++;
			else
				m_iGrabFailures = 0;

			UpdateEffect(pev->origin, origin, 1);

			Pull(m_hAimentEntity);
			pev->nextthink = gpGlobals->time + 0.001;
	}
	else
	{
		if (m_pPlayer && m_pPlayer->pev && m_pPlayer->pev->deadflag == DEAD_NO)
			EMIT_SOUND_DYN(ENT(pev), CHAN_WEAPON, GRAV_SOUND_OFF, 1, ATTN_NORM, 0, 70 + RANDOM_LONG(0, 34));
		StopGrab(true);
	}
}

void CGravGun::PullThink()
{
	if (!m_pPlayer || !m_pPlayer->pev || m_pPlayer->pev->deadflag != DEAD_NO ||
		!m_hAimentEntity || FBitSet(m_hAimentEntity->pev->flags, FL_KILLME))
	{
		StopGrab(true);
		return;
	}

	Vector origin = m_hAimentEntity->pev->origin;
	if (m_hAimentEntity->IsBSPModel())
		origin = VecBModelOrigin(m_hAimentEntity->pev);
	UpdateEffect(pev->origin, origin, 1);
	Pull(m_hAimentEntity);
	pev->nextthink = gpGlobals->time + 0.05;
}

void CGravGun::Pull(CBaseEntity* ent)
{
	Vector origin = ent->pev->origin;
	if( ent->IsBSPModel())
		origin = VecBModelOrigin(ent->pev);
	UTIL_MakeVectors(m_pPlayer->pev->v_angle + m_pPlayer->pev->punchangle);
	Vector target = PredictTarget( 75 );
	target.z += 32;
	if ((target - origin).Length() > 60){
		target = PredictTarget(110);
		Vector diff = target - origin;
		target.z += 60;
		

		//ALERT(at_console, "%s 1 %d : %f\n", STRING(ent->pev->classname), m_iStage, ((target - VecBModelOrigin(ent->pev)).Length()));

	
		if( !m_iStage )
		{
			ent->pev->velocity = diff.Normalize()*(55000.0* 1.0/diff.Length());
			if(ent->pev->velocity.Length() > 500 )
				ent->pev->velocity = diff.Normalize() * 500;

			ent->pev->velocity.z += 20;
			if( diff.Length() < 150 )
			{
				m_iStage = 1;

				SetThink( &CGravGun::GrabThink );
				pev->nextthink = gpGlobals->time + 0.001;
				GunmodTouchGravGun(ent, m_pPlayer, 1);
			}
		}
		else
		{
			ent->pev->velocity = diff.Normalize()*(55000.0* 1.0/diff.Length());
			if(ent->pev->velocity.Length() > 900 )
				ent->pev->velocity = diff.Normalize() * 900;
			ent->pev->velocity.z += 15;
			//ALERT( at_notice, "vel %f\n", ent->pev->velocity.Length() );
		}
		//ent->pev->velocity = ent->pev->velocity + m_pPlayer->pev->velocity;
			/////
#ifdef BEAMS
		CBeam* m_pBeam1 = CBeam::BeamCreate(GRAV_BEAM_SPRITE, 40);
		m_pBeam1->SetFlags(BEAM_FSHADEOUT);
		m_pBeam1->pev->spawnflags |= SF_BEAM_TEMPORARY;	// Flag these to be destroyed on save/restore or level transition
		m_pBeam1->pev->flags |= FL_SKIPLOCALHOST;
		m_pBeam1->pev->owner = m_pPlayer->edict();
		m_pBeam1->SetStartPos(target);
		m_pBeam1->SetEndPos(VecBModelOrigin(ent->pev));
		m_pBeam1->SetWidth(40 - (1 * 20));
		m_pBeam1->SetBrightness(130);
#endif // BEAMS

		
		/////
		//ALERT(at_console, "%s 2: %f\n", STRING(ent->pev->classname), m_iStage, ent->pev->velocity.Length());
	}
	else if( GunmodTouchGravGun(ent, m_pPlayer, 2) )
	{	
		ent->pev->velocity = (target - origin) * 80;
		if (ent->pev->velocity.Length() > 900)
			ent->pev->velocity = (target - origin).Normalize() * 900;
		// Preserve the original Gravity Gun behavior: add player velocity
		// after the object's pull velocity has been capped.
		ent->pev->velocity = ent->pev->velocity + m_pPlayer->pev->velocity;
		ent->pev->iuser4 = ENTINDEX(m_pPlayer->edict());
		m_iStage = 2;
		SetThink( &CGravGun::GrabThink );
		pev->nextthink = gpGlobals->time + 0.001;
	}
	else
	{
		SetThink(NULL);
		if( m_hAimentEntity )
		{
			GunmodClearGravGunOwnerMarker(m_hAimentEntity, m_pPlayer);
			m_hAimentEntity = NULL;
		}
		EndAttack();
		m_iStage = 0;
	}
}





void CGravGun::PrimaryAttack(void)
{
	m_flLastCmd = gpGlobals->time;
	if (m_flNextGravgunAttack < gpGlobals->time)
	{
	
	
	SetThink(NULL);
	Attack();

	}

}


void CGravGun::SecondaryAttack(void)
{
	m_flLastCmd = gpGlobals->time;
	if (!m_pPlayer || !m_pPlayer->pev)
		return;

	// ItemPostFrame may call SecondaryAttack repeatedly while IN_ATTACK2 is
	// held. Treat the first down edge as a toggle and ignore all repeats until
	// WeaponIdle observes a released button.
	if (!(m_pPlayer->pev->button & IN_ATTACK2))
	{
		m_bAttack2Latched = false;
		m_bAttack2SearchAttempted = false;
		return;
	}
	// Once the press has started, keep advancing the charge/acquisition logic
	// at its normal cooldown. Do not treat engine per-frame callbacks as new
	// presses, but do not freeze Attack2 either: its FIRE_OFF -> FIRE_CHARGE
	// transition happens on the first frame and target acquisition happens on
	// subsequent frames.
	if (m_bAttack2Latched)
	{
		// Search only once per physical press, but keep the idle beam attached
		// to the current aim point while the player continues holding attack2.
		// The old implementation called Fire() through Attack2() repeatedly;
		// the input latch stopped those calls and accidentally froze the beam.
		if (!m_bAttack2SearchAttempted && !m_iStage && !m_hAimentEntity &&
			m_fireState == FIRE_CHARGE && m_flNextGravgunAttack < gpGlobals->time)
		{
			m_bAttack2SearchAttempted = true;
			Attack2();
			m_flNextGravgunAttack = gpGlobals->time + 0.55f;
		}
		else if (m_bAttack2SearchAttempted && !m_iStage && !m_hAimentEntity &&
			m_fireState == FIRE_CHARGE)
		{
			UTIL_MakeVectors(m_pPlayer->pev->v_angle + m_pPlayer->pev->punchangle);
			Fire(m_pPlayer->GetGunPosition(), gpGlobals->v_forward);
		}
		return;
	}

	// A new physical press while holding/pulling releases the current target.
	if (m_iStage || m_hAimentEntity)
	{
		m_bAttack2Latched = true;
		m_bAttack2SearchAttempted = true;
		if (m_hAimentEntity)
			EMIT_SOUND(ENT(m_hAimentEntity->pev), CHAN_VOICE, "weapons/357_cock1.wav", 0.8, ATTN_NORM);
		// A normal release is a drop, not a throw. Pull() continuously
		// drives the held entity toward the player's predicted position and
		// can leave a large residual velocity. Clear that motion so the
		// object resumes its own gravity and collision behavior naturally.
		if (m_hAimentEntity && m_hAimentEntity->pev &&
			!FBitSet(m_hAimentEntity->pev->flags, FL_KILLME))
		{
			m_hAimentEntity->pev->velocity = g_vecZero;
			m_hAimentEntity->pev->avelocity = g_vecZero;
			GunmodScheduleDropAlignment(m_hAimentEntity);
			UTIL_SetOrigin(m_hAimentEntity->pev, m_hAimentEntity->pev->origin);
		}
		StopGrab(false);
		m_flNextGravgunAttack = gpGlobals->time + 0.75;
		return;
	}

	if (m_flNextGravgunAttack < gpGlobals->time)
	{
		m_bAttack2Latched = true;
		m_bAttack2SearchAttempted = (m_fireState == FIRE_CHARGE);
		Attack2();
	}
}
float CGravGun::Fire(const Vector &vecOrigSrc, const Vector &vecDir)
{
	Vector vecDest = vecOrigSrc + vecDir * 2048;
	edict_t		*pentIgnore;
	TraceResult tr;

	pentIgnore = m_pPlayer->edict();
	Vector tmpSrc = vecOrigSrc + gpGlobals->v_up * -8 + gpGlobals->v_right * 3;
	UTIL_TraceLine(vecOrigSrc, vecDest, dont_ignore_monsters, pentIgnore, &tr);

	if (tr.fAllSolid)
		return (tr.vecEndPos - tmpSrc).Length();

	UpdateEffect(tmpSrc, tr.vecEndPos, 1);
	return (tr.vecEndPos - tmpSrc).Length();
}


void CGravGun::UpdateEffect(const Vector &startPoint, const Vector &endPoint, float timeBlend)
{
#ifndef CLIENT_DLL
	if (!m_pBeam || !m_pNoise)
	{
		CreateEffect();
	}

	m_pBeam->SetStartPos(endPoint);
	m_pBeam->SetBrightness(255 - (timeBlend * 180));
	m_pBeam->SetWidth(40 - (timeBlend * 20));

	if (m_fireMode == FIRE_WIDE)
		m_pBeam->SetColor(100 + (25 * timeBlend),  104 + 80 * fabs(sin(gpGlobals->time * 10)),10 );
	else
		m_pBeam->SetColor(90 + (25 * timeBlend), 100 + 80 * fabs(sin(gpGlobals->time * 10)), 10+(30 * timeBlend));
	// Do not mutate the weapon entity origin while updating beam effects.
	// The old debug coordinates teleported the weapon entity to (30,30,30).

	//Vector& ar= m_pPlayer->pev-> origin+ m_pPlayer->pev->view_ofs;
	//Vector& al = pev->angles;

	
//	UTIL_SetOrigin(m_pSprite->pev, ar);
//	m_pSprite->pev->frame += 8 * gpGlobals->frametime;
	//if (m_pSprite->pev->frame > m_pSprite->Frames())
	//	m_pSprite->pev->frame = 0;

	m_pNoise->SetStartPos(endPoint);

#endif

}

void CGravGun::CreateEffect(void)
{

#ifndef CLIENT_DLL
	DestroyEffect();
	
	m_pBeam = CBeam::BeamCreate(GRAV_BEAM_SPRITE, 40);
	m_pBeam->PointEntInit(pev->origin, m_pPlayer->entindex());
	m_pBeam->SetFlags(BEAM_FSINE);
	m_pBeam->SetEndAttachment(1);
	m_pBeam->pev->spawnflags |= SF_BEAM_TEMPORARY;	// Flag these to be destroyed on save/restore or level transition
	//m_pBeam->pev->flags |= FL_SKIPLOCALHOST;
	m_pBeam->pev->owner = m_pPlayer->edict();

	m_pNoise = CBeam::BeamCreate(GRAV_BEAM_SPRITE, 55);
	m_pNoise->PointEntInit(pev->origin, m_pPlayer->entindex());
	m_pNoise->SetScrollRate(3);
	m_pNoise->SetBrightness(100);
	m_pNoise->SetEndAttachment(1);
	m_pNoise->pev->spawnflags |= SF_BEAM_TEMPORARY;
	//m_pNoise->pev->flags |= FL_SKIPLOCALHOST;
	m_pNoise->pev->owner = m_pPlayer->edict();

	/*m_pSprite = CSprite::SpriteCreate(GRAV_FLARE_SPRITE, m_pPlayer->GetGunPosition(), true);
	m_pSprite->pev->scale = 1.0;

	m_pSprite->SetTransparency(kRenderGlow, 255, 140, 0, 255, kRenderFxPulseFast);
	m_pSprite->pev->spawnflags |= SF_SPRITE_TEMPORARY;
	m_pSprite->pev->flags |= FL_SKIPLOCALHOST;
	m_pSprite->pev->owner = m_pPlayer->edict();*/

	if (m_fireMode == FIRE_WIDE)
	{
		m_pBeam->SetScrollRate(300);
		m_pBeam->SetNoise(20);
		m_pNoise->SetColor(200, 120, 30);
		m_pNoise->SetNoise(8);
	}
	else
	{
		m_pBeam->SetScrollRate(200);
		m_pBeam->SetNoise(5);
		m_pNoise->SetColor(0, 255, 0);
		m_pNoise->SetNoise(2);
		EMIT_SOUND_DYN(ENT(m_pBeam->pev), CHAN_VOICE, "gravgun/hold.wav", 0.2, ATTN_NORM, 0, 70 + RANDOM_LONG(0, 34));
	}
#endif

}


void CGravGun::DestroyEffect(void)
{

#ifndef CLIENT_DLL
	if (m_pBeam)
	{
		if( m_fireMode == FIRE_NARROW )
			EMIT_SOUND( ENT(m_pBeam->pev), CHAN_VOICE, "gravgun/drop.wav", 0.2, ATTN_NORM );
		UTIL_Remove(m_pBeam);
		m_pBeam = NULL;
	}
	if (m_pNoise)
	{
		UTIL_Remove(m_pNoise);
		m_pNoise = NULL;
	}
	if (m_pSprite)
	{
		if (m_fireMode == FIRE_WIDE)
			m_pSprite->Expand(10, 500);
		else
			UTIL_Remove(m_pSprite);
		m_pSprite = NULL;
	}
#endif

}



void CGravGun::WeaponIdle(void)
{
	m_flLastCmd = gpGlobals->time;
	ResetEmptySound();

	// The input latch is released only after the physical button is up. This
	// prevents engine auto-repeat from toggling a held object on and off.
	if (m_pPlayer && m_pPlayer->pev && !(m_pPlayer->pev->button & IN_ATTACK2))
		m_bAttack2Latched = false;

	// Keep the hold animation/effect alive while the object is attached.
	if (m_hAimentEntity)
		return;

	if (m_flTimeWeaponIdle > gpGlobals->time)
		return;

	if (m_fireState != FIRE_OFF)
		EndAttack();

	GravAnim(GRAV_ANIM_IDLE, 0, 0);
	m_deployed = true;
}



void CGravGun::StopGrab(bool stopVelocity)
{
	if (m_hAimentEntity)
	{
		// iuser4 is shared with other engine systems; only clear our own
		// player index rather than erasing another holder's marker.
		if (m_pPlayer && m_hAimentEntity->pev->iuser4 == ENTINDEX(m_pPlayer->edict()))
			m_hAimentEntity->pev->iuser4 = 0;
		if (stopVelocity && !FBitSet(m_hAimentEntity->pev->flags, FL_KILLME))
			m_hAimentEntity->pev->velocity = g_vecZero;
		m_hAimentEntity = nullptr;
	}

	m_iStage = 0;
	m_iGrabFailures = 0;
	SetThink(NULL);
	EndAttack();
}

void CGravGun::EndAttack(void)
{
	bool bMakeNoise = false;
   // if (m_AimentEntity&&m_AimentEntity->pev->velocity.Length() > 100&& (m_AimentEntity->pev->origin-m_pPlayer->pev->origin).Length()<100) { m_AimentEntity->pev->velocity = m_AimentEntity->pev->velocity / 10; }
	//ALERT( at_console, "EndAttack()\n");
	if (m_fireState != FIRE_OFF) //Checking the button just in case!.
		bMakeNoise = true;
	m_flNextGravgunAttack = gpGlobals->time + 0.1;
	m_flTimeWeaponIdle = gpGlobals->time + 0.2;

	m_fireState = FIRE_OFF;

	DestroyEffect();
	if( m_pfnThink == &CGravGun::PullThink )
		SetThink( NULL );
}


