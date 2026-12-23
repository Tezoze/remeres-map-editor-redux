# Items of a TFS-RUST Map

## 1. Pattern & Key Files
- `source/io/otbm/item_serialization_otbm.cpp`: `readServerAttributes` and `writeServerAttributes`. What the editor has no place for goes into `InvalidOTBMItemData::rawTail` and is written back last.
- `source/game/item.h`: `carriesValues()`, `getRawTail()`, `isCountAbsent()` and the keys `ATTR_KEY_NUMBER` to `ATTR_CHEST_QUEST_NUMBER` (OTBM attributes 23 to 28).
- `source/game/complexitem.h`: `Container::keepContents`, `Teleport::isDestinationSet`.
- `source/map/tile_operations.h`: `moveSelectedItems`, `addTakenItem` and `merge` keep the order of the file.
- `Item::changeType`, `TileOperations::placeGround`, `BrushUtility::IsProtectedFromErasing`: change, replace or erase without losing values. `GroundBorderCalculator::keepsBorders`: borders beside a ground of no brush stay. `tests/test_edit_keeps_values.cpp` covers them.
- `tests/support/server_items.h`: `fixtures()`, one small tile for every case. `tests/test_tfs_rust_items.cpp` loads, saves, moves, cuts, pastes and undoes each; `tests/test_tfs_rust_roundtrip.cpp` puts all on one map.

## 2. When to Use It
Do:
- Ask `carriesValues()` before an item is dropped or replaced. `isComplex()` knows only the attribute map.
- Give an item another id with `changeType()`. It refuses when contents, a destination, a number or the original bytes would be lost.
- Clear borders before redrawing them with `cleanBordersToRedraw()`, and get the editor of a property panel from `EditorOfPanel()`.
- Ask `asContainer()` for contents. On these maps a chest or a hole in the ground is a `Container` when it holds something.
- Add a fixture to `fixtures()` when the server learns a new attribute.
Don't:
- Don't use `Tile::addItem` for items taken off another tile: it sorts, and a second ground replaces the first.
- Don't call `setSubtype` or `setDestination` with an unchanged value: that writes a value the file did not have.
- Don't write an attribute the server does not know. It then takes the item without any of its attributes.

## 3. Minimal Usage
```cpp
item->setAttribute(Item::ATTR_DOOR_LEVEL, 25); // written because it is there, also when it is 0
item->eraseAttribute(Item::ATTR_DOOR_LEVEL); // no longer written

const size_t moved = TileOperations::moveSelectedItems(*source, *empty_tile, editor.map);
```

## 4. Invariants & Pitfalls
- All of this asks `version.dialect` or `BaseMap::isTfsRust()`. Standard maps are read and written as before.
- `isInvalidOTBMItem()` is about unreadable items only. An item with a raw tail is drawn and edited like any other.
- An unknown attribute has no known length, so everything behind it is kept with it.
- An action id, unique id, door or depot number of 0 and an empty text are not written. They mean the same as a missing one.
- What the item holds itself wins over the same number in the raw tail, also after the item became another kind.
- `isSavedAsRead()` is true for an item with a node whose id is not in the item list or whose contents cannot be read. It is written back as the bytes it was read from, so the property windows and Lua refuse to change its values. Ask it before offering an edit.
- `carriesValues()` ignores numbers of 0 and empty texts, and also counts contents that could not be read.
- Attributes 23 and 24 are file names in the header of a Canary map. Never list both meanings in one `switch`.
