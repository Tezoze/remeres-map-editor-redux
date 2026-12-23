#!/usr/bin/env python3
"""Tests for generate_brush_data.py.

Run with:
    python3 -m unittest tools/tfs_rust/test_generate_brush_data.py
"""

import json
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import generate_brush_data as gen  # noqa: E402

LIMIT_755 = gen.CLIENTS[755].limit


def shifted(server_id):
    """Server id 1000 + n is client id n, so an untranslated id is easy to see."""
    return server_id - 1000


def limited(server_id):
    client_id = shifted(server_id)
    return client_id if LIMIT_755(client_id) else None


def translated(text, to_client=shifted):
    root = ET.fromstring(text)
    gen.translate(root, to_client)
    return root


def attribute_values(root, tag, attribute):
    return [node.get(attribute) for node in root.iter(tag)]


class TranslateIds(unittest.TestCase):
    def test_translates_through_the_otb_mapping(self):
        ids = gen.IdMap({1500: 137}, lambda client_id: True)
        self.assertEqual(ids(1500), 137)

    def test_unmapped_id_stops(self):
        ids = gen.IdMap({1500: 137, 20001: None}, lambda client_id: True)
        for server_id in (1501, 20001):
            with self.assertRaisesRegex(gen.BrushDataError, str(server_id)):
                ids(server_id)

    def test_every_item_attribute_is_translated(self):
        root = translated("""
            <brushes>
                <brush name="a" type="ground" server_lookid="1101" lookid="1101">
                    <item id="1102" chance="1103" />
                    <optional id="1104" ground_equivalent="1105" />
                    <border id="1106" ground_equivalent="1107">
                        <borderitem edge="n" item="1108" />
                        <specific>
                            <conditions>
                                <match_border id="1109" edge="n" />
                                <match_group group="1110" edge="n" />
                                <match_item id="1111" />
                            </conditions>
                            <actions>
                                <replace_border id="1112" edge="n" with="1113" />
                                <replace_item id="1114" with="1115" />
                            </actions>
                        </specific>
                    </border>
                </brush>
                <brush name="b" type="wall"><wall type="pole"><door id="1116" type="normal" open="true" /></wall></brush>
                <brush name="c" type="carpet"><carpet align="n" id="1117" /></brush>
            </brushes>""")
        expected = {
            ("brush", "server_lookid"): ["101", None, None],
            ("brush", "lookid"): ["1101", None, None],
            ("item", "id"): ["102"],
            ("item", "chance"): ["1103"],
            ("optional", "id"): ["1104"],
            ("optional", "ground_equivalent"): ["105"],
            ("border", "id"): ["1106"],
            ("border", "ground_equivalent"): ["107"],
            ("borderitem", "item"): ["108"],
            ("match_border", "id"): ["1109"],
            ("match_group", "group"): ["1110"],
            ("match_item", "id"): ["111"],
            ("replace_border", "id"): ["1112"],
            ("replace_border", "with"): ["113"],
            ("replace_item", "id"): ["114"],
            ("replace_item", "with"): ["115"],
            ("door", "id"): ["116"],
            ("carpet", "id"): ["117"],
        }
        for (tag, attribute), values in expected.items():
            with self.subTest(tag=tag, attribute=attribute):
                self.assertEqual(attribute_values(root, tag, attribute), values)

    def test_creature_lookitem_is_translated(self):
        root = translated('<creatures><creature name="t" looktype="1130" lookitem="1560" /></creatures>')
        self.assertEqual(root[0].attrib, {"name": "t", "looktype": "1130", "lookitem": "560"})

    def test_brushes_get_the_fields_a_map_uses(self):
        root = ET.fromstring('<brushes><brush name="f" server_lookid="1487">%s</brush></brushes>' % "".join(
            '<item id="%d" />' % i for i in (1487, 1488, 1489, 1490, 1491, 1497, 1499, 1500)))
        gen.translate_brushes(root, lambda server_id: server_id)
        self.assertEqual(root[0].get("server_lookid"), "1492")
        self.assertEqual(attribute_values(root, "item", "id"), ["1492", "1493", "1494", "1496", "1495", "1498", "2721", "1500"])


class Tilesets(unittest.TestCase):
    def test_ranges_are_expanded_sorted_and_compacted(self):
        mapping = {10: 300, 11: 100, 12: 101, 13: 102, 14: 299, 20: 500}
        root = ET.fromstring('<tileset name="t"><item fromid="10" toid="13" /><item id="14" /><item id="20" /></tileset>')
        gen.translate_tileset(root, mapping.get)
        self.assertEqual([node.attrib for node in root],
                         [{"fromid": "100", "toid": "102"}, {"fromid": "299", "toid": "300"}, {"id": "500"}])

    def test_items_stay_beside_their_brushes(self):
        root = ET.fromstring('<tileset name="t"><item id="1200" /><brush name="b" /><item id="1101" />'
                             '<creature name="c" lookitem="1560" /></tileset>')
        gen.translate_tileset(root, shifted)
        self.assertEqual([(node.tag, node.get("id") or node.get("lookitem")) for node in root],
                         [("item", "200"), ("brush", None), ("item", "101"), ("creature", "560")])

    def test_ids_outside_the_limit_leave_the_range(self):
        root = ET.fromstring('<tileset name="t"><item fromid="5390" toid="5405" /><item fromid="5590" toid="5610" /></tileset>')
        gen.translate_tileset(root, limited)
        self.assertEqual([node.attrib for node in root],
                         [{"fromid": "4390", "toid": "4393"}, {"fromid": "4597", "toid": "4602"}])


class Limit755(unittest.TestCase):
    def test_limit(self):
        inside = [i for i in range(0, 5100) if LIMIT_755(i)]
        self.assertEqual(inside, [*range(100, 4394), *range(4597, 4603)])

    def test_composite_is_dropped_as_a_whole(self):
        root = translated("""
            <brushes><brush name="ship" type="doodad" server_lookid="1200">
                <alternate>
                    <composite chance="1"><tile x="0" y="0"><item id="1200" /></tile></composite>
                    <composite chance="2">
                        <tile x="0" y="0"><item id="1200" /></tile>
                        <tile x="1" y="0"><item id="1201" /><item id="5400" /></tile>
                    </composite>
                </alternate>
                <alternate>
                    <composite chance="3"><tile x="0" y="0"><item id="5400" /></tile></composite>
                </alternate>
                <composite chance="4"><tile x="0" y="0"><item id="5400" /></tile></composite>
            </brush></brushes>""", limited)
        self.assertEqual(attribute_values(root, "composite", "chance"), ["1"])
        self.assertEqual(len(root.findall("brush/alternate")), 1)

    def test_lost_look_becomes_the_first_item(self):
        root = translated('<brushes><brush name="a" type="ground" server_lookid="5400" z-order="1">'
                          '<item id="5401" /><item id="1200" /></brush></brushes>', limited)
        self.assertEqual(root[0].attrib, {"name": "a", "type": "ground", "server_lookid": "200", "z-order": "1"})

    def test_empty_wall_parts_are_dropped(self):
        root = translated('<brushes><brush name="w" type="wall"><wall type="pole"><item id="5400" /></wall>'
                          '<wall type="corner"><item id="1200" /></wall></brush></brushes>', limited)
        self.assertEqual(attribute_values(root, "wall", "type"), ["corner"])

    def test_references_to_lost_borders_and_brushes_are_dropped(self):
        borders = translated("""
            <materials>
                <border id="1"><borderitem edge="n" item="1200" /><borderitem edge="s" item="5400" /></border>
                <border id="2"><borderitem edge="n" item="5401" /></border>
            </materials>""", limited)

        def specific(match, edge, replace):
            return ('<specific><conditions><match_border id="%d" edge="%s" /></conditions>'
                    '<actions><replace_border id="%d" edge="n" with="1300" /></actions></specific>' % (match, edge, replace))

        brushes = translated("""
            <brushes>
                <brush name="kept" type="ground" />
                <brush name="lost" type="ground" />
                <brush name="lost" type="ground"><item id="5402" /><border id="1" /></brush>
                <brush name="kept" type="ground">
                    <item id="1201" />
                    <optional id="2" />
                    <border id="1" to="none">%s%s%s%s</border>
                    <border id="2" to="all" />
                    <border id="0" />
                    <border id="1" to="lost" />
                    <friend name="lost" />
                    <friend name="kept" />
                    <enemy name="all" />
                </brush>
            </brushes>""" % (specific(1, "n", 1), specific(2, "n", 1), specific(1, "n", 2), specific(1, "s", 1)), limited)
        tilesets = {
            "tilesets/a.xml": ET.fromstring('<tileset name="a"><brush name="lost" /><brush name="kept" /><brush name="rat" /></tileset>'),
            "tilesets/b.xml": ET.fromstring('<tileset name="b"><brush name="lost" /></tileset>'),
        }
        palettes = ET.fromstring('<palettes><palette name="p"><tileset><include file="tilesets/a.xml" />'
                                 '<include file="tilesets/b.xml" /></tileset></palette></palettes>')
        gen.drop_lost_references(borders, brushes, tilesets, palettes, {"rat"})

        self.assertEqual(attribute_values(borders, "border", "id"), ["1"])
        self.assertEqual(attribute_values(brushes, "brush", "name"), ["kept", "kept"])
        self.assertEqual([(node.get("id"), node.get("to")) for node in brushes.iter("border")], [("1", "none"), ("0", None)])
        self.assertEqual(len(list(brushes.iter("specific"))), 1)
        self.assertEqual(len(list(brushes.iter("optional"))), 0)
        self.assertEqual(attribute_values(brushes, "friend", "name"), ["kept"])
        self.assertEqual(attribute_values(brushes, "enemy", "name"), ["all"])
        self.assertEqual(attribute_values(tilesets["tilesets/a.xml"], "brush", "name"), ["kept", "rat"])
        self.assertEqual(list(tilesets), ["tilesets/a.xml"])
        self.assertEqual(attribute_values(palettes, "include", "file"), ["tilesets/a.xml"])

    def test_older_brush_takes_the_place_of_the_same_name(self):
        root = ET.fromstring('<brushes><brush name="grass" server_lookid="1" /><brush name="pile" /></brushes>')
        old = ET.fromstring('<brushes><brush name="pile" z-order="9" /><brush name="grass" server_lookid="2" /></brushes>')
        gen.replace_brushes(root, old, ["grass"])
        self.assertEqual([node.attrib for node in root], [{"name": "grass", "server_lookid": "2"}, {"name": "pile"}])


class DrawnIds(unittest.TestCase):
    ITEMS = """ItemCatalog(items: [
        Item(id: 100, name: "a \\"b\\" disguise: 7)"),  // disguise: 8
        Item(id: 101, name: "c", disguise: 353, flags: [BlockSolid]),
        Item(id: 102, name: "d",
            disguise: Some(354),
        ),
        Item(id: 103, name: "e"),
    ])"""

    def test_reads_disguises(self):
        self.assertEqual(gen.apply_item_rows({}, self.ITEMS), {100: 100, 101: 353, 102: 354, 103: 103})

    def test_changes_are_applied(self):
        changes = """ItemChanges(changed: [
            Change(id: 100, disguise: 618),
            Change(id: 101, unset: [vocations, disguise]),
            Change(id: 102, name: "x"),
        ], added: [Item(id: 5000, name: "f", disguise: 105)])"""
        drawn = gen.apply_item_rows(gen.apply_item_rows({}, self.ITEMS), changes)
        self.assertEqual(drawn, {100: 618, 101: 101, 102: 354, 103: 103, 5000: 105})

    def test_change_to_unknown_id_stops(self):
        with self.assertRaisesRegex(gen.BrushDataError, "4711"):
            gen.apply_item_rows({}, "Change(id: 4711, disguise: 1)")

    def test_unexpected_row_form_stops(self):
        with self.assertRaises(gen.BrushDataError):
            gen.apply_item_rows({}, 'Item(name: "a", id: 100)')

    def test_id_missing_from_items_ron_stops(self):
        with self.assertRaisesRegex(gen.BrushDataError, "105"):
            gen.check_drawn({100, 105}, {100: 100}, range(100, 4403))

    def test_drawn_id_missing_from_the_client_stops(self):
        with self.assertRaisesRegex(gen.BrushDataError, "4597"):
            gen.check_drawn({4597}, {4597: 4597}, range(100, 4403))
        gen.check_drawn({4597}, {4597: 618}, range(100, 4403))


class ResultCheck(unittest.TestCase):
    def problems(self, brushes):
        root = ET.fromstring("<brushes>%s</brushes>" % brushes)
        return gen.brush_problems(root)

    def test_item_in_two_brushes_is_reported(self):
        for kind, body in (("ground", '<item id="1" />'), ("border", '<item id="1" />'),
                           ("wall", '<wall><door id="1" /></wall>'), ("table", '<table><item id="1" /></table>'),
                           ("carpet", '<carpet id="1" />')):
            with self.subTest(kind=kind):
                problems = self.problems('<brush name="a" type="ground"><item id="1" /></brush>'
                                         '<brush name="b" type="%s">%s</brush>' % (kind, body))
                self.assertEqual(len(problems), 1)
                self.assertIn("1", problems[0])

    def test_doodads_may_share_an_item(self):
        self.assertEqual(self.problems('<brush name="a" type="ground"><item id="1" /></brush>'
                                       '<brush name="b" type="doodad"><item id="1" chance="1" /></brush>'), [])

    def test_empty_brush_is_reported_unless_defined_later(self):
        self.assertEqual(self.problems('<brush name="a" type="ground" /><brush name="a" type="ground"><item id="1" /></brush>'), [])
        self.assertEqual(len(self.problems('<brush name="a" type="ground" />')), 1)


class WriteFiles(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = Path(folder.name) / "tfs-772"
        self.files = {"palettes.xml": b"old", "tilesets/a.xml": b"a", gen.CREATURES_FILE: b"creatures"}
        gen.write_files(self.folder, self.files, force=False)

    def record(self):
        return json.loads((self.folder / "generated.json").read_text())

    def read(self, name):
        return (self.folder / name).read_bytes()

    def test_hash_of_every_file_is_recorded(self):
        recorded = self.record()["generate_brush_data.py"]
        self.assertEqual(list(recorded), ["palettes.xml", "tilesets/a.xml"])
        self.assertEqual(recorded["tilesets/a.xml"], "ca978112ca1bbdcafac231b39a23dc4da786eff8147c4e72b9807785afee48bb")

    def test_untouched_file_is_updated(self):
        gen.write_files(self.folder, self.files | {"palettes.xml": b"new"}, force=False)
        self.assertEqual(self.read("palettes.xml"), b"new")

    def test_changed_file_is_not_overwritten(self):
        (self.folder / "tilesets/a.xml").write_bytes(b"saved in the editor")
        with self.assertRaisesRegex(gen.BrushDataError, "tilesets/a.xml"):
            gen.write_files(self.folder, self.files | {"palettes.xml": b"new"}, force=False)
        self.assertEqual(self.read("tilesets/a.xml"), b"saved in the editor")
        self.assertEqual(self.read("palettes.xml"), b"old")
        gen.write_files(self.folder, self.files, force=True)
        self.assertEqual(self.read("tilesets/a.xml"), b"a")

    def test_unrecorded_file_is_not_overwritten(self):
        (self.folder / "own.xml").write_bytes(b"by hand")
        with self.assertRaisesRegex(gen.BrushDataError, "own.xml"):
            gen.write_files(self.folder, self.files | {"own.xml": b"generated"}, force=False)

    def test_creatures_are_written_once_only(self):
        (self.folder / gen.CREATURES_FILE).write_bytes(b"from the server")
        for force in (False, True):
            gen.write_files(self.folder, self.files, force=force)
            self.assertEqual(self.read(gen.CREATURES_FILE), b"from the server")

    def test_files_of_the_creature_script_are_left_alone(self):
        record = self.record()
        record["generate_creatures.py"] = {"palettes.xml": "0", "tilesets/creatures/NPCs.xml": "1"}
        (self.folder / "generated.json").write_text(json.dumps(record))
        (self.folder / "palettes.xml").write_bytes(b"with NPCs")
        for force in (False, True):
            gen.write_files(self.folder, self.files, force=force)
            self.assertEqual(self.read("palettes.xml"), b"with NPCs")
            self.assertEqual(self.record()["generate_creatures.py"], record["generate_creatures.py"])
            self.assertNotIn("palettes.xml", self.record()["generate_brush_data.py"])

    def without_a(self):
        return {path: content for path, content in self.files.items() if path != "tilesets/a.xml"}

    def test_file_no_longer_generated_is_deleted(self):
        gen.write_files(self.folder, self.without_a(), force=False)
        self.assertFalse((self.folder / "tilesets/a.xml").exists())
        self.assertEqual(list(self.record()["generate_brush_data.py"]), ["palettes.xml"])

    def test_changed_file_no_longer_generated_needs_force(self):
        (self.folder / "tilesets/a.xml").write_bytes(b"saved in the editor")
        before = self.record()
        with self.assertRaisesRegex(gen.BrushDataError, "tilesets/a.xml"):
            gen.write_files(self.folder, self.without_a() | {"palettes.xml": b"new"}, force=False)
        self.assertEqual(self.read("tilesets/a.xml"), b"saved in the editor")
        self.assertEqual(self.read("palettes.xml"), b"old")
        self.assertEqual(self.record(), before)
        gen.write_files(self.folder, self.without_a(), force=True)
        self.assertFalse((self.folder / "tilesets/a.xml").exists())

    def test_missing_file_no_longer_generated_is_fine(self):
        (self.folder / "tilesets/a.xml").unlink()
        gen.write_files(self.folder, self.without_a(), force=False)
        self.assertEqual(list(self.record()["generate_brush_data.py"]), ["palettes.xml"])

    def test_file_taken_over_by_another_script_is_kept(self):
        record = self.record()
        record["generate_creatures.py"] = {"tilesets/a.xml": "0"}
        (self.folder / "generated.json").write_text(json.dumps(record))
        for force in (False, True):
            gen.write_files(self.folder, self.without_a(), force=force)
            self.assertEqual(self.read("tilesets/a.xml"), b"a")

    def test_nothing_outside_the_folder_is_deleted(self):
        outside = self.folder.parent / "outside"
        outside.mkdir()
        victim = outside / "a.xml"
        victim.write_bytes(b"a")
        (self.folder / "link").symlink_to(outside, target_is_directory=True)
        record = self.record()
        for path in ("../outside/a.xml", str(victim), "link/a.xml"):
            for force in (False, True):
                with self.subTest(path=path, force=force):
                    record["generate_brush_data.py"][path] = gen.sha256(b"a")
                    (self.folder / "generated.json").write_text(json.dumps(record))
                    gen.write_files(self.folder, self.files, force=force)
                    self.assertEqual(victim.read_bytes(), b"a")
                    self.assertNotIn(path, self.record()["generate_brush_data.py"])


if __name__ == "__main__":
    unittest.main()
