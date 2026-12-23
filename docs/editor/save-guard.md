# Save Guard and Crash Markers

## 1. Pattern & Key Files
- `editor/persistence/save_guard.{h,cpp}`: pure rules, free of wxWidgets. `WhySaveIsRefused` forbids a save (an unreadable companion file, a map with the [TFS-RUST mark](tfs-rust-map-mark.md), or one that was opened from or would be written into a server folder), `FilesChangedSince` names files that need a question, `IsInServerFolder` recognises a TFS-RUST server folder.
- `EditorPersistence::filesOfSave`: every file a save replaces or removes.
- `editor/persistence/crash_marker.{h,cpp}`: one `.saving-<process id>.txt` per running save in the local data folder.
- `map/map.h`: `file_stamps`, `companions` and `opened_from`, filled by `IOMapOTBM::loadMapFromDisk` and refreshed by `EditorPersistence::saveMap`.
- `ui/dialog_util.h`: `DialogUtil::ConfirmDialog`, a question with a named button and Cancel as default.
- `tests/test_save_guard.cpp`, `tests/test_editor_save.cpp`, `tests/test_disk_write_errors.cpp`, `tests/test_map_changed.cpp`.

## 2. When to Use It
Do:
- Ask `WhySaveIsRefused` before any new code writes a whole map, as `saveMap` and `CreateSnapshot` do.
- Stamp a companion file before reading it, and record it as `Unreadable` when it exists but does not parse.
- Call `Map::doChange()` and `Editor::notifyStateChange()` in every edit that does not go through `ActionQueue`, when it changed something. Only then does closing ask and the title show the star.
- Close a `NodeFileWriteHandle` and check `isOk()` afterwards: a full disk often shows only then.
Don't:
- Don't use `pugi::xml_document::save_file` for map files; it ignores errors of `fclose`. Use `saveXMLFile` in `map_xml_io.cpp`.

## 3. Minimal Usage
```cpp
map.file_stamps.push_back(StampFile(path)); // before reading
if (const auto reason = WhySaveIsRefused(map.companions, map.opened_from, target, map.getVersion().dialect)) {
	return fail(*reason);
}
const auto changed = FilesChangedSince(map.file_stamps, files_to_write);
if (!changed.empty() && !DialogUtil::ConfirmDialog("Files changed", list(changed), "Overwrite")) {
	return false;
}
```

## 4. Invariants & Pitfalls
- A target that exists without a stamp counts as changed. A new companion file must therefore be stamped by the loader and listed in `filesOfSave`.
- `filesOfSave` is also the list of files a save backs up, puts back when it fails, and names in the crash marker. A written file that is missing there has no backup.
- A backup that cannot be made ends the save before anything is written. That includes a backup name that another file of the same save uses: `h.xml` and `h.dat` both need `h.xml~`, and a companion named `h.xml~` needs it too, even before that file exists.
- A waypoints file is not read when the map itself holds waypoints. It gets no stamp, so the first save asks. Beside a TFS-RUST map it is never read, asked about, moved or written: `filesOfSave` does not list it.
- With Save As the file dialog has asked about the map itself, so only its companions are checked.
- Look for abandoned markers only at start, before the first save: a marker with our own process id is then from an earlier run.
- Tests answer dialogs with a `wxModalDialogHook` and need no display, see `tests/test_editor_save.cpp`.
