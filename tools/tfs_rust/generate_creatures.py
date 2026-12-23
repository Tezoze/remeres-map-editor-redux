#!/usr/bin/env python3
"""Turn the monsters and NPCs of a TFS-RUST server into the creatures of a brush folder.

Reads the Lua files the way the server does, with the folder of its rules version on
top, and writes to data/tfs-<client>/. See docs/editor/client-id-brush-data.md.
"""

from __future__ import annotations

import argparse
import re
import sys
import tomllib
import xml.etree.ElementTree as ET
from pathlib import Path, PurePosixPath

sys.path.insert(0, str(Path(__file__).resolve().parent))

from generate_brush_data import CREATURES_FILE, DATA_DIR, BrushDataError, read_xml, to_xml, write_files  # noqa: E402

SCRIPT_NAME = Path(__file__).name
TILESETS_DIR = "tilesets/creatures"
PALETTES_FILE = "palettes.xml"
OTHER_MONSTERS = "Other Monsters"
NPCS = "NPCs"

# Folders under versions/ for each rules version, the one that wins last.
VERSION_FOLDERS = {0: (), 740: (740,), 800: (800,), 860: (800, 860)}

# A fire: stands for creatures without a look, which could not be seen on the map.
ITEM_WITHOUT_LOOK = 2118
# The server's look type for an outfit that names none.
DEFAULT_LOOK_TYPE = 136

LUA_TOKEN = re.compile(
    r"""--\[(?P<c>=*)\[.*?\](?P=c)\] | --[^\n]*
      | (?P<token> \[(?P<s>=*)\[.*?\](?P=s)\] | "(?:[^"\\]|\\.)*" | '(?:[^'\\]|\\.)*' | \w+ | \S )""",
    re.DOTALL | re.VERBOSE,
)
CLOSING = {"{": "}", "(": ")", "[": "]"}


def lua_tokens(text):
    return [match["token"] for match in LUA_TOKEN.finditer(text) if match["token"]]


def read_table(tokens, start):
    """Fields `name = value` of the table that opens at start: a string token or a table of its own."""
    fields = {}
    closing = []
    for i in range(start, len(tokens)):
        token = tokens[i]
        if token in CLOSING:
            closing.append(CLOSING[token])
        elif token in CLOSING.values():
            closing.pop()
            if not closing:
                break
        elif len(closing) == 1 and tokens[i - 1] in "{,;" and tokens[i + 1:i + 2] == ["="]:
            value = tokens[i + 2] if i + 2 < len(tokens) else ""
            fields[token] = read_table(tokens, i + 2) if value == "{" else value
    return fields


def find_sequence(tokens, *wanted):
    """Index behind the first place where these tokens follow each other, or None."""
    size = len(wanted)
    return next((i + size for i in range(len(tokens) - size + 1) if tuple(tokens[i:i + size]) == wanted), None)


def unquote(token):
    return re.sub(r"\\(.)", r"\1", token[1:-1]) if token[:1] in ("'", '"') else None


def number(fields, key, default=0):
    value = fields.get(key, str(default))
    if not value.isdecimal():
        raise BrushDataError("%s is not a number: %s" % (key, value))
    return int(value)


def creature_node(name, kind, look, colours, look_item):
    node = ET.Element("creature", name=name, type=kind)
    if look:
        node.set("looktype", str(look))
        if any(colours):
            for part, colour in zip(("head", "body", "legs", "feet"), colours):
                node.set("look" + part, str(colour))
    else:
        node.set("lookitem", str(look_item or ITEM_WITHOUT_LOOK))
    return node


def read_monster(text):
    tokens = lua_tokens(text)
    behind = find_sequence(tokens, "return", "{")
    fields = read_table(tokens, behind - 1) if behind else {}
    name = unquote(fields.get("name", ""))
    if not name:
        raise BrushDataError("the monster has no name")
    outfit = fields.get("outfit")
    look = number(outfit, "look_type", DEFAULT_LOOK_TYPE) if outfit else 0
    outfit = outfit or {}
    colours = [number(outfit, "look_" + part) for part in ("head", "body", "legs", "feet")]
    return creature_node(name, "monster", look, colours, number(outfit, "look_type_ex"))


def read_npc(text):
    tokens = lua_tokens(text)
    behind = find_sequence(tokens, "NpcType", "(")
    name = unquote(tokens[behind]) if behind and behind < len(tokens) else None
    if not name:
        raise BrushDataError("the NPC has no name")
    behind = find_sequence(tokens, ":", "appearance", "(", "{")
    fields = read_table(tokens, behind - 1) if behind else {}
    colours = [number(fields, "look" + part) for part in ("Head", "Body", "Legs", "Feet")]
    return creature_node(name, "npc", number(fields, "lookType"), colours, number(fields, "lookTypeEx"))


def removals(layer):
    """Paths of removed.txt, and whether each one is a whole folder."""
    path = layer / "removed.txt"
    lines = path.read_text(encoding="utf-8-sig").splitlines() if path.is_file() else []
    entries = [line.split("#")[0].strip() for line in lines]
    return [(PurePosixPath(entry), entry.endswith("/")) for entry in entries if entry]


def is_skipped(path):
    return any(part.startswith(".") for part in path.parts) or path.name.startswith(("#", "README", "LICENSE"))


def lua_files(server_data, rules, folder):
    """Lua files the server reads from a folder: a version folder replaces, adds and removes files."""
    layers = [server_data, *(server_data / "versions" / str(version) for version in VERSION_FOLDERS[rules])]
    files = {}
    for layer in layers:
        for removed, whole_folder in removals(layer) if layer != server_data else ():
            files = {path: file for path, file in files.items()
                     if path != removed and not (whole_folder and path.is_relative_to(removed))}
        for file in (layer / folder).rglob("*.lua"):
            files[PurePosixPath(file.relative_to(layer).as_posix())] = file
    return [file for path, file in sorted(files.items()) if not is_skipped(path)]


def read_folder(files, read):
    creatures = {}
    for file in files:
        try:
            node = read(file.read_text(encoding="utf-8"))
        except (BrushDataError, UnicodeDecodeError) as error:
            raise BrushDataError("%s: %s" % (file.as_posix(), error)) from error
        if creatures.setdefault(node.get("name").lower(), node) is not node:
            raise BrushDataError("%s: the name '%s' is used twice" % (file.as_posix(), node.get("name")))
    return creatures


def read_creatures(server_data, rules):
    """Creatures by lower case name, the way the editor looks them up, and the NPCs named like a monster."""
    # A monster file is switched off by a # anywhere in its name, an NPC file only by one in front.
    monsters = read_folder([file for file in lua_files(server_data, rules, "monster") if "#" not in file.name], read_monster)
    npcs = read_folder(lua_files(server_data, rules, "npc/scripts"), read_npc)
    twins = [npcs[key] for key in sorted(npcs.keys() & monsters.keys())]
    for npc in twins:
        print("NPC '%s' has the name of a monster: it is drawn with its own look, but has no brush" % npc.get("name"))
    return dict(sorted((npcs | monsters).items())), twins


def check_spawns(server_data, creatures):
    files = sorted((server_data / "world").glob("*spawn*.xml"))
    if not files:
        raise BrushDataError("no spawn file in %s" % (server_data / "world"))
    missing = [
        "%s: the server has no creature '%s'" % (file.name, name)
        for file in files
        for name in sorted({node.get("name") for node in read_xml(file).iter() if node.tag in ("monster", "npc")})
        if name.lower() not in creatures
    ]
    if missing:
        raise BrushDataError("\n".join(missing))


def sort_into_tilesets(creatures, tilesets):
    """Keep the 7.6 order for creatures the server has. The others go to two tilesets of their own."""
    left = dict(creatures)
    sorted_tilesets = {}
    for path, source in tilesets.items():
        tileset = ET.Element("tileset", name=source.get("name"))
        for node in source:
            key = node.get("name").lower()
            if key in left and left[key].get("type") == node.get("type"):
                tileset.append(left.pop(key))
        sorted_tilesets[path] = tileset
    for name, kind in ((OTHER_MONSTERS, "monster"), (NPCS, "npc")):
        tileset = ET.Element("tileset", name=name)
        tileset.extend(node for node in left.values() if node.get("type") == kind)
        sorted_tilesets["%s/%s.xml" % (TILESETS_DIR, name)] = tileset
    return sorted_tilesets


def with_creature_tilesets(palettes_path, paths):
    """The palettes file with these tilesets under Creature, byte for byte the same when it has them."""
    root = read_xml(palettes_path)
    tileset = root.find("palette[@name='Creature']/tileset")
    if tileset is None:
        raise BrushDataError("%s has no Creature palette" % palettes_path)
    present = {node.get("file") for node in tileset}
    lacking = [path for path in paths if path not in present]
    if not lacking:
        return palettes_path.read_bytes()
    tileset.extend(ET.Element("include", file=path) for path in lacking)
    return to_xml(root)


def generate(server_data, out, rules, force, source_tilesets=DATA_DIR / "760" / TILESETS_DIR):
    creatures, twins = read_creatures(server_data, rules)
    check_spawns(server_data, creatures)
    tilesets = sort_into_tilesets(
        creatures, {"%s/%s" % (TILESETS_DIR, path.name): read_xml(path) for path in sorted(source_tilesets.glob("*.xml"))})

    root = ET.Element("creatures")
    root.extend(creatures.values())
    # The editor keeps the first of two with one name, so these come last.
    root.extend(twins)
    files = {CREATURES_FILE: to_xml(root)}
    files |= {path: to_xml(tileset) for path, tileset in tilesets.items()}
    files[PALETTES_FILE] = with_creature_tilesets(out / PALETTES_FILE, tilesets)
    write_files(out, files, force, script=SCRIPT_NAME, write_once=(), take_over=True, merged=(PALETTES_FILE,))

    npc_count = sum(node.get("type") == "npc" for node in creatures.values())
    print("rules %d: %d monsters and %d NPCs written to %s" % (rules, len(creatures) - npc_count, npc_count, out))


def rules_version(clients_path, folder_name):
    """Rules version of the client entry that uses a brush folder."""
    clients = tomllib.loads(clients_path.read_text(encoding="utf-8"))["clients"]
    versions = {client.get("rulesVersion", 0) for client in clients if client.get("dataDirectory") == folder_name}
    if len(versions) != 1 or not versions <= VERSION_FOLDERS.keys():
        raise BrushDataError("%s gives no single known rulesVersion for the folder %s" % (clients_path.name, folder_name))
    return versions.pop()


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--server-data", type=Path, required=True, help="data folder of the server")
    parser.add_argument("--out", type=Path, required=True, help="brush folder, such as data/tfs-772")
    parser.add_argument("--force", action="store_true", help="overwrite files that were changed by hand or in the editor")
    arguments = parser.parse_args()
    try:
        rules = rules_version(DATA_DIR / "clients.toml", arguments.out.resolve().name)
        generate(arguments.server_data, arguments.out, rules, arguments.force)
    except (BrushDataError, ET.ParseError, OSError) as error:
        print("error: %s" % error, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
