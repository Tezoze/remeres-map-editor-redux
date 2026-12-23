# Items from items.ron (`dat_ron`)

## 1. Pattern & Key Files
- `item_definitions/formats/ron/ron_item_catalog.{h,cpp}`: text to rows, and changes on top of rows. No files, no wx.
- `item_definitions/formats/ron/ron_item_rows.{h,cpp}`: one row to one editor row (`FindUnusableField`, `DrawnClientId`, `ToDefinitionRow`). No wx.
- `item_definitions/formats/ron/ron_item_parser.{h,cpp}`: reads the files of an `ItemCatalogSource`; its errors name the file.
- `item_definitions/core/item_definition_resolver.cpp`: `resolveDatRon` joins the rows with the pictures of `Tibia.dat`.
- `io/tfs_rust_data.{h,cpp}`: `FindDataRoot` finds the server folder of a map, `ItemOverlays` its item changes. No wx.
- `ClientVersion::getItemCatalogSource`: the whole list for a client, or for a map with its `DataRoot`.
- `data/clients.toml`: `TFS-RUST 7.72` and `TFS-RUST 7.55`, with the keys `rulesVersion` and `serverMaps`.
- `item_definitions/core/item_reload_check.{h,cpp}`: which changes of the list an open map does not survive (`WhyReloadIsRefused`).

## 2. When to Use It
Do:
- Ask `UsesItemsOtb(mode)` when ids mean server ids, and `UsesItemsFile(mode)` when the client has an items file path.
- Add a field in `ron_item_rows.cpp` to both `ToDefinitionRow` and the list of its type, or a wrong value is ignored in silence.
Don't:
- Don't take a rule such as Pickupable from the client file. Only the flags in `CLIENT_FLAGS` come from there.
- Don't add a client setting in one place only: it must pass through TOML, `ClientConfigDraft`, `ClientProfileRecord` and `ClientVersion` (`backup`, `restore`, `clone`), or it is lost when the clients are saved.
- Don't add a mode test such as `mode != DatOnly`: it is wrong for the next mode.

## 3. Minimal Usage
```cpp
const auto data = rme::tfs_rust::FindDataRoot(map_file);
const ItemCatalogSource source = data ? client.getItemCatalogSource(*data) : client.getItemCatalogSource();
PreparedVersionLoad prepared;
if (!g_version.PrepareVersionLoad(client.getID(), source, prepared, error, warnings)) {
	return false; // error names the file and the line, or the file, item and field
}
```

## 4. Invariants & Pitfalls
- A map read with such a client gets the [TFS-RUST mark](tfs-rust-map-mark.md); rules for these maps ask for the mark, not for the client.
- The server id of an item is its id in `items.ron`; its client id is `disguise`, else the same id. Several items can share a client id.
- Rows drawn as themselves come first, so `findByClientId` returns the item itself and not one disguised as it.
- Order of the changes: rules version (860 is 800, then 860), the own folder of the map, then `data/<dataDirectory>/item_changes.ron` of the editor. The last one only gives pictures to items the client lacks.
- `itemsDbFile` is optional for these clients. It is used for new maps and maps outside a server folder; changes of a version are then found only when `items.ron` lies in a folder named `items`.
- A RON client keeps OTB 2.7 and OTBM 3 whatever template is applied, because that is what the server writes.
- `ResolveDataSourceSwitch` applies the template of the new source when a client becomes or stops being a RON client, and brings the old settings back on the way back. A new setting that depends on the source belongs in `ItemSourceSettings`.
- A new flag of the server belongs in `FLAG_NAMES` in `ron_item_catalog.cpp`, because an unknown one is an error.
- Ids below 100 are names of liquids and no items.
- An item whose picture the client lacks is left out and listed in the missing items report.
- Each file is checked for unusable values after it is applied. The server refuses the same files.
