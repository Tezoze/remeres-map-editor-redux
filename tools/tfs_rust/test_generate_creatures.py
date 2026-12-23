#!/usr/bin/env python3
"""Tests for generate_creatures.py.

Run with:
    python3 -m unittest tools/tfs_rust/test_generate_creatures.py
"""

import contextlib
import io
import json
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import generate_brush_data as brush_data  # noqa: E402
import generate_creatures as gen  # noqa: E402

BEAR = """-- name = "not this"
return {
  schema = 1,
  attacks = { { name = "melee", skill = 24 } },
  name = "bear", --[[ name = "nor this" ]]
  outfit = { look_type = 16, look_head = 0, look_body = 0, look_legs = 0, look_feet = 0, corpse = 4030 },
}
"""
SAM = """local npc = NpcType("Sam")
npc:appearance({ lookType = 131, lookHead = 58, lookBody = 68, lookLegs = 109, lookFeet = 115 })
npc:dialogue(NpcDialogue({ { say = "npc:appearance({ lookType = 1 })" } }))
"""
TILESETS = {
    "Animals": '<creature name="bear" type="monster" looktype="99" /><creature name="Griffin" type="monster" looktype="98" />',
    "Bosses": '<creature name="The Old Widow" type="monster" looktype="208" />',
}
PALETTES = """<palettes>
    <palette name="Terrain"><tileset><include file="tilesets/terrain/Cave.xml" /></tileset></palette>
    <palette name="Creature"><tileset><include file="tilesets/creatures/Animals.xml" />
        <include file="tilesets/creatures/Bosses.xml" /></tileset></palette>
</palettes>"""


def monster(name, outfit="outfit = { look_type = 5 },"):
    return 'return { name = "%s", %s }' % (name, outfit)


def npc(name, look="lookType = 6"):
    return 'local npc = NpcType("%s")\nnpc:appearance({ %s })' % (name, look)


class ServerFolder(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        self.server = self.root / "server"
        self.out = self.root / "tfs-772"
        self.tilesets = self.root / "760/tilesets/creatures"
        for name, creatures in TILESETS.items():
            self.write(self.tilesets / (name + ".xml"), '<tileset name="%s">%s</tileset>' % (name, creatures))
        self.write(self.out / "palettes.xml", PALETTES)
        self.serve("monster/bear.lua", BEAR)
        self.serve("npc/scripts/sam.lua", SAM)
        self.spawn('<monster name="Bear" x="0" y="0" z="7" /><npc name="sam" x="0" y="0" z="7" />')

    def write(self, path, text):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")

    def serve(self, path, text):
        self.write(self.server / path, text)

    def spawn(self, creatures, name="spawns.xml"):
        self.serve("world/" + name, '<spawns><spawn centerx="1" centery="1" centerz="7" radius="1">%s</spawn></spawns>' % creatures)

    def generate(self, rules=0, force=False):
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            gen.generate(self.server, self.out, rules, force, self.tilesets)
        return output.getvalue()

    def creatures(self):
        root = ET.parse(self.out / "creatures/creatures.xml").getroot()
        return {node.get("name"): {key: value for key, value in node.attrib.items() if key != "name"} for node in root}

    def tileset(self, name):
        return [node.get("name") for node in ET.parse(self.out / "tilesets/creatures" / (name + ".xml")).getroot()]


class ReadsCreatures(ServerFolder):
    def test_monster(self):
        self.generate()
        self.assertEqual(self.creatures()["bear"], {"type": "monster", "looktype": "16"})

    def test_npc(self):
        self.generate()
        self.assertEqual(self.creatures()["Sam"], {"type": "npc", "looktype": "131", "lookhead": "58", "lookbody": "68",
                                                   "looklegs": "109", "lookfeet": "115"})

    def test_npc_that_looks_like_an_item(self):
        self.serve("npc/scripts/skull.lua", npc("Skull", "lookType = 0, lookHead = 0, lookTypeEx = 3114"))
        self.generate()
        self.assertEqual(self.creatures()["Skull"], {"type": "npc", "lookitem": "3114"})

    def test_creature_without_a_look_can_be_seen(self):
        self.serve("monster/trap.lua", monster("trap", "outfit = { look_type = 0, corpse = 2472 },"))
        self.serve("monster/ghost.lua", monster("ghost", ""))
        self.serve("npc/scripts/voice.lua", 'local npc = NpcType("Voice")')
        self.generate()
        for name in ("trap", "ghost", "Voice"):
            self.assertEqual(self.creatures()[name].get("lookitem"), "2118")

    def test_quotes_in_a_name(self):
        self.serve("monster/revenge.lua", "return { name = 'Tiquanda\\'s \"Revenge\"', outfit = { look_type = 120 } }")
        self.generate()
        self.assertIn("Tiquanda's \"Revenge\"", self.creatures())

    def test_shared_name_gives_the_npc_a_look_but_no_brush(self):
        self.serve("npc/scripts/bear.lua", npc("Bear"))
        output = self.generate()
        names = list(self.creatures())
        self.assertEqual(self.creatures()["bear"]["type"], "monster")
        self.assertEqual(self.creatures()["Bear"], {"type": "npc", "looktype": "6"})
        # The editor keeps the first of two and takes only the look of the other.
        self.assertLess(names.index("bear"), names.index("Bear"))
        self.assertEqual(self.tileset("NPCs"), ["Sam"])
        self.assertIn("Bear", output)

    def test_file_without_a_name_stops_with_its_path(self):
        for path, text in (("monster/nameless.lua", "return { attacks = { { name = \"melee\" } } }"),
                           ("npc/scripts/nameless.lua", "npc:appearance({ lookType = 6 })")):
            with self.subTest(path=path):
                self.serve(path, text)
                with self.assertRaisesRegex(brush_data.BrushDataError, path):
                    self.generate()
                (self.server / path).unlink()

    def test_look_that_is_no_number_stops_with_its_path(self):
        self.serve("npc/scripts/odd.lua", npc("Odd", "lookType = LOOK_ODD"))
        with self.assertRaisesRegex(brush_data.BrushDataError, "odd.lua.*lookType"):
            self.generate()

    def test_name_used_twice_stops(self):
        self.serve("monster/old/bear.lua", monster("BEAR"))
        with self.assertRaisesRegex(brush_data.BrushDataError, "BEAR"):
            self.generate()

    def test_spawned_name_the_server_lacks_stops(self):
        self.spawn('<npc name="Nobody" x="0" y="0" z="7" />', "other-spawn.xml")
        with self.assertRaisesRegex(brush_data.BrushDataError, "Nobody"):
            self.generate()
        self.assertFalse((self.out / "creatures").exists())

    def test_no_spawn_file_stops(self):
        (self.server / "world/spawns.xml").unlink()
        with self.assertRaisesRegex(brush_data.BrushDataError, "spawn"):
            self.generate()


class VersionFolders(ServerFolder):
    def setUp(self):
        super().setUp()
        self.serve("monster/animals/wolf.lua", monster("wolf"))
        self.serve("monster/slime.lua", monster("slime"))

    def test_base_ignores_the_versions(self):
        self.serve("versions/740/monster/slime.lua", monster("slime", "outfit = { look_type = 19 },"))
        self.generate()
        self.assertEqual(self.creatures()["slime"]["looktype"], "5")

    def test_version_replaces_adds_and_removes(self):
        self.serve("versions/740/monster/slime.lua", monster("slime", "outfit = { look_type = 19 },"))
        self.serve("versions/740/npc/scripts/ann.lua", npc("Ann"))
        self.serve("versions/740/removed.txt", "# not in 7.4\n./monster/animals/  # all of them\nnpc/scripts/sam.lua\n")
        self.spawn('<monster name="bear" x="0" y="0" z="7" />')
        self.generate(740)
        self.assertEqual(set(self.creatures()), {"bear", "slime", "Ann"})
        self.assertEqual(self.creatures()["slime"]["looktype"], "19")

    def test_860_stands_on_800(self):
        self.serve("versions/800/monster/slime.lua", monster("slime", "outfit = { look_type = 80 },"))
        self.serve("versions/800/monster/wolf.lua", monster("ice wolf"))
        self.serve("versions/860/monster/slime.lua", monster("slime", "outfit = { look_type = 86 },"))
        self.serve("versions/860/removed.txt", "monster/wolf.lua\n")
        self.generate(860)
        self.assertEqual(self.creatures()["slime"]["looktype"], "86")
        self.assertNotIn("ice wolf", self.creatures())
        self.assertIn("wolf", self.creatures())

    def test_files_the_server_skips(self):
        for path in ("monster/#off.lua", "monster/off#.lua", "npc/scripts/#off.lua", "npc/scripts/.off.lua", "monster/notes.md"):
            self.serve(path, "no creature")
        self.generate()
        self.assertEqual(set(self.creatures()), {"bear", "slime", "wolf", "Sam"})

    def test_rules_come_from_the_client_entry(self):
        clients = self.root / "clients.toml"
        clients.write_text("[[clients]]\ndataDirectory = 'tfs-755'\nrulesVersion = 740\n[[clients]]\ndataDirectory = '760'\n")
        self.assertEqual(gen.rules_version(clients, "tfs-755"), 740)
        with self.assertRaisesRegex(brush_data.BrushDataError, "tfs-999"):
            gen.rules_version(clients, "tfs-999")


class Tilesets(ServerFolder):
    def test_every_name_lies_in_exactly_one_tileset(self):
        self.serve("monster/slime.lua", monster("slime"))
        self.generate()
        self.assertEqual(self.tileset("Animals"), ["bear"])
        self.assertEqual(self.tileset("Bosses"), [])
        self.assertEqual(self.tileset("Other Monsters"), ["slime"])
        self.assertEqual(self.tileset("NPCs"), ["Sam"])

    def test_tileset_shows_the_look_of_the_server(self):
        self.generate()
        animals = ET.parse(self.out / "tilesets/creatures/Animals.xml").getroot()
        self.assertEqual(animals[0].get("looktype"), "16")

    def test_npc_leaves_the_monster_tileset(self):
        self.serve("npc/scripts/griffin.lua", npc("Griffin"))
        self.generate()
        self.assertEqual(self.tileset("Animals"), ["bear"])
        self.assertEqual(self.tileset("NPCs"), ["Griffin", "Sam"])

    def test_palette_lists_the_new_tilesets_once(self):
        self.generate()
        self.generate()
        palettes = {palette.get("name"): [node.get("file") for node in palette.iter("include")]
                    for palette in ET.parse(self.out / "palettes.xml").getroot()}
        self.assertEqual(palettes, {
            "Terrain": ["tilesets/terrain/Cave.xml"],
            "Creature": ["tilesets/creatures/%s.xml" % name for name in ("Animals", "Bosses", "Other Monsters", "NPCs")],
        })


class Record(ServerFolder):
    def setUp(self):
        super().setUp()
        palettes = (self.out / "palettes.xml").read_bytes()
        (self.out / "palettes.xml").unlink()
        self.brush_files = {"palettes.xml": palettes, "brushes/brushes.xml": b"brushes", "tilesets/creatures/Animals.xml": b"7.6 animals",
                            brush_data.CREATURES_FILE: b"7.6 creatures"}
        brush_data.write_files(self.out, self.brush_files, force=False)

    def record(self):
        return json.loads((self.out / "generated.json").read_text())

    def test_takes_over_its_files(self):
        self.generate(force=True)
        record = self.record()
        self.assertEqual(list(record["generate_brush_data.py"]), ["brushes/brushes.xml"])
        self.assertEqual(set(record["generate_creatures.py"]),
                         {"creatures/creatures.xml", "palettes.xml",
                          *("tilesets/creatures/%s.xml" % name for name in ("Animals", "Bosses", "NPCs", "Other Monsters"))})
        for path, recorded in record["generate_creatures.py"].items():
            self.assertEqual(brush_data.sha256((self.out / path).read_bytes()), recorded)

    def test_second_run_of_either_script_changes_nothing(self):
        self.generate(force=True)
        before = {path: path.read_bytes() for path in self.out.rglob("*") if path.is_file()}
        self.generate()
        with contextlib.redirect_stdout(io.StringIO()):
            brush_data.write_files(self.out, self.brush_files, force=True)
        self.assertEqual({path: path.read_bytes() for path in self.out.rglob("*") if path.is_file()}, before)

    def test_creatures_no_script_recorded_need_force(self):
        with self.assertRaisesRegex(brush_data.BrushDataError, "creatures.xml"):
            self.generate()

    def test_tileset_saved_in_the_editor_needs_force(self):
        self.generate(force=True)
        animals = self.out / "tilesets/creatures/Animals.xml"
        animals.write_bytes(b"saved in the editor")
        with self.assertRaisesRegex(brush_data.BrushDataError, "Animals.xml"):
            self.generate()
        self.assertEqual(animals.read_bytes(), b"saved in the editor")


if __name__ == "__main__":
    unittest.main()
