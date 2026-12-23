//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_EDITOR_PERSISTENCE_MAP_IMPORT_DECISION_H_
#define RME_EDITOR_PERSISTENCE_MAP_IMPORT_DECISION_H_

#include "item_definitions/core/item_definition_types.h"
#include "map/map_version_id.h"

#include <cstdint>
#include <optional>

enum class MapImportDecision : uint8_t {
	Import,
	Ask,
	RefuseServerMap, // a map of a TFS-RUST server into a map of another server
	RefuseOtherItems,
};

struct MapImportInput {
	MapDialect target = MapDialect::Standard;
	/// The item list of the file. Nothing when it lies outside a server folder.
	std::optional<ItemCatalogSource> file_catalog;
	/// The client the file needs is known, not only guessed to be the loaded one.
	bool client_known = false;
	bool has_server_header = false;
	ItemCatalogSource loaded_catalog;
};

/// Imported tiles keep their item ids, so both maps must mean the same items by them.
[[nodiscard]] inline MapImportDecision DecideMapImport(const MapImportInput& input) {
	if (input.target == MapDialect::Standard) {
		return input.file_catalog ? MapImportDecision::RefuseServerMap : MapImportDecision::Import;
	}
	if (input.file_catalog ? *input.file_catalog != input.loaded_catalog : !input.has_server_header) {
		return MapImportDecision::RefuseOtherItems;
	}
	return input.file_catalog && input.client_known ? MapImportDecision::Import : MapImportDecision::Ask;
}

#endif // RME_EDITOR_PERSISTENCE_MAP_IMPORT_DECISION_H_
