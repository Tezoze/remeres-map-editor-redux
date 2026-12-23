# TFS-RUST Maps

## 1. Pattern & Key Files
A map of the TFS-RUST server must come back from a save with nothing changed but the edits. The parts have their own pages: [mark](../editor/tfs-rust-map-mark.md), [item list](../editor/items-ron-mode.md), [items](tfs-rust-items.md), [spawns](spawn-homes.md), [houses and file names](tfs-rust-houses.md), [save guard](../editor/save-guard.md).
- `tests/test_tfs_rust_roundtrip.cpp`: the gate. One map with every known case, saved and compared by [map_diff](../build/map-diff.md), which shares no code with the editor. `test_tfs_rust_real_maps` runs the part tagged `[real]` on copies of the real maps.
- `data/clients.toml`: the clients `TFS-RUST 7.72` and `TFS-RUST 7.55`.

## 2. When to Use It
Do:
- Run the gate, also with the real files, after every change to a reader, a writer, an import or the item list.
- Add a case to `everything()` when the server learns something new.
- Ask `map.isTfsRust()` (the mark) for a special rule. The mark comes from a client that reads `items.ron`, not from the file.
Don't:
- Don't write anything the contract below does not list. The server refuses a map with an unknown map or tile attribute.
- Don't write a text of the map back from a window when the user did not change it, see [texts](tfs-rust-text-and-liquids.md).

To add a client:
1. Generate its brush folder `data/tfs-<client>`, see [brush data](../editor/client-id-brush-data.md).
2. Copy a TFS-RUST entry in `data/clients.toml`. Set `name`, `version`, both signatures (the first four bytes of `Tibia.dat` and `Tibia.spr`), `dataDirectory`, `rulesVersion` (`0` for `items.ron` without changes, else the folder in `versions/`) and `serverMaps` (map names without `.otbm`).
3. Add the client and one of its maps to `real_maps_round_trip`.

## 3. Minimal Usage
```bash
export RME_TFS_DATA=<server>/data RME_TFS_CLIENT_772=<folder> RME_TFS_CLIENT_755=<folder>
tools/arch/build.sh test_tfs_rust_roundtrip
ctest --test-dir build-arch -R test_tfs_rust_r --output-on-failure   # without the variables the real maps are skipped, with a wrong folder they fail
```

## 4. Invariants & Pitfalls
- File contract: OTBM header version 2 (`MAP_OTBM_3`), items 2.7, uncompressed. Map attributes 1, 11, 13; tile attributes 3, 9; below a tile only items (node 6); item attributes 4 to 8, 10, 14, 15, 23 to 28, then the bytes the editor does not know.
- A save writes the map, its spawn file and its house file, nothing else. Waypoints always go into the map, whatever the preferences say.
- A snapshot, as made by "Remove unreachable tiles", is a whole map with files named after it. It lies beside the map.
- A `<map>-waypoint.xml` or `<map>-zones.xml` beside the map is neither read, written nor moved away: the server does not know them.
- The first save changes bytes but no meaning: tiles are grouped anew, towns are sorted by number and waypoints by name, a wrong house file name in the header is corrected. The second save is identical to the first.
- A tile that only a spawn, a waypoint or a house entrance needs is not written, nor is an empty tile.
- Refresh tiles (tile flag 32) need items, not a ground: `FlagBrush` paints them on items alone. The other flags still need a ground.
- Two towns with one number, two waypoints whose names differ only in upper and lower case, towns or waypoints without a name, at 0 or below floor 15, and tiles below floor 15 cannot be kept. Loading warns about each one.
- Of several tiles at one place the editor keeps the first that is not empty, the server the last. A house number alone makes a tile not empty. Loading says how many a save removes and names one place. `map_diff` refuses such a map.
