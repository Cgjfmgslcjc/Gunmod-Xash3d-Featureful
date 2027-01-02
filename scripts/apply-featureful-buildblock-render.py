#!/usr/bin/env python3
"""Temporarily hook Featureful entity collection and post-world triangle rendering."""
from pathlib import Path
import sys

if len(sys.argv) != 3:
    raise SystemExit("usage: apply-featureful-buildblock-render.py <cl_dll/entity.cpp> <cl_dll/tri.cpp>")
entity_path, tri_path = map(Path, sys.argv[1:])
entity = entity_path.read_text(encoding="utf-8")
tri = tri_path.read_text(encoding="utf-8")
declaration = "bool GunmodBuildBlock_AddEntity(cl_entity_t* ent, const char* modelname);"
entity_hook = """#ifdef GUNMOD_EXTENSION_BUILD
\tif (GunmodBuildBlock_AddEntity(ent, modelname))
\t\treturn 0; // Custom world-space cube renderer replaces the sprite billboard.
#endif
"""
draw_declaration = "void GunmodBuildBlock_Draw();"
draw_hook = "\tgHUD.m_Spectator.DrawOverview();\n\tGunmodBuildBlock_Draw();\n"

if declaration not in entity or entity_hook not in entity:
    extern = 'extern "C"\n{'
    function = "int DLLEXPORT HUD_AddEntity( int type, struct cl_entity_s *ent, const char *modelname )\n{"
    if entity.count(extern) != 1 or entity.count(function) != 1:
        raise SystemExit("Could not uniquely locate Featureful HUD_AddEntity anchors")
    entity = entity.replace(extern, declaration + "\n\n" + extern, 1)
    entity = entity.replace(function, function + "\n" + entity_hook, 1)

if draw_declaration not in tri or draw_hook not in tri:
    function = "void DLLEXPORT HUD_DrawNormalTriangles()\n{"
    if tri.count(function) != 1:
        raise SystemExit("Could not uniquely locate Featureful HUD_DrawNormalTriangles")
    tri = tri.replace(function, draw_declaration + "\n\n" + function, 1)
    overview = "\t gHUD.m_Spectator.DrawOverview();"
    if tri.count(overview) != 1:
        overview = "\tgHUD.m_Spectator.DrawOverview();"
    if tri.count(overview) != 1:
        raise SystemExit("Could not uniquely locate spectator overview render anchor")
    tri = tri.replace(overview, draw_hook, 1)

entity_path.write_text(entity, encoding="utf-8")
tri_path.write_text(tri, encoding="utf-8")
print("Applied Build Block collection and post-world TriAPI render hooks")
