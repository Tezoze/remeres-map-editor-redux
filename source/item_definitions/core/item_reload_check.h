#ifndef RME_ITEM_RELOAD_CHECK_H_
#define RME_ITEM_RELOAD_CHECK_H_

#include "item_definitions/core/item_definition_rows.h"

#include <optional>
#include <span>
#include <string>

class ItemDefinitionStore;

/// What "Reload Data Files" does: the client that is loaded, and the one it becomes.
struct ItemReload {
	bool same_client = false;
	bool maps_open = false;
	bool loaded_from_ron = false;
	bool reloaded_from_ron = false;
};

/// Copying and saving a tile ask the item list what an item is, so tiles nobody touched would change when an item gets
/// another group, type, stack rule or container size, or disappears. Returns the message with these ids, or nothing.
[[nodiscard]] std::optional<std::string>
WhyReloadNeedsClosedMaps(const ItemDefinitionStore& loaded, std::span<const ResolvedItemDefinitionRow> reloaded);

/// The message when loading the client again would change the items of open maps, or nothing.
[[nodiscard]] std::optional<std::string>
WhyReloadIsRefused(const ItemReload& reload, const ItemDefinitionStore& loaded, std::span<const ResolvedItemDefinitionRow> reloaded);

#endif
