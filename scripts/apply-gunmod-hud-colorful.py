#!/usr/bin/env python3
"""Inject the server-driven HUD color receiver into Featureful."""
from pathlib import Path
import sys

if len(sys.argv) != 4:
    raise SystemExit("usage: apply-gunmod-hud-colorful.py cl_util.h hud_renderer.cpp hud_msg.cpp")

util_path, renderer_path, message_path = map(Path, sys.argv[1:])
util = util_path.read_text(encoding="utf-8")
renderer = renderer_path.read_text(encoding="utf-8")
message = message_path.read_text(encoding="utf-8")


def replace_once(source: str, anchor: str, replacement: str, label: str) -> str:
    count = source.count(anchor)
    if count != 1:
        raise SystemExit(f"Could not uniquely locate {label}: found {count}")
    return source.replace(anchor, replacement, 1)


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
    "inline int TextMessageDrawChar( int x, int y, int number, int r, int g, int b ) \n{\n\treturn gEngfuncs.pfnDrawCharacter( x, y, number, r, g, b ); \n}",
    "inline int TextMessageDrawChar( int x, int y, int number, int r, int g, int b ) \n{\n\tHudColorfulTransform(r, g, b);\n\treturn gEngfuncs.pfnDrawCharacter( x, y, number, r, g, b ); \n}",
    "TextMessageDrawChar wrapper",
)
util = replace_once(
    util,
    "inline void DrawSetTextColor( float r, float g, float b )\n{\n\tgEngfuncs.pfnDrawSetTextColor( r, g, b );\n}",
    "inline void DrawSetTextColor( float r, float g, float b )\n{\n\tint ri = static_cast<int>(r * 255.0f), gi = static_cast<int>(g * 255.0f), bi = static_cast<int>(b * 255.0f);\n\tHudColorfulTransform(ri, gi, bi);\n\tgEngfuncs.pfnDrawSetTextColor(ri / 255.0f, gi / 255.0f, bi / 255.0f);\n}",
    "DrawSetTextColor wrapper",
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

message = replace_once(
    message,
    "int CHud::MsgFunc_PlTemplate(const char *pszName, int iSize, void *pbuf)\n{\n\tBEGIN_READ(pbuf, iSize);\n\n\tm_playerModel = READ_STRING();\n\tm_forcedHudColor = PackRGB(READ_COLOR());\n\tm_forcedHudColorNoSuit = PackRGB(READ_COLOR());\n\tm_forcedHudColorCritical = PackRGB(READ_COLOR());\n\tm_forcedHudDrawNoSuit = READ_BYTE();\n\n\treturn 1;\n}",
    "int CHud::MsgFunc_PlTemplate(const char *pszName, int iSize, void *pbuf)\n{\n\tBEGIN_READ(pbuf, iSize);\n\n\tm_playerModel = READ_STRING();\n\tconst color24 hudColor = READ_COLOR();\n\tm_forcedHudColor = PackRGB(hudColor);\n\tm_forcedHudColorNoSuit = PackRGB(READ_COLOR());\n\tm_forcedHudColorCritical = PackRGB(READ_COLOR());\n\tconst byte drawNoSuit = READ_BYTE();\n\tm_forcedHudDrawNoSuit = drawNoSuit & 0x7f;\n\tHudColorfulSetState((drawNoSuit & 0x80) != 0, hudColor.r, hudColor.g, hudColor.b);\n\n\treturn 1;\n}",
    "PlTemplate message handler",
)

util_path.write_text(util, encoding="utf-8")
renderer_path.write_text(renderer, encoding="utf-8")
message_path.write_text(message, encoding="utf-8")
print("Injected server-driven hud_colorful receiver")
