#!/usr/bin/env python3
"""Turn the 7.6 brush files, written in server ids, into a brush folder in client ids.

Writes data/tfs-<client>/, which the editor loads without translation. See
docs/editor/client-id-brush-data.md.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import re
import sys
import xml.etree.ElementTree as ET
from collections import defaultdict
from dataclasses import dataclass
from pathlib import Path
from typing import Callable

TOOLS_DIR = Path(__file__).resolve().parent.parent
DATA_DIR = TOOLS_DIR.parent / "data"
sys.path.insert(0, str(TOOLS_DIR))

import tibia_data  # noqa: E402


class BrushDataError(Exception):
    pass


@dataclass(frozen=True)
class Client:
    dat_signature: int
    limit: Callable[[int], bool]
    # Brushes taken from data/740, because the limit empties the ones of data/760.
    older_brushes: tuple = ()
    border_count: int | None = None
    brush_elements: int | None = None
    brush_names: int | None = None


CLIENTS = {
    772: Client(0x439D5A33, lambda client_id: True, border_count=55, brush_elements=489, brush_names=488),
    # 4394-4402 are a red carpet in 7.55 and rock in the 7.6 files.
    755: Client(0x437B2B8F, lambda client_id: 100 <= client_id <= 4393 or 4597 <= client_id <= 4602, ("grass", "swamp")),
}

SCRIPT_NAME = Path(__file__).name
RECORD_FILE = "generated.json"
CREATURES_FILE = "creatures/creatures.xml"
ITEMS_FILE = "items/items.xml"
ITEMS_XML = """<?xml version="1.0" encoding="utf-8"?>
<!-- Items come from items.ron. The editor only checks that this file exists. -->
<items />
"""

# Every attribute that holds an item id and is read by the brush, border and creature loaders.
ITEM_ATTRIBUTES = {
    "brush": ("server_lookid",),
    "item": ("id",),
    "door": ("id",),
    "carpet": ("id",),
    "borderitem": ("item",),
    "border": ("ground_equivalent",),
    "optional": ("ground_equivalent",),
    "replace_border": ("with",),
    "replace_item": ("id", "with"),
    "match_item": ("id",),
    "creature": ("lookitem",),
}
ITEM_NODES = ("item", "door", "carpet")

# Useless when one part is missing: a ship would have holes, a border rule would match too much.
WHOLE_NODES = {"composite", "tile", "specific", "conditions", "actions"}

# Server ids of magic fields in the 7.6 brushes and of the same fields as they lie on maps.
FIELDS_ON_MAPS = {1487: 1492, 1488: 1493, 1489: 1494, 1490: 1496, 1491: 1495, 1497: 1498, 1499: 2721}

EXCLUSIVE_BRUSH_TYPES = {"ground", "border", "wall", "wall decoration", "table", "carpet"}


class IdMap:
    """Client id of a server id, or None when the client id is outside the limit."""

    def __init__(self, client_ids, limit):
        self.client_ids = client_ids
        self.limit = limit

    def __call__(self, server_id):
        client_id = self.client_ids.get(server_id)
        if not client_id:
            raise BrushDataError("server id %d has no client id in items.otb" % server_id)
        return client_id if self.limit(client_id) else None


def translate(node, to_client):
    """Translate a node in place. Return False when nothing useful is left of it."""
    look_lost = False
    for attribute in ITEM_ATTRIBUTES.get(node.tag, ()):
        if attribute not in node.attrib:
            continue
        client_id = to_client(int(node.get(attribute)))
        if client_id is not None:
            node.set(attribute, str(client_id))
        elif node.tag == "brush":
            look_lost = True
        else:
            return False

    children = list(node)
    for child in children:
        if not translate(child, to_client):
            node.remove(child)
    if len(node) < len(children) and (node.tag in WHOLE_NODES or (len(node) == 0 and node.tag != "brush")):
        return False

    if look_lost:
        first_item = next(brush_item_ids(node), None)
        if first_item is None:
            del node.attrib["server_lookid"]
        else:
            node.set("server_lookid", str(first_item))
    return True


def translate_brushes(root, to_client):
    translate(root, lambda server_id: to_client(FIELDS_ON_MAPS.get(server_id, server_id)))


def item_range(node):
    first = int(node.get("id") or node.get("fromid"))
    last = int(node.get("toid") or first) if "id" not in node.attrib else first
    return range(min(first, last), max(first, last) + 1)


def range_node(first, last):
    if first == last:
        return ET.Element("item", id=str(first))
    return ET.Element("item", fromid=str(first), toid=str(last))


def compact(ids):
    ranges = []
    for item_id in sorted(set(ids)):
        if ranges and ranges[-1][1] == item_id - 1:
            ranges[-1][1] = item_id
        else:
            ranges.append([item_id, item_id])
    return [range_node(first, last) for first, last in ranges]


def translate_tileset(root, to_client):
    """Translate a tileset. Items between two brushes are sorted among themselves and stay there."""
    entries = []
    ids = []
    for node in list(root):
        root.remove(node)
        if node.tag == "item":
            ids += filter(None, map(to_client, item_range(node)))
            continue
        entries += compact(ids)
        ids = []
        if translate(node, to_client):
            entries.append(node)
    root.extend(entries + compact(ids))


def replace_brushes(root, older_root, names):
    for name in names:
        index = next(i for i, node in enumerate(root) if node.get("name") == name)
        root[index] = next(node for node in older_root if node.get("name") == name)


def brush_item_ids(brush):
    return (int(node.get("id")) for node in brush.iter() if node.tag in ITEM_NODES and "id" in node.attrib)


def remove_children(root, is_lost):
    for parent in root.iter():
        for child in list(parent):
            if is_lost(child):
                parent.remove(child)


def drop_lost_references(borders, brushes, tilesets, palettes, creature_names):
    """Remove empty borders, brushes and tilesets and everything that names them."""
    for border in list(borders):
        if len(border) == 0:
            borders.remove(border)
    edges = {(border.get("id"), item.get("edge")) for border in borders for item in border}
    border_ids = {border.get("id") for border in borders} | {"0"}
    names = {brush.get("name") for brush in brushes if any(brush_item_ids(brush))}

    def border_is_lost(node):
        return "id" in node.attrib and node.get("id") not in border_ids

    def is_lost(node):
        if node.tag == "brush":
            return node.get("name") not in names
        if node.tag in ("friend", "enemy"):
            return node.get("name") not in names | {"all"}
        if node.tag == "border":
            return border_is_lost(node) or node.get("to", "all") not in names | {"all", "none"}
        if node.tag == "optional":
            return border_is_lost(node)
        if node.tag == "specific":
            used = [*node.iter("match_border"), *node.iter("replace_border")]
            return any((rule.get("id"), rule.get("edge")) not in edges for rule in used)
        return False

    remove_children(brushes, is_lost)
    for path, tileset in list(tilesets.items()):
        remove_children(tileset, lambda node: node.tag == "brush" and node.get("name") not in names | creature_names)
        if len(tileset) == 0:
            del tilesets[path]
    remove_children(palettes, lambda node: node.tag == "include" and node.get("file") not in tilesets)


def apply_item_rows(drawn, text):
    """Add the `Item` and `Change` rows of a RON file to a table from item id to drawn id."""
    text = re.sub(r'"(?:[^"\\]|\\.)*"|//[^\n]*|/\*.*?\*/', "", text, flags=re.DOTALL)
    rows = re.split(r"\b(Item|Change)\(", text)
    drawn = dict(drawn)
    for kind, fields in zip(rows[1::2], rows[2::2]):
        id_field = re.match(r"\s*id:\s*(\d+)", fields)
        if not id_field:
            raise BrushDataError("%s row without id first: %s" % (kind, fields.strip()[:60]))
        item_id = int(id_field[1])
        if kind == "Item":
            drawn[item_id] = item_id
        elif item_id not in drawn:
            raise BrushDataError("change to unknown item %d" % item_id)
        elif re.search(r"\bunset:\s*\[[^\]]*\bdisguise\b", fields):
            drawn[item_id] = item_id
        if disguise := re.search(r"\bdisguise:\s*(?:Some\(\s*)?(\d+)", fields):
            drawn[item_id] = int(disguise[1])
    return drawn


def check_drawn(used_ids, drawn, client_ids):
    for item_id in sorted(used_ids):
        if item_id not in drawn:
            raise BrushDataError("item %d is missing from items.ron" % item_id)
        if drawn[item_id] not in client_ids:
            raise BrushDataError("item %d is drawn as %d, which the client does not have" % (item_id, drawn[item_id]))


def used_item_ids(root):
    ids = set()
    for node in root.iter():
        if node.tag == "item":
            ids.update(item_range(node))
        else:
            ids.update(int(node.get(name)) for name in ITEM_ATTRIBUTES.get(node.tag, ()) if name in node.attrib)
    return ids


def brush_problems(brushes):
    problems = []
    owners = defaultdict(set)
    names_with_items = {brush.get("name") for brush in brushes if any(brush_item_ids(brush))}
    for brush in brushes:
        if brush.get("name") not in names_with_items:
            problems.append("brush '%s' is empty" % brush.get("name"))
        if brush.get("type") in EXCLUSIVE_BRUSH_TYPES:
            for item_id in brush_item_ids(brush):
                owners[item_id].add(brush.get("name"))
    problems += ["item %d lies in several brushes: %s" % (item_id, ", ".join(sorted(names)))
                 for item_id, names in sorted(owners.items()) if len(names) > 1]
    return problems


@dataclass
class BrushFolder:
    borders: ET.Element
    brushes: ET.Element
    creatures: ET.Element
    palettes: ET.Element
    tilesets: dict

    def roots(self):
        return [self.borders, self.brushes, self.creatures, *self.tilesets.values()]

    def used_item_ids(self):
        return set().union(*map(used_item_ids, self.roots()))

    def files(self):
        roots = {
            "borders/borders.xml": self.borders,
            "brushes/brushes.xml": self.brushes,
            CREATURES_FILE: self.creatures,
            "palettes.xml": self.palettes,
            **self.tilesets,
        }
        return {path: to_xml(root) for path, root in roots.items()} | {ITEMS_FILE: ITEMS_XML.encode()}


def to_xml(root):
    ET.indent(root, "    ")
    return ('<?xml version="1.0" encoding="utf-8"?>\n%s\n' % ET.tostring(root, encoding="unicode")).encode()


def read_xml(path):
    return ET.parse(path).getroot()


def build_folder(client):
    source = DATA_DIR / "760"
    otb = tibia_data.OtbFile(source / "items.otb")
    to_client = IdMap({item.server_id: item.client_id for item in otb.parse()}, client.limit)

    folder = BrushFolder(
        borders=read_xml(source / "borders/borders.xml"),
        brushes=read_xml(source / "brushes/brushes.xml"),
        creatures=read_xml(source / CREATURES_FILE),
        palettes=read_xml(source / "palettes.xml"),
        tilesets={path.relative_to(source).as_posix(): read_xml(path) for path in sorted(source.glob("tilesets/**/*.xml"))},
    )
    replace_brushes(folder.brushes, read_xml(DATA_DIR / "740/brushes/brushes.xml"), client.older_brushes)

    translate(folder.borders, to_client)
    translate_brushes(folder.brushes, to_client)
    translate(folder.creatures, to_client)
    for tileset in folder.tilesets.values():
        translate_tileset(tileset, to_client)
    drop_lost_references(folder.borders, folder.brushes, folder.tilesets, folder.palettes,
                         {creature.get("name") for creature in folder.creatures})
    return folder


def folder_problems(folder, client):
    problems = brush_problems(folder.brushes)
    outside = sorted(item_id for item_id in folder.used_item_ids() if not client.limit(item_id))
    if outside:
        problems.append("ids outside the limit: %s" % outside)

    known = {node.get("name") for node in [*folder.brushes, *folder.creatures]}
    for path, tileset in folder.tilesets.items():
        problems += ["%s: no brush or creature '%s'" % (path, node.get("name"))
                     for node in tileset if node.tag != "item" and node.get("name") not in known]

    names = {brush.get("name") for brush in folder.brushes}
    for label, count, expected in (("borders", len(folder.borders), client.border_count),
                                   ("brush elements", len(folder.brushes), client.brush_elements),
                                   ("brush names", len(names), client.brush_names)):
        print("%s: %d" % (label, count))
        if expected is not None and count != expected:
            problems.append("expected %d %s, found %d" % (expected, label, count))
    print("tilesets: %d, item ids: %d" % (len(folder.tilesets), len(folder.used_item_ids())))
    return problems


def sha256(content):
    return hashlib.sha256(content).hexdigest()


def write_files(folder, files, force, script=SCRIPT_NAME, write_once=(CREATURES_FILE,), take_over=False, merged=()):
    """Write the files that belong to a script, delete the ones it no longer makes, and record the hashes.

    take_over: files another script recorded now belong to this one.
    merged: files made from their present content, so nothing in them can get lost.
    """
    record_path = folder / RECORD_FILE
    record = json.loads(record_path.read_text(encoding="utf-8")) if record_path.exists() else {}
    recorded = record.pop(script, {})
    if take_over:
        for paths in record.values():
            recorded |= {path: paths.pop(path) for path in files if path in paths}
    owned_by_others = {path for paths in record.values() for path in paths}
    own = {path: content for path, content in files.items() if path not in write_once and path not in owned_by_others}

    changed = []
    for path, content in own.items():
        target = folder / path
        if path not in merged and target.exists() and sha256(target.read_bytes()) not in (recorded.get(path), sha256(content)):
            changed.append(path)

    outdated = []
    for path in recorded.keys() - files.keys() - owned_by_others:
        target = folder / path
        # The record is an editable file, so it must not lead to a deletion outside the folder.
        if not target.resolve().is_relative_to(folder.resolve()) or not target.is_file():
            continue
        outdated.append(target)
        if sha256(target.read_bytes()) != recorded[path]:
            changed.append(path)
    if changed and not force:
        raise BrushDataError("changed since they were generated, --force overwrites or deletes them: %s" % ", ".join(sorted(changed)))

    for target in outdated:
        target.unlink()

    to_write = dict(own)
    for path in write_once:
        if path in files and path not in owned_by_others and not (folder / path).exists():
            to_write[path] = files[path]
    for path, content in to_write.items():
        target = folder / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(content)

    record[script] = {path: sha256(content) for path, content in sorted(own.items())}
    record_path.write_bytes((json.dumps(record, indent=4, sort_keys=True) + "\n").encode())


def read_drawn_ids(items_path, changes_path):
    drawn = apply_item_rows({}, items_path.read_text(encoding="utf-8"))
    if changes_path.exists():
        drawn = apply_item_rows(drawn, changes_path.read_text(encoding="utf-8"))
    return drawn


def read_client_ids(dat_path, signature):
    header = tibia_data.DatFile(dat_path).header()
    if header["datSignature"] != signature:
        raise BrushDataError("%s has signature %08X, expected %08X" % (dat_path, header["datSignature"], signature))
    first, last = tibia_data.dat_thing_range(header)["item"]
    return range(first, last + 1)


def generate(version, items_path, dat_path, force):
    client = CLIENTS[version]
    target = DATA_DIR / ("tfs-%d" % version)
    folder = build_folder(client)
    check_drawn(folder.used_item_ids(), read_drawn_ids(items_path, target / "item_changes.ron"),
                read_client_ids(dat_path, client.dat_signature))
    problems = folder_problems(folder, client)
    if problems:
        raise BrushDataError("\n".join(problems))
    files = folder.files() | {"materials.xml": (DATA_DIR / "760/materials.xml").read_bytes()}
    write_files(target, files, force)
    print("written: %s" % target)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--client", type=int, choices=sorted(CLIENTS), required=True)
    parser.add_argument("--items", type=Path, required=True, help="items.ron of the server")
    parser.add_argument("--dat", type=Path, required=True, help="Tibia.dat of the client")
    parser.add_argument("--force", action="store_true", help="overwrite or delete files that were changed by hand or in the editor")
    arguments = parser.parse_args()
    try:
        generate(arguments.client, arguments.items, arguments.dat, arguments.force)
    except (BrushDataError, tibia_data.ParseError, OSError) as error:
        print("error: %s" % error, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
