#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"

#include "gunmod_hud_colorful.h"

#include <cmath>

namespace
{
cvar_t hud_colorful = {"hud_colorful", "0", FCVAR_SERVER};
cvar_t hud_colorful_speed = {"hud_colorful_speed", "0.35", FCVAR_SERVER};

int gmsgGunmodHudColor = 0;
bool g_registered = false;
float g_lastServerTime = -1.0f;

constexpr int MAX_GUNMOD_HUD_CLIENTS = 32;
constexpr float HUD_COLOR_UPDATE_INTERVAL = 0.1f;

float g_nextUpdate[MAX_GUNMOD_HUD_CLIENTS + 1] = {};
bool g_lastEnabled[MAX_GUNMOD_HUD_CLIENTS + 1] = {};

void SendHudColor(CBasePlayer* player, bool enabled, int red, int green, int blue)
{
    if (!player || !player->pev || !gmsgGunmodHudColor)
        return;

    MESSAGE_BEGIN(MSG_ONE, gmsgGunmodHudColor, nullptr, player->pev);
        WRITE_BYTE(enabled ? 1 : 0);
        WRITE_BYTE(red);
        WRITE_BYTE(green);
        WRITE_BYTE(blue);
    MESSAGE_END();
}

void CalculateRainbowColor(float time, float speed, int& red, int& green, int& blue)
{
    static const int palette[6][3] = {
        {255, 0, 0},
        {255, 255, 0},
        {0, 255, 0},
        {0, 255, 255},
        {0, 0, 255},
        {255, 0, 255}
    };

    if (speed < 0.01f)
        speed = 0.01f;
    if (speed > 4.0f)
        speed = 4.0f;

    float phase = time * speed;
    phase -= std::floor(phase / 6.0f) * 6.0f;

    const int segment = static_cast<int>(phase);
    const int next = (segment + 1) % 6;
    const float fraction = phase - static_cast<float>(segment);

    red = static_cast<int>(palette[segment][0] * (1.0f - fraction) + palette[next][0] * fraction);
    green = static_cast<int>(palette[segment][1] * (1.0f - fraction) + palette[next][1] * fraction);
    blue = static_cast<int>(palette[segment][2] * (1.0f - fraction) + palette[next][2] * fraction);
}
}

void GunmodHudColorful_Register()
{
    if (g_registered)
        return;

    CVAR_REGISTER(&hud_colorful);
    CVAR_REGISTER(&hud_colorful_speed);
    gmsgGunmodHudColor = REG_USER_MSG("GunmodHudColor", 4);
    g_registered = true;
}

void GunmodHudColorful_UpdatePlayer(CBasePlayer* player)
{
    if (!player || !player->pev)
        return;

    GunmodHudColorful_Register();

    if (g_lastServerTime >= 0.0f && gpGlobals->time < g_lastServerTime)
    {
        for (int i = 0; i <= MAX_GUNMOD_HUD_CLIENTS; ++i)
        {
            g_nextUpdate[i] = 0.0f;
            g_lastEnabled[i] = false;
        }
    }
    g_lastServerTime = gpGlobals->time;

    const int clientIndex = ENTINDEX(player->edict());
    if (clientIndex < 1 || clientIndex > MAX_GUNMOD_HUD_CLIENTS)
        return;

    const bool enabled = hud_colorful.value != 0.0f;
    if (!enabled)
    {
        if (g_lastEnabled[clientIndex])
        {
            SendHudColor(player, false, 255, 255, 255);
            g_lastEnabled[clientIndex] = false;
        }
        return;
    }

    if (gpGlobals->time < g_nextUpdate[clientIndex])
        return;

    g_nextUpdate[clientIndex] = gpGlobals->time + HUD_COLOR_UPDATE_INTERVAL;

    int red = 255;
    int green = 255;
    int blue = 255;
    CalculateRainbowColor(gpGlobals->time, hud_colorful_speed.value, red, green, blue);
    SendHudColor(player, true, red, green, blue);
    g_lastEnabled[clientIndex] = true;
}
