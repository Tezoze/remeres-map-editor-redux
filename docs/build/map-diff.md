# Comparing maps with map_diff

## 1. Pattern & Key Files
- `tools/map_diff/`: a small program that reads two OTBM maps, spawn files and house files and lists every difference in meaning. `otbm_meaning` reads maps, `map_xml_meaning` spawns and houses, `compare_lists.h` pairs items.
- It shares no code with the editor (only `ext/pugixml.hpp`): what a shared loader drops would be missing on both sides.
- `tests/support/otbm_builder.h`: builds small maps for tests, `tests/test_map_diff.cpp`: the tests.

## 2. When to Use It
Do:
- Compare a map before and after a save, always on copies.
- In tests, build a map with `OtbmBuilder`, save it and expect `CompareOtbm` to return an empty list.
Don't:
- Don't include editor headers in `tools/map_diff/`.
- Don't make the tool ignore something to get a test green.

## 3. Minimal Usage
```bash
tools/arch/build.sh map_diff
build-arch/map_diff old.otbm new.otbm --spawns old.xml new.xml --houses old-houses.xml new-houses.xml
```
```cpp
const auto map = rme::test::OtbmBuilder().tile({ 100, 100, 7 }).inlineItem(100).item(1628, rme::test::U16Attribute(24, 3301)).bytes();
const auto differences = rme::map_diff::CompareOtbm(map, saved); // std::expected
```
It prints the number of differences of each kind and the first 20. Exit code: 0 same meaning, 1 different, 2 unreadable or wrong arguments.

## 4. Invariants & Pitfalls
- Not a difference: how tiles are grouped into areas, tile order, escape bytes, an item without attributes as bare id or as node, order of attributes, every map description but the last, an empty list of towns or waypoints. In XML: white space, order of attributes, order of `<spawn>` and `<house>` blocks.
- Everything else is one, also a missing value against 0, the order of creatures inside a spawn, comments and unknown XML attributes.
- An item that is gone counts once. Its attributes and contents are shown in that line and not counted again.
- An unknown item attribute has no known length, so it is compared as bytes up to the end of the item.
- The reader refuses what the server refuses or skips without a word: unknown nodes, map or tile attributes, values after a child node, extra bytes, a second tile at one position. The message has the offset in the file.
- XML must pass pugixml and these checks: no `<` in a value, no `&` without a known name or number, no text outside of the root, no document type, at most 1000 levels. The server is stricter in rare cases, for example an attribute that stands twice or `--` inside a comment.
- An Order line shows ids. When these are the same on both sides, it shows the items with their values.
- Maps are read whole. Two maps of 75 MB (7.8 million tiles) need about 500 MB and 2 to 3 seconds.
