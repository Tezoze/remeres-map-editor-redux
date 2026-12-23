# Brush Data in Client Ids

## 1. Pattern & Key Files
- `tools/tfs_rust/generate_brush_data.py`: turns the 7.6 brush files (`data/760`, server ids) into a complete modular folder in client ids, through `data/760/items.otb`.
- `data/tfs-772/`, `data/tfs-755/`: the generated folders. The editor loads them without translation.
- `data/tfs-<client>/item_changes.ron`: written by hand. The last overlay on `items.ron` for this client; gives a `disguise` to items its files have no picture for.
- `data/tfs-<client>/generated.json`: hash of every generated file, listed per script.
- `tools/tfs_rust/test_generate_brush_data.py`: unit tests.

## 2. When to Use It
Do:
- Run it again after `data/760`, the limits in `CLIENTS` or an `item_changes.ron` changed, and commit the result.
- Add an attribute to `ITEM_ATTRIBUTES` when a brush loader starts to read another item id.
Don't:
- Don't rename the folders to `data/772` or `data/755`: the standard clients use such names and would load client ids as server ids.
- Don't use `--force` before you have looked at the named files: they may hold tilesets saved in the editor.

## 3. Minimal Usage
```bash
python3 tools/tfs_rust/generate_brush_data.py --client 772 --items <server>/data/items/items.ron --dat <7.72>/Tibia.dat
python3 tools/tfs_rust/generate_brush_data.py --client 755 --items <server>/data/items/items.ron --dat <7.55>/Tibia.dat
python3 -m unittest tools/tfs_rust/test_generate_brush_data.py
```

## 4. Invariants & Pitfalls
- The script writes nothing when an id has no client id, is missing from `items.ron`, or is drawn as an id the client lacks, or when an item lies in two ground, wall, table or carpet brushes.
- `lookid` is a client id already. Border ids, and the `id` of `border`, `optional`, `match_border` and `replace_border`, are no items.
- Magic fields in brushes are changed to the ones that lie on maps (`FIELDS_ON_MAPS`); the raw tilesets keep both kinds.
- 7.55 has only client ids 100-4393 and 4597-4602, so most borders of grass, sea, sand and snow are missing there. `grass` and `swamp` come from `data/740`: one tile, no border. Mountain border 35 and flat roof border 8 keep only some of their edges.
- `creatures/creatures.xml` is written only when it does not exist. That file, and every file another script lists in `generated.json`, is never overwritten, not even with `--force`.
- A file listed for this script that it no longer makes is deleted. If it was changed since, the script stops unless `--force` is given.
- `items/items.xml` is empty on purpose: items come from `items.ron`, but the editor wants the file to exist.
