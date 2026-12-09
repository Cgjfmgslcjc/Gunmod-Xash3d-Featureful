#!/usr/bin/env python3
"""Inventory actual map/config payloads and literal map-resource references in pinned Gunmod."""
from __future__ import annotations
import argparse
import hashlib
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GUNMOD = ROOT / "upstream" / "gunmod"
PAK = GUNMOD / "android" / "pak"
MAP_SUFFIXES = {".bsp", ".map", ".rmf", ".wad", ".nav", ".nod"}
CONFIG_SUFFIXES = {".cfg", ".res", ".ent", ".fgd", ".json"}
SOURCE_SUFFIXES = {".c", ".cc", ".cpp", ".h", ".hpp", ".inl", ".qc", ".qci", ".cfg", ".res", ".ent", ".fgd", ".json"}
MAP_REFERENCE = re.compile(r"""(?P<path>(?:maps|mapsrc|resource)/[A-Za-z0-9_./+() -]+\.(?:bsp|map|rmf|wad|nav|nod|res|ent|cfg))\b""", re.I)
SKIP_PARTS = {".git", "build", "cmake-build-debug"}

def digest(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()

def strip_cpp_comments(text: str) -> str:
    # This source inventory only looks for literal map file paths. Removing
    # comments first prevents examples in comments from being counted as
    # runtime dependencies.
    text = re.sub(r"/\*.*?\*/", " ", text, flags=re.S)
    return re.sub(r"//[^\n]*", " ", text)

CODE_SUFFIXES = {".c", ".cc", ".cpp", ".h", ".hpp", ".inl"}
ENTITY_LINK = re.compile(
    r"\bLINK_(?:ENTITY|WEAPON)_TO_CLASS\s*\(\s*([A-Za-z_]\w*)\s*,\s*([A-Za-z_]\w*)\s*\)"
)
KEYVALUE_FUNCTION = re.compile(
    r"(?:void|bool|int)\s+([A-Za-z_]\w*)::KeyValue\s*\([^)]*\)\s*\{"
)
KEYVALUE_NAME = re.compile(
    r'(?:FStrEq|strcmp|stricmp|Q_stricmp)\s*\(\s*pkvd->szKeyName\s*,\s*"([^"]+)"'
)
CLASS_INHERITANCE = re.compile(
    r"\bclass\s+([A-Za-z_]\w*)\s*:\s*(?:public|protected|private)\s+([A-Za-z_]\w*)"
)

def source_files(root: Path):
    if not root.is_dir():
        return
    for path in root.rglob("*"):
        if path.is_file() and path.suffix.lower() in CODE_SUFFIXES and ".git" not in path.parts:
            yield path

def strip_disabled_cpp_blocks(text: str) -> str:
    # Exclude sample/test code wrapped in #if 0 (for example Gunmod's
    # unused my_monster SDK template) from runtime registration inventories.
    output = []
    disabled_depth = 0
    for line in text.splitlines(keepends=True):
        directive = line.strip()
        if disabled_depth:
            if re.match(r"#\s*(if|ifdef|ifndef)\b", directive):
                disabled_depth += 1
            elif re.match(r"#\s*endif\b", directive):
                disabled_depth -= 1
            continue
        if re.match(r"#\s*if\s+0(?:\s|$)", directive):
            disabled_depth = 1
            continue
        output.append(line)
    return "".join(output)

def extract_braced_body(text: str, open_brace: int) -> str:
    depth = 0
    for index in range(open_brace, len(text)):
        if text[index] == "{":
            depth += 1
        elif text[index] == "}":
            depth -= 1
            if depth == 0:
                return text[open_brace + 1:index]
    return text[open_brace + 1:]

def collect_entity_inventory(roots: list[tuple[Path, str]]):
    registrations = {}
    keyvalues = {}
    inheritance = {}
    for root, label in roots:
        for path in source_files(root):
            try:
                source = strip_disabled_cpp_blocks(
                    strip_cpp_comments(path.read_text(encoding="utf-8", errors="ignore"))
                )
            except OSError:
                continue
            relative = path.relative_to(root).as_posix()
            for classname, cpp_class in ENTITY_LINK.findall(source):
                registrations.setdefault(classname, []).append({
                    "class": cpp_class, "source": f"{label}/{relative}"
                })
            for derived, base in CLASS_INHERITANCE.findall(source):
                inheritance.setdefault(derived, set()).add(base)
            for match in KEYVALUE_FUNCTION.finditer(source):
                cpp_class = match.group(1)
                body = extract_braced_body(source, match.end() - 1)
                names = sorted(set(KEYVALUE_NAME.findall(body)))
                if names:
                    keyvalues.setdefault(cpp_class, set()).update(names)
    return registrations, keyvalues, inheritance

def inherited_keyvalues(classes, keyvalues, inheritance):
    found = set()
    pending = list(classes)
    visited = set()
    while pending:
        cpp_class = pending.pop()
        if cpp_class in visited:
            continue
        visited.add(cpp_class)
        found.update(keyvalues.get(cpp_class, set()))
        pending.extend(inheritance.get(cpp_class, set()))
    return found

def classify_entity(classname: str) -> str:
    for prefix, category in (
        ("monster_", "monster"), ("weapon_", "weapon"),
        ("ammo_", "ammo"), ("item_", "item"),
    ):
        if classname.startswith(prefix):
            return category
    return "map-or-other"

def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--json", action="store_true")
    args = parser.parse_args()
    if not GUNMOD.is_dir() or not PAK.is_dir():
        raise SystemExit("Pinned Gunmod source or android/pak directory is unavailable")

    payloads = []
    references = {}
    scanned = 0
    for path in GUNMOD.rglob("*"):
        if not path.is_file() or any(part in SKIP_PARTS for part in path.parts):
            continue
        rel = path.relative_to(GUNMOD).as_posix()
        if rel.startswith("android/pak/"):
            continue
        suffix = path.suffix.lower()
        if suffix in MAP_SUFFIXES | CONFIG_SUFFIXES:
            payloads.append({
                "path": rel,
                "kind": "map-or-map-resource" if suffix in MAP_SUFFIXES else "configuration-or-entity-definition",
                "bytes": path.stat().st_size,
                "sha256": digest(path),
            })
        if suffix in SOURCE_SUFFIXES:
            try:
                source = path.read_text(encoding="utf-8", errors="ignore")
            except OSError:
                continue
            scanned += 1
            if suffix in {".c", ".cc", ".cpp", ".h", ".hpp", ".inl"}:
                source = strip_cpp_comments(source)
            for match in MAP_REFERENCE.finditer(source):
                key = match.group("path").replace("\\", "/").lower()
                references.setdefault(key, set()).add(rel)

    gunmod_entities, gunmod_keyvalues, gunmod_inheritance = collect_entity_inventory([
        (GUNMOD / "dlls", "gunmod"),
    ])
    target_entities, target_keyvalues, target_inheritance = collect_entity_inventory([
        (ROOT / "upstream" / "halflife-featureful" / "dlls", "featureful"),
        (ROOT / "port" / "gunmod", "port"),
    ])
    entity_inventory = []
    for classname, definitions in sorted(gunmod_entities.items()):
        category = classify_entity(classname)
        source_classes = sorted({item["class"] for item in definitions})
        target_classes = sorted({item["class"] for item in target_entities.get(classname, [])})
        source_keys = sorted(inherited_keyvalues(source_classes, gunmod_keyvalues, gunmod_inheritance))
        target_keys = sorted(inherited_keyvalues(target_classes, target_keyvalues, target_inheritance))
        entity_inventory.append({
            "classname": classname,
            "category": category,
            "source_classes": source_classes,
            "source_files": sorted({item["source"] for item in definitions}),
            "registration_found_in_featureful_or_port": classname in target_entities,
            "target_classes": target_classes,
            "source_keyvalues": source_keys,
            "target_keyvalues": target_keys,
            "keyvalues_not_found_by_same_classname": sorted(set(source_keys) - set(target_keys)) if target_classes else source_keys,
        })
    unmatched_map_entities = [
        item for item in entity_inventory
        if item["category"] == "map-or-other" and not item["registration_found_in_featureful_or_port"]
    ]
    report = {
        "pinned_source": "nillerusr/gunmod@efc110d0e90d4dc3cebcfdcc3cdecc399cbdd7d1",
        "source_files_scanned_for_map_refs": scanned,
        "payloads": sorted(payloads, key=lambda x: x["path"].lower()),
        "map_resource_references": [
            {"path": key, "referenced_by": sorted(value)}
            for key, value in sorted(references.items())
        ],
        "entity_registrations": entity_inventory,
        "unmatched_map_or_other_entity_classnames": unmatched_map_entities,
        "summary": {
            "map_and_resource_payloads": sum(x["kind"] == "map-or-map-resource" for x in payloads),
            "config_and_entity_payloads": sum(x["kind"] == "configuration-or-entity-definition" for x in payloads),
            "map_resource_references": len(references),
            "gunmod_entity_classnames": len(entity_inventory),
            "entity_classnames_registered_in_featureful_or_port": sum(x["registration_found_in_featureful_or_port"] for x in entity_inventory),
            "unmatched_map_or_other_entity_classnames": len(unmatched_map_entities),
        },
        "interpretation": "Comment-only examples and runtime-generated node-graph paths are excluded; entity registration matching is by exact classname only. Unmatched names may be aliases, engine-provided classes, or genuine missing adapters and require manual classification.",
    }
    if args.json:
        print(json.dumps(report, ensure_ascii=False, indent=2))
    else:
        print("Gunmod map/config payload inventory")
        print(json.dumps(report["summary"], ensure_ascii=False))
        for item in report["payloads"]:
            print(f"{item['kind']}: {item['path']} ({item['bytes']} bytes)")
        for item in report["map_resource_references"]:
            print(f"map reference: {item['path']} <- {', '.join(item['referenced_by'])}")
        print("Unmatched map/other entity classnames (exact classname comparison):")
        for item in unmatched_map_entities:
            print(f"  {item['classname']} ({', '.join(item['source_classes'])})")
            if item["source_keyvalues"]:
                print(f"    keyvalues: {', '.join(item['source_keyvalues'])}")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
