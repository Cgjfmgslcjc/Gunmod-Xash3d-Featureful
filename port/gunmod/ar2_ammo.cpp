// Server-authoritative AR2 ammunition entities.
// Kept separate from the shared weapon class so client.dll never compiles
// pickup entity implementations or their server-side dependencies.
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "ammunition.h"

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

#else
#error "ar2_ammo.cpp must only be compiled into the server DLL"
#endif // CLIENT_DLL
