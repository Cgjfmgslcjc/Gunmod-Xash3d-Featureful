#!/usr/bin/env python3
"""Inventory every Gunmod C/C++ source against the pinned Featureful SDK.

This is deliberately read-only: it never copies files into, patches, or writes
under upstream/halflife-featureful. Matching Git blob IDs identify byte-identical
files; differing files require an extension-owned port or an explicit reuse
decision. Files absent from Featureful require an extension-owned implementation
unless they are platform/build glue or demonstrably obsolete.
"""
from __future__ import annotations

import argparse
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GUNMOD = ROOT / "upstream" / "gunmod"
FEATUREFUL = ROOT / "upstream" / "halflife-featureful"
SOURCE_SUFFIXES = {".c", ".cc", ".cpp", ".h", ".hpp", ".inl"}
SOURCE_ROOTS = ("dlls", "cl_dll", "game_shared", "common", "pm_shared")


def git_blob_map(repo: Path, roots: tuple[str, ...]) -> dict[str, str]:
    result = subprocess.run(
        ["git", "-C", str(repo), "ls-tree", "-r", "-z", "HEAD", "--", *roots],
        check=True, stdout=subprocess.PIPE,
    ).stdout
    files: dict[str, str] = {}
    for entry in result.split(b"\0"):
        if not entry:
            continue
        metadata, raw_path = entry.split(b"\t", 1)
        mode, kind, sha = metadata.decode("ascii").split()
        rel = raw_path.decode("utf-8", errors="surrogateescape")
        if kind == "blob" and Path(rel).suffix.lower() in SOURCE_SUFFIXES:
            files[rel] = sha
    return files


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--strict", action="store_true",
                        help="fail if any source file lacks an explicit parity decision")
    args = parser.parse_args()
    if not (GUNMOD / ".git").exists() and not (GUNMOD / ".git").is_file():
        raise SystemExit("Gunmod submodule is not initialized")
    if not (FEATUREFUL / ".git").exists() and not (FEATUREFUL / ".git").is_file():
        raise SystemExit("Featureful submodule is not initialized")

    source = git_blob_map(GUNMOD, SOURCE_ROOTS)
    target = git_blob_map(FEATUREFUL, SOURCE_ROOTS)
    identical = sorted(p for p, sha in source.items() if target.get(p) == sha)
    changed = sorted(p for p, sha in source.items() if p in target and target[p] != sha)
    missing = sorted(p for p in source if p not in target)

    print(f"Gunmod source files: {len(source)}")
    print(f"Byte-identical Featureful files: {len(identical)}")
    print(f"Same-path files with different contents: {len(changed)}")
    print(f"Gunmod-only source paths: {len(missing)}")
    for title, paths in (
        ("IDENTICAL (candidate for direct upstream reuse)", identical),
        ("CHANGED (must compare behavior; do not overwrite Featureful)", changed),
        ("GUNMOD-ONLY (must port or explicitly classify obsolete)", missing),
    ):
        print(f"\n## {title}")
        for item in paths:
            print(item)

    # A report is useful before decisions are recorded. Strict mode is intended
    # for CI after the port manifest has explicit coverage for every path.
    if args.strict and (changed or missing):
        print("\nFAIL: unresolved source parity remains; Featureful was not modified.",
              file=sys.stderr)
        return 1
    print("\nOK: read-only comparison completed; no upstream source was changed.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
