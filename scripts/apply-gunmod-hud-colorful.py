#!/usr/bin/env python3
"""Temporarily inject the client-side hud_colorful sprite tint into Featureful."""
from pathlib import Path
import sys

if len(sys.argv) != 3:
    raise SystemExit("usage: apply-gunmod-hud-colorful.py cl_util.h hud_renderer.cpp")

util_path, renderer_path = map(Path, sys.argv[1:])
util = util_path.read_text(encoding="utf-8")
renderer = renderer_path.read_text(encoding="utf-8")

util_anchor = "inline void SPR_Set(HSPRITE hPic, int r, int g, int b) {\n\tgEngfuncs.pfnSPR_Set(hPic, r, g, b);\n}"
util_replacement = "void HudColorfulTransform(int &r, int &g, int &b);\n\ninline void SPR_Set(HSPRITE hPic, int r, int g, int b) {\n\tHudColorfulTransform(r, g, b);\n\tgEngfuncs.pfnSPR_Set(hPic, r, g, b);\n}"
if util.count(util_anchor) != 1:
    raise SystemExit("Could not uniquely locate Featureful SPR_Set inline wrapper")
util = util.replace(util_anchor, util_replacement, 1)

renderer_anchor = '#include "hud_renderer.h"\n'
renderer_inject = '''#include "hud_renderer.h"

static cvar_t *hud_colorful_cvar = nullptr;
static double hud_colorful_phase = 0.0;

void HudColorfulTransform(int &r, int &g, int &b)
{
    if (!hud_colorful_cvar || hud_colorful_cvar->value == 0.0f)
        return;

    const int segment = static_cast<int>(hud_colorful_phase) % 6;
    const int next = (segment + 1) % 6;
    const float fraction = static_cast<float>(hud_colorful_phase - segment);
    static const int palette[6][3] = {
        {255, 0, 0}, {255, 255, 0}, {0, 255, 0},
        {0, 255, 255}, {0, 0, 255}, {255, 0, 255}
    };
    const float base[3] = {
        static_cast<float>(palette[segment][0]) * (1.0f - fraction) + palette[next][0] * fraction,
        static_cast<float>(palette[segment][1]) * (1.0f - fraction) + palette[next][1] * fraction,
        static_cast<float>(palette[segment][2]) * (1.0f - fraction) + palette[next][2] * fraction
    };
    r = (r * static_cast<int>(base[0])) / 255;
    g = (g * static_cast<int>(base[1])) / 255;
    b = (b * static_cast<int>(base[2])) / 255;
}
'''
if renderer.count(renderer_anchor) != 1:
    raise SystemExit("Could not uniquely locate hud_renderer.h include")
renderer = renderer.replace(renderer_anchor, renderer_inject, 1)

init_anchor = "void HudSpriteRenderer::Init() {\n\torigSpriteEngfuncs.pfnSetCrosshair = gEngfuncs.pfnSetCrosshair;\n}"
init_replacement = "void HudSpriteRenderer::Init() {\n\torigSpriteEngfuncs.pfnSetCrosshair = gEngfuncs.pfnSetCrosshair;\n\thud_colorful_cvar = CVAR_CREATE(\"hud_colorful\", \"0\", FCVAR_ARCHIVE);\n}"
if renderer.count(init_anchor) != 1:
    raise SystemExit("Could not uniquely locate HudSpriteRenderer::Init")
renderer = renderer.replace(init_anchor, init_replacement, 1)

frame_anchor = "void HudSpriteRenderer::HUD_Frame(double time) {\n\t(void)time;\n\tRecalcHUDScale();"
frame_replacement = "void HudSpriteRenderer::HUD_Frame(double time) {\n\thud_colorful_phase = time * 0.35;\n\thud_colorful_phase -= static_cast<int>(hud_colorful_phase / 6.0) * 6.0;\n\tRecalcHUDScale();"
if renderer.count(frame_anchor) != 1:
    raise SystemExit("Could not uniquely locate HudSpriteRenderer::HUD_Frame")
renderer = renderer.replace(frame_anchor, frame_replacement, 1)

internal_anchor = "void HudSpriteRenderer::SPR_SetInternal(HSPRITE hPic, int r, int g, int b) {\n\tsprite = hPic;"
internal_replacement = "void HudSpriteRenderer::SPR_SetInternal(HSPRITE hPic, int r, int g, int b) {\n\tHudColorfulTransform(r, g, b);\n\tsprite = hPic;"
if renderer.count(internal_anchor) != 1:
    raise SystemExit("Could not uniquely locate HudSpriteRenderer::SPR_SetInternal")
renderer = renderer.replace(internal_anchor, internal_replacement, 1)

util_path.write_text(util, encoding="utf-8")
renderer_path.write_text(renderer, encoding="utf-8")
print("Injected client-side hud_colorful CVar and rainbow sprite tint")
