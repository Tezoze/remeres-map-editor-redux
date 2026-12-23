# The TFS-RUST Mark of a Map

## 1. Pattern & Key Files
- `map/map_version_id.h`: `MapDialect`, a field of `MapVersion`. `BaseMap::isTfsRust()` is the question every special rule asks.
- `editor/editor_factory.cpp`: sets the mark from `VersionManager::getLoadedDialect()` for new, opened and joined maps. The constructors of `Editor` and `EditorPersistence::importMap` give it to a map before it is read.
- `map/map_converter.cpp`: a map with tiles keeps its mark, and a marked map always has the one format of the server (`MAP_FORMAT`, `ITEMS_MAJOR`, `ITEMS_MINOR` in `io/tfs_rust_data.h`).
- `editor/persistence/map_import_decision.h`: which file may be imported into which map.
- `rme::tfs_rust::LooksLikeClientIds`: recognises a server map that is read with the server ids of 8.00.
- `tests/test_dat_ron_catalog.cpp`, tag `[mark]`.

## 2. When to Use It
Do:
- Ask `map.isTfsRust()`, or `iomap.version.dialect` where only the reader or writer is at hand.
- Start from `map.getVersion()` when you change a part of the version.
- Hide or disable a choice the server cannot read, and refuse it in the code below the window as well.
Don't:
- Don't ask for a client name, a version number or items 2.7: 8.00 maps of other servers have the same numbers.
- Don't ask the mode of the saved client. It can be changed while another item list is loaded; use `getLoadedDialect()`, which is `g_item_definitions.dialect()`.

## 3. Minimal Usage
```cpp
MapVersion version = map.getVersion(); // keeps the dialect
version.otbm = chosen;
map.convert(version);
if (map.isTfsRust()) {
	writeServerRules();
}
```

## 4. Invariants & Pitfalls
- The mark is not in the file. It follows from the client that reads the map, so it must be set before `Map::open`.
- Before reading, only the dialect is handed over. The rest of the version of a map that is not read yet has to stay as `Map()` made it, or standard maps load differently.
- Tiles in the copy buffer and in previews lie in a plain `BaseMap`, which has no mark.
- All open maps share the loaded client, so marked and other maps are never open together. "Reload Data Files" is refused when the client was changed to or from `items.ron`.
- `WhySaveIsRefused` takes the dialect, so a copy outside the server folder is refused too.
- A compressed file opens with a warning and then counts as uncompressed, as it will be saved.
- Live sessions are refused on both sides: host and guest compare only the items number.
