#!/usr/bin/env python3
"""Guard Featureful GiveNamedItem against dynamic non-inventory entity types."""
from pathlib import Path
import sys

if len(sys.argv) != 2:
    raise SystemExit("usage: apply-featureful-dynamic-give.py <Featureful>/dlls/player.cpp")

path = Path(sys.argv[1])
source = path.read_text(encoding="utf-8-sig")
anchor = """void CBasePlayer::GiveNamedItem(const char *pszName , int spawnFlags)
{"""
replacement = """#ifdef GUNMOD_EXTENSION_BUILD
extern "C" int GunmodEntityRegistry_AllowGive(const char* classname);
#endif

void CBasePlayer::GiveNamedItem(const char *pszName , int spawnFlags)
{
#ifdef GUNMOD_EXTENSION_BUILD
	if (!GunmodEntityRegistry_AllowGive(pszName))
	{
		ALERT(at_console, "Gunmod give: '%s' is not a weapon or item\\n", pszName ? pszName : "");
		return;
	}
#endif"""
if replacement in source:
    print("Featureful GiveNamedItem dynamic-type guard already installed")
elif source.count(anchor) == 1:
    path.write_text(source.replace(anchor, replacement, 1), encoding="utf-8")
    print("Applied dynamic prop/item/weapon guard to Featureful GiveNamedItem")
else:
    raise SystemExit("Could not uniquely locate Featureful CBasePlayer::GiveNamedItem")
