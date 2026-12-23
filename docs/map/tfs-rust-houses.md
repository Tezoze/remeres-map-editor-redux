# Houses and File Names of a TFS-RUST Map

## 1. Pattern & Key Files
- `io/tfs_rust_data.{h,cpp}`: `CompanionName` picks the spawn or house file the server would read, `CompanionNameFor` the name for a new one. No map, no wx.
- `io/server_house_xml.{h,cpp}`: `LoadServerHouses` and `WriteServerHouses`.
- `io/house_size.h`: `HouseSizeToWrite`, the size rule. `House::getFileSize()` and `setFileSize()` use it.
- `map/map.h`: `Map::house_document`, the house file as it was read. `game/house.h`: `file_id`, the number of the house in that file.
- `EditorPersistence::nameCompanions`: the names after "Save As" and the first save.
- `tests/test_house_size.cpp`, `tests/test_tfs_rust_data.cpp`, `tests/test_spawn_homes.cpp` (tag `[houses]`; `[real]` needs `RME_TFS_DATA`).

## 2. When to Use It
Do:
- Use `getFileSize()` for the size on a marked map (`map.isTfsRust()`). The server multiplies it with a price to get the rent.
- Set `file_id` to 0 on a house that moves to another map, or it takes over a row there.
- Compare with what the server would read, and write a value only when that differs, when a new field is added to `updateRow`.
Don't:
- Don't use `House::size()` for the file. It skips blocked tiles, so a new chest would change the rent.
- Don't look for a companion file by the name in the map header alone. It may be old.

## 3. Minimal Usage
```cpp
const auto exists = [&](const std::string& name) { return std::filesystem::is_regular_file(folder / name); };
map.housefile = CompanionName(Companion::Houses, "forgotten", map.housefile, exists);
```

## 4. Invariants & Pitfalls
- Order of the server (`pipeline.rs`): spawns `<map>-spawn.xml`, then the name in the header; houses `<map>-houses.xml`, `<map>-house.xml`, then the name in the header. The name that was used goes into the header with the next save.
- "Map Properties" locks both names, because the server would go on reading the file named after the map.
- A file in another folder is not read, and the map cannot be saved then.
- Everything the editor does not know (comments, attributes, rows without a number) is written back. A damaged number stays as it is until the value is edited.
- Of several rows for one house the last one counts. Rows of a removed house go with it.
- A house without tiles is kept. Tiles whose house has no row get none until the house is given a name or an exit.
- A house without a town, or with one that is not on the map, is valid. "Clear Invalid Houses" keeps it and only clears tiles whose house does not exist.
- An imported house without an exit stays without one. One whose exit would lie outside the map loses it. Without its houses, an import brings tiles that belong to no house. Its size, and that of the houses it is laid over or merged into, follows the tiles.
- Without a `guildhall` attribute the server decides by the name. The attribute is written only when it would decide otherwise.
