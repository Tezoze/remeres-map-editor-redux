# Items from items.ron (`dat_ron`)

## 1. Pattern & Key Files
- `item_definitions/formats/ron/ron_item_catalog.{h,cpp}`: text to rows, and changes on top of rows. No files, no wx.
- `item_definitions/formats/ron/ron_item_rows.{h,cpp}`: one row to one editor row (`FindUnusableField`, `DrawnClientId`, `ToDefinitionRow`). No wx.
- `item_definitions/formats/ron/ron_item_parser.{h,cpp}`: reads the files of an `ItemCatalogSource`; its errors name the file.
- `item_definitions/core/item_definition_resolver.cpp`: `resolveDatRon` joins the rows with the pictures of `Tibia.dat`.
- `item_definitions/core/item_reload_check.{h,cpp}`: which changes of the list an open map does not survive.

## 2. When to Use It
Do:
- Ask `UsesItemsOtb(mode)` when ids mean server ids, and `UsesItemsFile(mode)` when the client has an items file path.
- Add a field in `ron_item_rows.cpp` to both `ToDefinitionRow` and the list of its type, or a wrong value is ignored in silence.
Don't:
- Don't take a rule such as Pickupable from the client file. Only the flags in `CLIENT_FLAGS` come from there.
- Don't add a mode test such as `mode != DatOnly`: it is wrong for the next mode.

## 3. Minimal Usage
```cpp
const ItemCatalogSource source { .items_ron = base, .overlays = { changes_of_version, own_changes } };
PreparedVersionLoad prepared;
if (!g_version.PrepareVersionLoad(client.getID(), source, prepared, error, warnings)) {
	return false; // error names the file and the line, or the file, item and field
}
```

## 4. Invariants & Pitfalls
- The server id of an item is its id in `items.ron`; its client id is `disguise`, else the same id. Several items can share a client id.
- Rows drawn as themselves come first, so `findByClientId` returns the item itself and not one disguised as it.
- Ids below 100 are names of liquids and no items.
- An item whose picture the client lacks is left out and listed in the missing items report.
- Each file is checked for unusable values after it is applied. The server refuses the same files.
