#pragma once
#ifndef GUNMOD_AR2BALL_H
#define GUNMOD_AR2BALL_H

#include "cbase.h"
#include "gunmod_weapon_ids.h"

// Gunmod's Combine-style energy sphere. Its movement and blast behavior are
// intentionally distinct from Featureful's hand grenade and shock projectile.
class CAR2Ball : public CBaseEntity
{
public:
	void Spawn() override;
	void Precache() override;
	TakeDamageResult TakeDamage(entvars_t* pevInflictor, entvars_t* pevAttacker, const DamageInfo& damageInfo) override;
	float TouchGravGun(CBaseEntity* attacker, int stage) override;

	void EXPORT AR2Touch(CBaseEntity* pOther);
	void EXPORT AR2Think();
	void EXPORT Detonate();
	void Explode(const TraceResult* trace);

	static CAR2Ball* Shoot(CBaseEntity* owner, const Vector& origin, const Vector& velocity, float fuseTime);

	int Save(CSave& save) override;
	int Restore(CRestore& restore) override;
	static TYPEDESCRIPTION m_SaveData[];

private:
	float m_flFuseTime{0.0f};
	float m_flNextDirectHit{0.0f};
	float m_flLastSound{0.0f};
	bool m_fRegisteredSound{false};
	bool m_fGravGunSound{false};
	int m_iShockWaveTexture{0};
};

#endif
