#!/usr/bin/env python3
"""Inject server-authoritative Gunmod HUD color synchronization into Featureful."""
from pathlib import Path
import sys

if len(sys.argv) != 7:
    raise SystemExit(
        "usage: apply-gunmod-hud-colorful.py player.cpp cl_util.h "
        "hud_renderer.cpp hud.cpp hud.h hud_msg.cpp"
    )

player_path, util_path, renderer_path, hud_cpp_path, hud_header_path, hud_msg_path = map(Path, sys.argv[1:])
player = player_path.read_text(encoding="utf-8")
util = util_path.read_text(encoding="utf-8")
renderer = renderer_path.read_text(encoding="utf-8")
hud_cpp = hud_cpp_path.read_text(encoding="utf-8")
hud_header = hud_header_path.read_text(encoding="utf-8")
hud_msg = hud_msg_path.read_text(encoding="utf-8")


def replace_once(source: str, anchor: str, replacement: str, label: str) -> str:
    count = source.count(anchor)
    if count != 1:
        raise SystemExit(f"Could not uniquely locate {label}: found {count}")
    return source.replace(anchor, replacement, 1)


# Server: update the per-player authoritative color before normal PostThink exits.
player = replace_once(
    player,
    '#include "player.h"\n',
    '#include "player.h"\n#include "gunmod_hud_colorful.h"\n',
    "player.h include",
)
player = replace_once(
    player,
    "void CBasePlayer::PostThink()\n{\n",
    "void CBasePlayer::PostThink()\n{\n\tGunmodHudColorful_UpdatePlayer(this);\n",
    "CBasePlayer::PostThink",
)

# Client bridge: the server message updates a single RGB multiplier.
util = replace_once(
    util,
    "#define SPR_Load ( *gEngfuncs.pfnSPR_Load )",
    "void HudColorfulTransform(int &r, int &g, int &b);\nvoid HudColorfulSetState(bool enabled, int r, int g, int b);\n\n#define SPR_Load ( *gEngfuncs.pfnSPR_Load )",
    "SPR_Load macro",
)
util = replace_once(
    util,
    "inline void SPR_Set(HSPRITE hPic, int r, int g, int b) {\n\tgEngfuncs.pfnSPR_Set(hPic, r, g, b);\n}",
    "inline void SPR_Set(HSPRITE hPic, int r, int g, int b) {\n\tHudColorfulTransform(r, g, b);\n\tgEngfuncs.pfnSPR_Set(hPic, r, g, b);\n}",
    "SPR_Set wrapper",
)
util = replace_once(
    util,
    "inline void FillRGBA(int x, int y, int width, int height, int r, int g, int b, int a) {\n\tgEngfuncs.pfnFillRGBA(x, y, width, height, r, g, b, a);\n}",
    "inline void FillRGBA(int x, int y, int width, int height, int r, int g, int b, int a) {\n\tHudColorfulTransform(r, g, b);\n\tgEngfuncs.pfnFillRGBA(x, y, width, height, r, g, b, a);\n}",
    "FillRGBA wrapper",
)
util = replace_once(
    util,
    "inline void DrawSetTextColor( float r, float g, float b )\n{\n\tgEngfuncs.pfnDrawSetTextColor( r, g, b );\n}",
    "inline void DrawSetTextColor( float r, float g, float b )\n{\n\tint ri = static_cast<int>(r * 255.0f), gi = static_cast<int>(g * 255.0f), bi = static_cast<int>(b * 255.0f);\n\tHudColorfulTransform(ri, gi, bi);\n\tgEngfuncs.pfnDrawSetTextColor(ri / 255.0f, gi / 255.0f, bi / 255.0f);\n}",
    "DrawSetTextColor wrapper",
)
util = replace_once(
    util,
    "inline int TextMessageDrawChar( int x, int y, int number, int r, int g, int b ) \n{\n\treturn gEngfuncs.pfnDrawCharacter( x, y, number, r, g, b ); \n}",
    "inline int TextMessageDrawChar( int x, int y, int number, int r, int g, int b ) \n{\n\tHudColorfulTransform(r, g, b);\n\treturn gEngfuncs.pfnDrawCharacter( x, y, number, r, g, b ); \n}",
    "TextMessageDrawChar wrapper",
)

renderer = replace_once(
    renderer,
    '#include "hud_renderer.h"\n',
    '''#include "hud_renderer.h"

namespace
{
bool g_gunmodHudColorfulEnabled = false;
int g_gunmodHudColorfulRed = 255;
int g_gunmodHudColorfulGreen = 255;
int g_gunmodHudColorfulBlue = 255;
}

void HudColorfulSetState(bool enabled, int r, int g, int b)
{
    g_gunmodHudColorfulEnabled = enabled;
    g_gunmodHudColorfulRed = r < 0 ? 0 : (r > 255 ? 255 : r);
    g_gunmodHudColorfulGreen = g < 0 ? 0 : (g > 255 ? 255 : g);
    g_gunmodHudColorfulBlue = b < 0 ? 0 : (b > 255 ? 255 : b);
}

void HudColorfulTransform(int &r, int &g, int &b)
{
    if (!g_gunmodHudColorfulEnabled)
        return;

    r = (r * g_gunmodHudColorfulRed) / 255;
    g = (g * g_gunmodHudColorfulGreen) / 255;
    b = (b * g_gunmodHudColorfulBlue) / 255;
}
''',
    "hud_renderer.h include",
)
renderer = replace_once(
    renderer,
    "void HudSpriteRenderer::SPR_SetInternal(HSPRITE hPic, int r, int g, int b) {\n\tsprite = hPic;",
    "void HudSpriteRenderer::SPR_SetInternal(HSPRITE hPic, int r, int g, int b) {\n\tHudColorfulTransform(r, g, b);\n\tsprite = hPic;",
    "SPR_SetInternal",
)

# Client message plumbing.
hud_cpp = replace_once(
    hud_cpp,
    "int __MsgFunc_PlTemplate( const char *pszName, int iSize, void *pbuf )\n{\n\treturn gHUD.MsgFunc_PlTemplate( pszName, iSize, pbuf );\n}",
    "int __MsgFunc_PlTemplate( const char *pszName, int iSize, void *pbuf )\n{\n\treturn gHUD.MsgFunc_PlTemplate( pszName, iSize, pbuf );\n}\n\nint __MsgFunc_GunmodHudColor( const char *pszName, int iSize, void *pbuf )\n{\n\treturn gHUD.MsgFunc_GunmodHudColor( pszName, iSize, pbuf );\n}",
    "PlTemplate message wrapper",
)
hud_cpp = replace_once(
    hud_cpp,
    "\tHOOK_MESSAGE( PlTemplate );",
    "\tHOOK_MESSAGE( PlTemplate );\n\tHOOK_MESSAGE( GunmodHudColor );",
    "PlTemplate message hook",
)
hud_header = replace_once(
    hud_header,
    "\tint _cdecl MsgFunc_PlTemplate( const char *pszName, int iSize, void *pbuf );",
    "\tint _cdecl MsgFunc_PlTemplate( const char *pszName, int iSize, void *pbuf );\n\tint _cdecl MsgFunc_GunmodHudColor( const char *pszName, int iSize, void *pbuf );",
    "PlTemplate method declaration",
)
hud_msg = replace_once(
    hud_msg,
    "int CHud::MsgFunc_PlTemplate(const char *pszName, int iSize, void *pbuf)\n{\n\tBEGIN_READ(pbuf, iSize);\n\n\tm_playerModel = READ_STRING();\n\tm_forcedHudColor = PackRGB(READ_COLOR());\n\tm_forcedHudColorNoSuit = PackRGB(READ_COLOR());\n\tm_forcedHudColorCritical = PackRGB(READ_COLOR());\n\tm_forcedHudDrawNoSuit = READ_BYTE();\n\n\treturn 1;\n}",
    "int CHud::MsgFunc_PlTemplate(const char *pszName, int iSize, void *pbuf)\n{\n\tBEGIN_READ(pbuf, iSize);\n\n\tm_playerModel = READ_STRING();\n\tm_forcedHudColor = PackRGB(READ_COLOR());\n\tm_forcedHudColorNoSuit = PackRGB(READ_COLOR());\n\tm_forcedHudColorCritical = PackRGB(READ_COLOR());\n\tm_forcedHudDrawNoSuit = READ_BYTE();\n\n\treturn 1;\n}\n\nint CHud::MsgFunc_GunmodHudColor(const char *pszName, int iSize, void *pbuf)\n{\n\tBEGIN_READ(pbuf, iSize);\n\tconst bool enabled = READ_BYTE() != 0;\n\tconst int red = READ_BYTE();\n\tconst int green = READ_BYTE();\n\tconst int blue = READ_BYTE();\n\tHudColorfulSetState(enabled, red, green, blue);\n\treturn 1;\n}",
    "PlTemplate message handler",
)

player_path.write_text(player, encoding="utf-8")
util_path.write_text(util, encoding="utf-8")
renderer_path.write_text(renderer, encoding="utf-8")
hud_cpp_path.write_text(hud_cpp, encoding="utf-8")
hud_header_path.write_text(hud_header, encoding="utf-8")
hud_msg_path.write_text(hud_msg, encoding="utf-8")
print("Injected server-authoritative Gunmod HUD color synchronization")
