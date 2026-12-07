#!/usr/bin/env python3
"""Audit the pinned Gunmod client source manifest without compiling server-only weapons."""
from __future__ import annotations
import argparse
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GUNMOD = ROOT / "upstream" / "gunmod"
FEATUREFUL = ROOT / "upstream" / "halflife-featureful"
SERVER_ONLY_WEAPONS = {
    "gravgun.cpp", "ar2.cpp", "big_cock.cpp", "gateofbabylon.cpp",
    "shockrifle.cpp", "displacer.cpp", "m249.cpp", "knife.cpp",
    "grapple.cpp", "unpredictedweapon.cpp",
}

def source_entries(makefile: Path) -> set[str]:
    """Read make/CMake source tokens; retain only C/C++ translation units."""
    text = makefile.read_text(encoding="utf-8", errors="ignore")
    text = re.sub(r"\\\\\n", " ", text)
    return {
        Path(token.strip('"\\'')).name.lower()
        for token in re.findall(r"[A-Za-z0-9_./+-]+\\.(?:c|cc|cpp)", text, re.I)
    }

def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--strict", action="store_true",
                        help="fail if any server-authoritative custom weapon is listed in Gunmod's client Android manifest")
    args = parser.parse_args()
    client_dir = GUNMOD / "cl_dll"
    manifest_candidates = [client_dir / "Android.mk", client_dir / "CMakeLists.txt"]
    manifests = [p for p in manifest_candidates if p.is_file()]
    if not manifests:
        raise SystemExit("Pinned Gunmod client Android.mk/CMakeLists.txt not found")
    client_sources: set[str] = set()
    for manifest in manifests:
        client_sources |= source_entries(manifest)

    events_dir = GUNMOD / "events"
    event_files = sorted(p.relative_to(GUNMOD).as_posix() for p in events_dir.rglob("*")
                         if p.is_file()) if events_dir.is_dir() else []
    custom_client_files = sorted(name for name in client_sources if name in SERVER_ONLY_WEAPONS)
    print(f"Client manifests: {', '.join(p.relative_to(GUNMOD).as_posix() for p in manifests)}")
    print(f"Client translation units discovered: {len(client_sources)}")
    print(f"Event script files discovered: {len(event_files)}")
    for path in event_files:
        print(f"  event: {path}")
    if custom_client_files:
        print("WARNING: server-authoritative custom weapon translation units appear in the client manifest:")
        for name in custom_client_files:
            print(f"  {name}")
        if args.strict:
            return 1
    else:
        print("OK: server-authoritative custom weapon implementations are not compiled into the client DLL")
    print("Next client-port audit: map each event script and HUD metadata file to Featureful client handlers; do not enable prediction by copying server weapon classes.")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
