// Server-only pickup entities for the Gunmod Big Cock weapon.
#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "ammunition.h"

#ifndef CLIENT_DLL

class CBigCockAmmoClip : public CBasePlayerAmmo
{
public:
    bool IsEnabledInMod() override
    {
        return true;
    }

    const char* DefaultModel() override
    {
        return "models/w_9mmclip.mdl";
    }

    int DefaultAmount() override
    {
        return 17;
    }

    const char* AmmoName() override
    {
        return "9mm";
    }
};

LINK_ENTITY_TO_CLASS(ammo_cockclip, CBigCockAmmoClip)
LINK_ENTITY_TO_CLASS(ammo_9mcocks, CBigCockAmmoClip)

#else
#error "big_cock_ammo.cpp must only be compiled into the server DLL"
#endif // CLIENT_DLL
