#!/usr/bin/env python3
"""Temporarily hook Featureful HUD_AddEntity to render Build Blocks as textured quads."""
from pathlib import Path
import sys

if len(sys.argv) != 2:
    raise SystemExit("usage: apply-featureful-buildblock-render.py <Featureful>/cl_dll/entity.cpp")
path = Path(sys.argv[1])
source = path.read_text(encoding="utf-8")
declaration = "bool GunmodBuildBlock_AddEntity(cl_entity_t* ent, const char* modelname);"
hook = """#ifdef GUNMOD_EXTENSION_BUILD
\tif (GunmodBuildBlock_AddEntity(ent, modelname))
\t\treturn 0; // The custom renderer replaced the normal sprite billboard.
#endif
"""
if declaration in source and hook in source:
    print("Build Block client renderer hook already applied")
else:
    extern = 'extern "C"\n{'
    function = "int DLLEXPORT HUD_AddEntity( int type, struct cl_entity_s *ent, const char *modelname )\n{"
    if source.count(extern) != 1 or source.count(function) != 1:
        raise SystemExit("Could not uniquely locate Featureful HUD_AddEntity anchors")
    source = source.replace(extern, declaration + "\n\n" + extern, 1)
    source = source.replace(function, function + "\n" + hook, 1)
    path.write_text(source, encoding="utf-8")
    print("Applied Build Block textured-quad renderer hook")
