#!/usr/bin/env python3
"""Make Featureful's corpse queue safe when edict allocation is exhausted."""
from __future__ import annotations
import argparse
from pathlib import Path

INIT_OLD = """static void InitBodyQue()
{
\tstring_t istrClassname = MAKE_STRING( "bodyque" );

\tg_pBodyQueueHead = CREATE_NAMED_ENTITY( istrClassname );
\tentvars_t *pev = VARS( g_pBodyQueueHead );

\t// Reserve 3 more slots for dead bodies
\tfor( int i = 0; i < 3; i++ )
\t{
\t\tpev->owner = CREATE_NAMED_ENTITY( istrClassname );
\t\tpev = VARS( pev->owner );
\t}

\tpev->owner = g_pBodyQueueHead;
}"""
INIT_NEW = """static void InitBodyQue()
{
\tstring_t istrClassname = MAKE_STRING( "bodyque" );

\tg_pBodyQueueHead = CREATE_NAMED_ENTITY( istrClassname );
\tif( !g_pBodyQueueHead || g_pBodyQueueHead->free )
\t{
\t\tg_pBodyQueueHead = NULL;
\t\tALERT( at_console, "[Gunmod] Body queue unavailable: no free edicts\\n" );
\t\treturn;
\t}

\tentvars_t *pev = VARS( g_pBodyQueueHead );

\t// Reserve up to 3 more slots. If the edict pool is exhausted, close
\t// the ring using the slots already allocated instead of storing NULL.
\tfor( int i = 0; i < 3; i++ )
\t{
\t\tedict_t *pNext = CREATE_NAMED_ENTITY( istrClassname );
\t\tif( !pNext || pNext->free )
\t\t{
\t\t\tpev->owner = g_pBodyQueueHead;
\t\t\tALERT( at_console, "[Gunmod] Body queue reduced: edict pool exhausted\\n" );
\t\t\treturn;
\t\t}
\t\tpev->owner = pNext;
\t\tpev = VARS( pNext );
\t}

\tpev->owner = g_pBodyQueueHead;
}"""
COPY_OLD = """void CopyToBodyQue( entvars_t *pev ) 
{
\tif( ( pev->effects & EF_NODRAW ) || !pev->modelindex )
\t\treturn;

\tentvars_t *pevHead = VARS( g_pBodyQueueHead );"""
COPY_NEW = """void CopyToBodyQue( entvars_t *pev )
{
\tif( !pev || ( pev->effects & EF_NODRAW ) || !pev->modelindex )
\t\treturn;

\t// Bot quotas and crowded maps can exhaust the edict pool during
\t// world initialization. Never pass a missing body-queue edict to VARS().
\tif( !g_pBodyQueueHead || g_pBodyQueueHead->free )
\t\treturn;

\tentvars_t *pevHead = VARS( g_pBodyQueueHead );
\tif( !pevHead )
\t\treturn;"""
ADVANCE_OLD = """\tg_pBodyQueueHead = pevHead->owner;
}"""
ADVANCE_NEW = """\tedict_t *pNext = pevHead->owner;
\tg_pBodyQueueHead = ( pNext && !pNext->free ) ? pNext : g_pBodyQueueHead;
}"""

def replace_once(source: str, old: str, new: str, label: str) -> str:
    if new in source:
        return source
    if source.count(old) != 1:
        raise SystemExit(f"world.cpp: could not uniquely locate {label}")
    return source.replace(old, new, 1)

def transform(source: str) -> str:
    source = replace_once(source, INIT_OLD, INIT_NEW, "InitBodyQue")
    source = replace_once(source, COPY_OLD, COPY_NEW, "CopyToBodyQue entry")
    source = replace_once(source, ADVANCE_OLD, ADVANCE_NEW, "body queue advance")
    return source

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("world_cpp", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    original = args.world_cpp.read_text(encoding="utf-8-sig")
    updated = transform(original)
    if args.check:
        print("OK: body queue allocation and corpse copying are null-safe")
    else:
        args.world_cpp.write_text(updated, encoding="utf-8")
        print("Applied safe body-queue allocation/copy guards")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
