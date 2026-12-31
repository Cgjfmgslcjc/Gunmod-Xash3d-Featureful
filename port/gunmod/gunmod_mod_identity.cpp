#include "extdll.h"
#include "enginecallback.h"
#include "game.h"
#include "gunmod_mod_identity.h"

static int g_gunmodModIdentity = GUNMOD_MOD_ID_FEATUREFUL;

extern "C" void Gunmod_SetModIdentity(int mod_id)
{
    if (mod_id >= GUNMOD_MOD_ID_FEATUREFUL && mod_id <= GUNMOD_MOD_ID_SPIRIT)
        g_gunmodModIdentity = mod_id;
}

extern "C" int Gunmod_GetModIdentity(void)
{
    return g_gunmodModIdentity;
}

extern "C" const char *Gunmod_GetModName(void)
{
    switch (g_gunmodModIdentity)
    {
    case GUNMOD_MOD_ID_OPFOR: return "Opposing Force";
    case GUNMOD_MOD_ID_BSHIFT: return "Blue Shift";
    case GUNMOD_MOD_ID_SPIRIT: return "Spirit";
    default: return "Featureful / Half-Life";
    }
}

// Apply identity-dependent defaults after the shim constructor has selected
// the game, but before Featureful reads its normal server feature config.
// Consequently explicit server configuration still has the final say.
extern "C" void Gunmod_ApplyModDefaults(void)
{
    if (g_gunmodModIdentity == GUNMOD_MOD_ID_OPFOR)
    {
        g_modFeatures.tripmines_solid = false;
        g_modFeatures.opfor_grunts_dislike_civilians = true;
        g_modFeatures.opfor_deadhaz = true;
        g_modFeatures.tentacle_opfor_height = true;
    }

    ALERT(at_console, "Gunmod: selected GameDLL identity: %s (%d)\n",
        Gunmod_GetModName(), g_gunmodModIdentity);
}
