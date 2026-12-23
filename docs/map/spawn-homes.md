# Spawns of a TFS-RUST Map

## 1. Pattern & Key Files
- `game/spawn_entry.{h,cpp}`: `SpawnEntry`, one creature of a spawn, `SpawnLabel` ("Rat x3, Wolf"), and `SpawnRawBlock`, a part of the file kept as text. No map, no wx.
- `io/spawn_home_xml.{h,cpp}`: `ReadSpawnFile` and `WriteSpawnFile`, the spawn file to plain data and back. No map, no wx.
- `io/map_xml_io.cpp`: `loadSpawnHomes` and `buildSpawnHomes` move that data onto the map and off it.
- `game/spawn.h`: `Spawn` with `getEntries()`, `setEntries()`, `getLabel()`, `extra`, `file_order`, `getRadius()` and `join()`.
- `map/map.h`: `Map::spawn_raw_blocks`, the parts that belong to no spawn.
- `rendering/drawers/overlays/spawn_home_drawer.{h,cpp}`: draws marker, first creature, label and radius on the map, in the drag shadow and in the paste preview.
- `tests/test_spawn_label.cpp`, `tests/test_spawn_home_xml.cpp`, `tests/test_spawn_homes.cpp` (tag `[real]` needs `RME_TFS_DATA`).

## 2. When to Use It
Do:
- Read the creatures of a marked map (`map.isTfsRust()`) from `tile->spawn->getEntries()`; `Tile::creature` is always empty there.
- Use `g_creatures.lookOf(name, is_npc)` for the look of an entry: an NPC can have the name of a monster.
- Use `getRadius()` when a missing radius matters. `getSize()` is 0 then.
- Use `join()` when two spawns meet on one tile, or the creatures of one are lost.
Don't:
- Don't ask `TileLocation::getSpawnCount()` or `Map::getSpawnList()` on a marked map: covered tiles are not counted, because a radius of 5000 would create millions of floors.
- Don't add an editing path around the locks. Until spawns can be edited as a whole, tools of standard maps would cut a radius or place a creature that belongs to no spawn.

## 3. Minimal Usage
```cpp
if (map.isTfsRust() && tile->spawn) {
	for (const SpawnEntry& entry : tile->spawn->getEntries()) {
		if (entry.kind != SpawnEntry::Kind::Raw) {
			count(entry.name);
		}
	}
}
```

## 4. Invariants & Pitfalls
- Only a file that already has the layout of the editor comes back byte for byte, apart from one newline at its end. The spawn files of the server have it: UTF-8, tabs, attributes in the order of `writeEntry`. The first save gives any other file this layout; its meaning stays.
- Whatever does not fit the fields exactly, such as `x="+1"`, a second `name` or `<tvpspawn>`, stays text. Never guess a value.
- The radius is an outline, and only for spawns that are selected or under the mouse: ten squares of radius 50 overlap on one screen. The outline is found while the centre is at most 128 tiles outside the view.
- The marker is drawn before the creature, because both stand on the centre.
- `SpawnHomeDrawer` draws nothing on other maps; `ZoneOverlayDrawer` draws no spawns on marked maps.
- Two spawns with one centre become one with the larger radius, and the map gets a warning.
- Saving fails when a tile has a `Tile::creature`, or when fewer parts were written than the map holds.
- Order in the file is `file_order`, then position. New and imported spawns come last.
- Importing a map does not take over its `spawn_raw_blocks`; the message at the end gives their number.
- The brushes, windows, bulk commands, "Validate Spawns" and Lua setters refuse marked maps. Only move, copy, paste and delete change a spawn.
