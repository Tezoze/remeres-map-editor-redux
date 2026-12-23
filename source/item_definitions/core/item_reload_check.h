#ifndef RME_ITEM_RELOAD_CHECK_H_
#define RME_ITEM_RELOAD_CHECK_H_

#include "item_definitions/core/item_definition_rows.h"

#include <optional>
#include <span>
#include <string>

class ItemDefinitionStore;

/// Copying and saving a tile ask the item list what an item is, so tiles nobody touched would change when an item gets
/// another group, type, stack rule or container size, or disappears. Returns the message with these ids, or nothing.
[[nodiscard]] std::optional<std::string>
WhyReloadNeedsClosedMaps(const ItemDefinitionStore& loaded, std::span<const ResolvedItemDefinitionRow> reloaded);

#endif
