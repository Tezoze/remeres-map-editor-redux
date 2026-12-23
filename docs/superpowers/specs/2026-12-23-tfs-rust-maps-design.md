# TFS-RUST maps in the map editor: design

Status: option A approved by the owner on 23 December 2026. Changed since then: the findings of five reviewers are worked in.
Task list for the implementer: [2026-12-23-tfs-rust-maps.md](../plans/2026-12-23-tfs-rust-maps.md)

## What you get

- `forgotten.otbm` opens with the 7.72 client and `map750.otbm` with the 7.55 client, without a question.
- The editor reads `items.ron` from your server folder, so there is no copy to keep up to date.
- Saving changes only what you edited. Open and save without an edit gives back the same map, spawns and houses.
- Refresh tiles have a colour, their own on/off switch and their own brush.
- Key, level and quest doors show their numbers, and you can edit them.
- Monsters and NPCs show their server outfits, several per spawn, with their real radius.

It comes in three steps:

1. Both maps open correctly, and open and save gives back the same map. Saving your real maps is still switched off.
2. Editing is made safe (doors, borders, texts), then saving is switched on. Refresh tiles and door numbers follow.
   Monsters and NPCs are kept, but not drawn yet: you only see that a tile has a spawn.
3. Monsters and NPCs are drawn and can be edited.

The first save changes the files in git once, although their meaning stays the same: tiles are grouped differently, the house file
name in `forgotten.otbm` is corrected, and `spawns.xml` gets one newline.

## 1. Code audit and root cause

Upstream `master` (`d1e6d1e6`) checked against the map files of 23 December 2026. The editor itself was
not run: the numbers come from reading its code and replaying its rules on your files with scripts.

### What one open and save does today, with your ids read correctly

| | 7.72 map | 7.55 map | Why |
|---|---|---|---|
| Key, door and quest numbers lost | 284 on 229 items | 275 on 239 items | OTBM attributes 23 to 27 are unknown: the reader stops there and keeps the item without them |
| Items inside chests, boxes and bodies lost | 0 | 356, in 214 holders | contents are read only for types the item list calls a container |
| Monsters and NPCs kept | 9,777 of 23,705 | 9,426 of 22,774 | one creature per tile; spawns with radius 0 are dropped |
| Of those, saved under the wrong spawn | 8,556 | 8,237 | each spawn takes every creature inside its square |
| Spawn radius cut to 30 | 9,270 | 8,920 | a setting made for other servers |
| House size rewritten | all 861 | all 861 | the editor writes its own tile count. Your server computes rent from the size: 3.6 million gold in total would become 1.4 million |
| House names, rents and towns not loaded | all 861 | 0 | the map names `forgotten-house.xml`; the real file is `forgotten-houses.xml` |
| Items drawn as nothing | 207,134 | 211,171 | `disguise` in `items.ron` is unknown |
| Liquids shown as another liquid | 2,154 of 4,816 | 1,959 of 4,552 | the editor numbers liquids differently: your blood (5) is its lemonade |
| Tiles whose items change order in the game | 0 | 2,634 | loading the border files marks more items as "bottom", and the loader sorts by that mark |

With a plain 8.00 client it is worse. Both maps claim to be 8.00, so the editor opens them without a
question and misreads the items. One save then loses nearly all contained items and all 264 depot numbers (simulated, like the table).

Three root causes: the editor thinks in `items.otb` server ids, its spawn is an area that owns whatever
stands in it, and it knows nothing about how your server names and reads its files.

### Traps while editing

- Reshaping walls next to a door can replace the door with a plain wall. 897 of 2,137 numbered doors on the 7.72 map would go.
- Auto-border removes existing borders on ground its brushes do not know.
- The text window shows signs with accented letters as empty, and OK then deletes the text.
- The docked Tile Properties panel can write into the wrong map when two maps are open.
- On a full disk the save code writes past its buffer and the editor crashes.
- On a Wayland desktop the editor crashes as soon as it draws a map (tried, not simulated). Your September branch fixed this; `master` does not have the fix.

### What is already fine

Tile flags survive, refresh included, also on tiles without items. Map size, towns and item ids survive too.

### Your September branch

Merging it now conflicts in 76 files, so its good parts are ported by hand: the Wayland fix, the refresh
brush and icons, the `items.ron` tokenizer and the field id pairs. Its spreading of monsters over free
tiles is not ported: it would save 88% of them under another spawn. It also cannot read the version
overlays or `disguise`, which you added later.

## 2. Architecture: option A or option B

**Option A, targeted (recommended).** Keep the editor's model. A map opened with an `items.ron` client
gets one mark, "TFS-RUST map", and every special rule asks for that mark. New rules live in new files,
with small hooks in existing ones. Other people's maps behave as before, and you can keep merging upstream.

**Option B, deep rewrite.** Remove server ids from the whole editor, replace the spawn model for every
map format and rewrite saving. This is cleaner in the end, but it touches most of the program, conflicts
with every upstream merge and brings nothing more for your two maps.

## 3. Rules the work follows

1. **File contract.** A saved TFS-RUST map is OTBM header version 2 with items 2.7, uncompressed. It uses map
   attributes 1, 11 and 13, tile attributes 3 and 9, and item attributes 4, 5, 6, 7, 8, 10, 14, 15 and 23 to 28.
   Your server refuses a map with unknown map or tile attributes, so other formats are locked for these maps.
2. **Item list.** The base is `items/items.ron`, then the overlays of the rules version, then the map's own folder
   (`own/item_changes.ron`), merged field by field like the server does. `items.ron` decides what an item *is*; the client file only how it is *drawn*.
   Reading your own ids 50000 to 59999 needs nothing extra, because they use `disguise`.
3. **Finding the server.** A map in `<data>/world/` with `<data>/items/items.ron` beside it is a TFS-RUST map, and so is
   one in your own folder. The client is picked by map name. If none fits, the editor asks once and remembers.
   A map outside a server folder that could be either kind is asked about too: nothing in the file tells client ids from server ids.
4. **7.55 water.** 7.55 has one sea tile (618). Your map uses the six newer ones (4597 to 4602) because the server's fishing
   needs them. The editor draws them as 618 and saves them unchanged.
   Eight border pieces (4786, 4788, 4798, 4800), which today's converter run brought in, do not exist in 7.55 either. The editor keeps them and lists them; you decide what should stand there.
5. **Items.** Contents and attributes the editor does not know are kept and written back. Items keep the order of the file.
6. **Spawns.** A spawn owns its list of creatures, as in your files: radius, amount, time and direction as written. Nothing is guessed from positions.
7. **Houses.** The size from the file is kept and changes only by the tiles you add or remove. Files are found in the server's order.
8. **Saving.** Never overwrite a file that could not be read. Ask before overwriting one that changed on disk since it was opened.
9. **Brushes.** A script turns the 7.6 brush files into client ids once per client (`data/tfs-772`, `data/tfs-755`), so brushes
   and tilesets need no translation while the editor runs.

An 8.60 view of the same maps later needs one more client entry (rules version 860) and its own brush folder.

## 4. Tests

- A separate compare program, `map_diff`, reads two maps by itself and reports every difference in meaning. It must not share code
  with the editor's loader: whatever the loader drops would be missing on both sides. It is proven on your own history, where it has to find
  the door values that commit `8d80d90e` lost in October.
- Small maps built in the test code cover every case in the table above, and run in CI.
- Your real maps and client files stay private. A test runs on copies of them when their folders are given.
- **Saving a TFS-RUST map stays switched off until both real maps come back without a difference and the editing traps above are fixed.**
- Colours, windows and brushes need your eyes; each task lists what to look at.

## 5. Target and compatibility

- Built and tested on this machine (CachyOS). The code stays portable for the Windows build in CI.
- Maps of other servers load and save as before. Exceptions are bug fixes: the full-disk crash, doors lost to wall reshaping,
  flags lost by "merge paste", and safer saving. It refuses when a companion file could not be read, asks when a file changed on disk,
  and selecting something no longer counts as a change. An 8.00 map whose items look like client ids is opened only after a question.
- No change to the OTBM format for other maps. Attributes 23 to 28 are written only to TFS-RUST maps. Your files already contain them; other map
  editors that do not know them lose these numbers when they save.

## 6. Decisions (23 December 2026)

1. **Option A.**
2. **Commits:** one local commit per finished task on `feature/tfs-rust-maps`, nothing pushed.
3. **`map750.otbm` belongs to the editor.** The server's converter will write to another file and refuse to overwrite an existing map.

My choices, tell me if you want them different:

- Several monsters on one tile are shown as one picture with a label such as "Valkyrie x2", and edited in a list.
- Refresh tiles are yellow-green, without a text badge, because they can fill the whole screen.

## 7. Left out on purpose

- Timed autosave, staged writing of all three files, and rolling backups. Your maps are in git, and the existing rollback stays.
- Editing both maps in one window: they need different clients. Two editor windows work, once the shared crash marker is fixed (task 3).
- Live collaboration on TFS-RUST maps. It is refused, because it would drop spawns.
- Auto-border for much of the 7.55 terrain: no brush files exist for its grass, sand, snow and sea edges. Existing borders are left alone.
- Items from a second own folder of `dataLayers`: the editor reads the `item_changes.ron` beside the map only. Unknown items are kept and listed.
- Painting ground over a floor with an action id removes the number, as today. Undo brings it back.
- Taking tiles away from a house with saved things in it can stop the server from starting. The editor cannot know that.
- Spawns in `<map>-spawn-extra.xml` are neither shown nor changed.
- For the server, not the editor: 879 mugs, bottles and buckets on the 7.55 map have no count. The original game meant empty, but
  your server reads them as water. The editor leaves them as they are.
