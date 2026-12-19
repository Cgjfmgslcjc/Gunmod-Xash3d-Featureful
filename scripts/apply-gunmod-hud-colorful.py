#!/usr/bin/env python3
"""Inject a server-driven rainbow tint into Featureful's HUD drawing wrappers."""
from __future__ import annotations

import argparse
from pathlib import Path

def replace_once(text: str, old: str, new: str, label: str) -> str:
    count = text.count(old)
    if count != 1:
        raise SystemExit(f"Could not uniquely locate {label}: found {count}")
    return text.replace(old, new, 1)

def transform(util: str, renderer: str, hud_msg: str) -> tuple[str, str, str]:
    if "HudColorfulSetState" in renderer and "HudColorfulSetState(m_forcedHudColor" in hud_msg:
        if "HudColorfulTransform(r, g, b);" in util and "m_forcedHudDrawNoSuit = drawNoSuit & 0x7f;" in hud_msg:
            return util, renderer, hud_msg
        raise SystemExit("HUD colorful client bridge is partially applied or malformed")

    util = replace_once(
        util,
        "inline void SPR_Set(HSPRITE hPic, int r, int g, int b) {\n\tgEngfuncs.pfnSPR_Set(hPic, r, g, b);\n}",
        "void HudColorfulTransform(int &r, int &g, int &b);\n\ninline void SPR_Set(HSPRITE hPic, int r, int g, int b) {\n\tHudColorfulTransform(r, g, b);\n\tgEngfuncs.pfnSPR_Set(hPic, r, g, b);\n}",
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

static bool gunmodHudColorfulEnabled = false;
static int gunmodHudColorfulColor = 0xFFFFFF;

void HudColorfulSetState(int color, bool enabled)
{
	gunmodHudColorfulColor = color;
	gunmodHudColorfulEnabled = enabled;
}

void HudColorfulTransform(int &r, int &g, int &b)
{
	if (!gunmodHudColorfulEnabled)
		return;

	const int tintR = (gunmodHudColorfulColor >> 16) & 0xFF;
	const int tintG = (gunmodHudColorfulColor >> 8) & 0xFF;
	const int tintB = gunmodHudColorfulColor & 0xFF;
	r = (r * tintR) / 255;
	g = (g * tintG) / 255;
	b = (b * tintB) / 255;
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

    hud_msg = replace_once(
        hud_msg,
        '#include "soundscripts.h"\n',
        '#include "soundscripts.h"\n\nvoid HudColorfulSetState(int color, bool enabled);\n',
        "HUD message bridge declaration",
    )
    hud_msg = replace_once(
        hud_msg,
        "\tm_forcedHudDrawNoSuit = READ_BYTE();",
        "\tconst int drawNoSuit = READ_BYTE();\n\tm_forcedHudDrawNoSuit = drawNoSuit & 0x7f;\n\tHudColorfulSetState(m_forcedHudColor, (drawNoSuit & 0x80) != 0);",
        "PlTemplate optional server flag",
    )
    return util, renderer, hud_msg

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("cl_util_h", type=Path)
    parser.add_argument("hud_renderer_cpp", type=Path)
    parser.add_argument("hud_msg_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    originals = [p.read_text(encoding="utf-8") for p in (args.cl_util_h, args.hud_renderer_cpp, args.hud_msg_cpp)]
    updated = transform(*originals)
    if args.check:
        if updated != tuple(originals):
            raise SystemExit("Featureful client is missing the server-driven HUD color bridge")
        print("OK: client HUD bridge receives server color state through PlTemplate")
    else:
        for path, content in zip((args.cl_util_h, args.hud_renderer_cpp, args.hud_msg_cpp), updated):
            path.write_text(content, encoding="utf-8")
        print("Injected server-driven HUD tint receiver; client no longer calculates its own rainbow phase")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
