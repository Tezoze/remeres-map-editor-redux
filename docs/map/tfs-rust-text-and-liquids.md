# Texts and Liquids of a Map

## 1. Pattern & Key Files
- `game/map_text.{h,cpp}`: the bytes of a text on the map to characters and back. No wx.
- `game/liquids.{h,cpp}`: number, name and colour of every liquid. No wx.
- `ui/properties/liquid_choice.{h,cpp}`: the list of liquids in the property windows.
- `ItemDefinitionStore::dialect()`: which server the loaded items belong to. Set in `VersionManager::CommitPreparedVersion`.
- `tests/test_map_text.cpp`, `tests/test_liquids.cpp`, and the texts and liquids in `tests/test_tfs_rust_items.cpp`.

## 2. When to Use It
Do:
- Show `getText()` and `getDescription()` of an item through `MapTextToUtf8()`.
- Keep the text as the text box showed it, and store only what `EditedMapText()` returns.
- Ask `map.getVersion().dialect`. Drawing code and scripts have no map at hand; they ask `g_item_definitions.dialect()`.
Don't:
- Don't use `wxstr(item->getText())` or `nstr(text_ctrl->GetValue())`. The first is empty for a Latin-1 text, the second depends on the system.
- Don't write a liquid number in code, except `kNoLiquid` and `kWater`. The same number is another liquid on another server.

## 3. Minimal Usage
```cpp
const auto text = EditedMapText(shown.utf8_string(), text_field->GetValue().utf8_string(), map.getVersion().dialect);
if (!text) {
	DialogUtil::PopupDialog(this, "Error", wxstr(MapTextRefusal(text.error())), wxOK);
} else if (text->has_value()) {
	item->setText(**text);
}
```

## 4. Invariants & Pitfalls
- TFS-RUST reads one byte as one character (Latin-1), so every byte survives. The other servers use UTF-8; a bad byte is shown as U+FFFD and kept until the text is edited.
- Bytes 0x80 to 0x9F have no picture in Latin-1 and show as a box, such as the curly apostrophe of Windows (0x92) in some books.
- The server numbers liquids in their 7.x order and sends the colour to the client: `liquid_color` in its 7.72 protocol code. A number it does not know has colour 0.
- On standard maps the colour is always the number modulo 8.
- Lua sees texts of a TFS-RUST map as UTF-8 and those of other maps as the bytes in the file.
- A number that is not in the list is shown as "Unknown" and stays unless the user picks another liquid.
