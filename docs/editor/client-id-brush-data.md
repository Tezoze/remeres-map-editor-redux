# Brush Data in Client Ids

## 1. Pattern & Key Files
- `tools/tfs_rust/generate_brush_data.py`: turns the 7.6 brush files (`data/760`, server ids) into a complete modular folder in client ids, through `data/760/items.otb`.
- `tools/tfs_rust/generate_creatures.py`: writes the server's monsters and NPCs into the same folders: `creatures/creatures.xml`, `tilesets/creatures/` and their entries in `palettes.xml`.
- `data/tfs-772/`, `data/tfs-755/`: the generated folders. The editor loads them without translation.
- `data/tfs-<client>/item_changes.ron`: written by hand. The last overlay on `items.ron` for this client; gives a `disguise` to items its files have no picture for.
- `data/tfs-<client>/generated.json`: hash of every generated file, listed per script.
- `tools/tfs_rust/test_generate_brush_data.py`, `test_generate_creatures.py`: unit tests.

## 2. When to Use It
Do:
- Run it again after `data/760`, the limits in `CLIENTS` or an `item_changes.ron` changed, and commit the result.
- Run `generate_creatures.py` for both folders after monsters or NPCs were added to the server, or got another name or look. Until then the editor shows an unknown look for them.
- Add an attribute to `ITEM_ATTRIBUTES` when a brush loader starts to read another item id.
Don't:
- Don't rename the folders to `data/772` or `data/755`: the standard clients use such names and would load client ids as server ids.
- Don't use `--force` before you have looked at the named files: they may hold tilesets saved in the editor.

## 3. Minimal Usage
```bash
python3 tools/tfs_rust/generate_brush_data.py --client 772 --items <server>/data/items/items.ron --dat <7.72>/Tibia.dat
python3 tools/tfs_rust/generate_brush_data.py --client 755 --items <server>/data/items/items.ron --dat <7.55>/Tibia.dat
python3 tools/tfs_rust/generate_creatures.py --server-data <server>/data --out data/tfs-772
python3 tools/tfs_rust/generate_creatures.py --server-data <server>/data --out data/tfs-755
python3 -m unittest tools/tfs_rust/test_generate_brush_data.py tools/tfs_rust/test_generate_creatures.py
```

## 4. Invariants & Pitfalls
- The script writes nothing when an id has no client id, is missing from `items.ron`, or is drawn as an id the client lacks, or when an item lies in two ground, wall, table or carpet brushes.
- `lookid` is a client id already. Border ids, and the `id` of `border`, `optional`, `match_border` and `replace_border`, are no items.
- Magic fields in brushes are changed to the ones that lie on maps (`FIELDS_ON_MAPS`); the raw tilesets keep both kinds.
- 7.55 has only client ids 100-4393 and 4597-4602, so most borders of grass, sea, sand and snow are missing there. `grass` and `swamp` come from `data/740`: one tile, no border. Mountain border 35 and flat roof border 8 keep only some of their edges.
- `generate_brush_data.py` writes `creatures/creatures.xml` only when it does not exist. It never overwrites that file or one another script lists in `generated.json`, not even with `--force`. So `palettes.xml` belongs to `generate_creatures.py`, which only adds entries to it: remove the entry of a lost tileset by hand.
- `generate_creatures.py` takes `rulesVersion` from the entry in `clients.toml` that uses the folder, and reads `versions/<v>/` and `removed.txt` over the base like the server. It needs Python 3.11. In a new folder it needs `--force` once, for the 7.6 `creatures.xml`.
- It writes nothing when a file has no name, a name is used twice, or a `world/*spawn*.xml` names a creature the server lacks. An NPC with the name of a monster is listed. It stands last in `creatures.xml`, which gives it its own look on the map, but it has no brush, because brushes are found by name alone.
- A creature without a look is shown as a fire (item 2118).
- A file listed for this script that it no longer makes is deleted. If it was changed since, the script stops unless `--force` is given.
- `items/items.xml` is empty on purpose: items come from `items.ron`, but the editor wants the file to exist.
