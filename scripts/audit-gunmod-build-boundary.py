#!/usr/bin/env python3
"""Validate the Gunmod extension's client/server source ownership contract."""
from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CMAKE = ROOT / "cmake" / "GunmodProjectInclude.cmake"
GUNMOD = ROOT / "port" / "gunmod"

EXPECTED = {
    "shared": {"ar2.cpp", "big_cock.cpp"},
    "server": {
        "gunmod_rules.cpp", "prop.cpp", "gravgun.cpp", "ar2ball.cpp",
        "ar2_ammo.cpp", "ar2_server.cpp", "big_cock_ammo.cpp", "flying_crowbar.cpp",
        "bottle.cpp", "gateofbabylon.cpp", "gmgrenade.cpp",
    },
    "client": set(),
}


def source_list(text: str, name: str) -> set[str]:
    match = re.search(
        rf"set\(_gunmod_{name}_sources\s*(.*?)\)",
        text,
        re.DOTALL,
    )
    if not match:
        raise RuntimeError(f"missing CMake source list: {name}")
    return set(re.findall(r'\$\{_gunmod_root\}/([^"]+)', match.group(1)))


def check_preprocessor_balance(path: Path) -> list[str]:
    stack: list[int] = []
    failures: list[str] = []
    for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        directive = re.match(r"^\\s*#\\s*(if|ifdef|ifndef|endif|else|elif)\\b", line)
        if not directive:
            continue
        kind = directive.group(1)
        if kind in {"if", "ifdef", "ifndef"}:
            stack.append(number)
        elif kind == "endif":
            if not stack:
                failures.append(f"{path.name}:{number}: unmatched #endif")
            else:
                stack.pop()
        elif not stack:
            failures.append(f"{path.name}:{number}: #{kind} without an opening conditional")
    failures.extend(f"{path.name}:{line}: unclosed preprocessor conditional" for line in stack)
    return failures


def main() -> int:
    text = CMAKE.read_text(encoding="utf-8")
    lists = {name: source_list(text, name) for name in EXPECTED}

    failures: list[str] = []
    for name, expected in EXPECTED.items():
        actual = lists[name]
        if actual != expected:
            failures.append(
                f"{name} source ownership mismatch; "
                f"missing={sorted(expected - actual)}, unexpected={sorted(actual - expected)}"
            )
        for source in actual:
            if not (GUNMOD / source).is_file():
                failures.append(f"{name} source does not exist: {source}")

    all_sources = [source for values in lists.values() for source in values]
    if len(all_sources) != len(set(all_sources)):
        failures.append("a translation unit is assigned to more than one build class")

    for name in ("ar2_ammo.cpp", "ar2_server.cpp", "big_cock_ammo.cpp"):
        source = (GUNMOD / name).read_text(encoding="utf-8")
        if "#ifndef CLIENT_DLL" not in source or "#error" not in source:
            failures.append(f"{name} lacks a compile-time server-only guard")

    for name in ("ar2.cpp", "ar2_server.cpp", "ar2_ammo.cpp"):
        failures.extend(check_preprocessor_balance(GUNMOD / name))

    ar2 = (GUNMOD / "ar2.cpp").read_text(encoding="utf-8")
    for forbidden in ("CBasePlayerAmmo", "CAR2Ball::Shoot", "CBeam::BeamCreate", "CBigCockAmmoClip"):
        if forbidden in ar2:
            failures.append(f"shared ar2.cpp still owns server implementation: {forbidden}")
    if '#include "ar2_server.h"' not in ar2:
        failures.append("shared ar2.cpp does not call the isolated AR2 server service API")

    if "if(NOT TARGET server)" not in text or "if(NOT TARGET client)" not in text:
        failures.append("CMake does not fail when a required Featureful target is absent")

    if failures:
        for failure in failures:
            print("FAIL:", failure, file=sys.stderr)
        return 1

    print("OK: Gunmod shared/server/client source ownership is consistent")
    print(f"Shared weapon units: {', '.join(sorted(lists['shared']))}")
    print(f"Server-only units: {len(lists['server'])}; client-only units: {len(lists['client'])}")
    print("OK: AR2 ammo, beam and energy-ball services are isolated from client.dll")
    print("OK: missing Featureful targets fail configuration instead of producing incomplete DLLs")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
