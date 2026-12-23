# Map Version Mismatch Handling & Force Load

## 1. Pattern & Key Files
- `editor/persistence/map_load_decision.h` & `editor/persistence/switch_client_preflight.h`: Stateless load decision and `EvaluateSwitchPrecondition` rules.
- `app/client_config/client_version_selector.{h,cpp}`: which client a map needs. By numbers for standard maps, `SelectServerMapProfileId` by map name for TFS-RUST maps, `MustAskForClient` when the file does not tell.
- `ui/dialogs/client_mismatch_presentation.h`: Stateless presentation builder formatting `OTBM X · OTB M.m` (`\xC2\xB7`), tooltips, and switch-unavailable notices.
- `ui/dialogs/client_mismatch_dialog.{h,cpp}`: Two-card comparison dialog with `Switch Client | Force Load | Cancel` footer (never opens a folder picker).
- `editor/managers/editor_manager.{h,cpp}`: `SwitchClientVersionForLoad`, `CountRealOpenMaps`, and non-destructive two-phase `CloseAllEditors`.
- `tests/test_map_load_decision.cpp`, `tests/test_switch_client_preflight.cpp`, `tests/test_client_mismatch_presentation.cpp`: Catch2 coverage.

## 2. When to Use It
Do:
- Evaluate `SwitchPreconditionStatus` via const `hasConfiguredClientPath() && getClientPath().DirExists()` and `CheckModularClientData` before showing `ClientMismatchDialog`.
- Pass `MapVersion`, UTF-8 map filename, and `SwitchPreconditionStatus` into `ClientMismatchDialog`.
- Pass the `ItemCatalogSource` of the map, not the one of the client, to `CheckModularClientData`, `PrepareVersionLoad` and `MapLoadDecisionInput::map_catalog`.
- Build every `ClientVersionCandidate` with `ClientVersion::toCandidate()` or `getCandidates()`.
Don't:
- Don't match a client with `items.ron` by item numbers: its maps carry the same numbers as 8.00 maps.
- Don't call `loadValidPaths()` during map open/mismatch handling, mix wxWidgets UI into presentation/preflight headers, or use raw non-ASCII literals in C++.

## 3. Minimal Usage
```cpp
const auto status = EvaluateSwitchPrecondition({
	.is_same_client = current->getID() == target->getID(),
	.has_modular_data = g_version.CheckModularClientData(*target, item_catalog, err),
	.has_configured_client_paths = target->hasConfiguredClientPath() && target->getClientPath().DirExists(),
});
ClientMismatchDialog dlg(g_gui.root, *current, *target, ver, filename, CountRealOpenMaps(), status);
```

## 4. Invariants & Pitfalls
- **Const check before modal**: Never call non-const `hasValidPaths()` when constructing `ClientMismatchDialog` (it emits `wxLogError` dialogs).
- **Default button**: `Force Load` (`PrimaryButton`, `SetDefault`) is always the default primary button; `Switch Client` is disabled when `status != Ready`.
- **TFS-RUST maps never get Force Load**: when the item list of the map is not the loaded one, `DecideMapLoadAction` switches without a question, also when a client was chosen. Unsaved maps still ask.
- **Asked once**: the client chosen for a map in a server folder gets the map name in its `serverMaps`, and every other `items.ron` client loses it (`AssignServerMap`). A copy outside a server folder is asked about each time.
- **Wrong answer**: a server map read with a standard client is recognised by its items (`LooksLikeClientIds`), and `EditorPersistence::loadMap` asks before it opens. "Cancel" throws `MapLoadCancelled`.
- **Start screen**: an automatic match is not a choice. For a possible copy of a server map it passes no client, so that `LoadMap` asks.
- **Save identity after Force Load**: Forced-load maps save with the active loaded client's `g_item_definitions` versions without extra prompts.
