#include "item_definitions/core/item_reload_check.h"

#include "item_definitions/core/item_definition_store.h"

#include <algorithm>
#include <format>
#include <unordered_map>
#include <vector>

namespace {
	constexpr size_t MAX_IDS_IN_MESSAGE = 20;

	bool isSameKind(const ItemDefinitionView& loaded, const ResolvedItemDefinitionRow& row) {
		return loaded.group() == row.group && loaded.type() == row.type
			&& loaded.hasFlag(ItemFlag::Stackable) == ((row.flags & flagMask(ItemFlag::Stackable)) != 0)
			&& loaded.attribute(ItemAttributeKey::Volume) == row.volume;
	}
} // namespace

std::optional<std::string>
WhyReloadNeedsClosedMaps(const ItemDefinitionStore& loaded, std::span<const ResolvedItemDefinitionRow> reloaded) {
	std::unordered_map<ServerItemId, const ResolvedItemDefinitionRow*> rows;
	rows.reserve(reloaded.size());
	for (const ResolvedItemDefinitionRow& row : reloaded) {
		rows.emplace(row.server_id, &row);
	}

	std::vector<ServerItemId> changed;
	for (const ServerItemId id : loaded.allIds()) {
		const ItemDefinitionView item = loaded.get(id);
		// An item without a picture is a meta item of the brush files, not of the item list.
		if (item.clientId() == 0) {
			continue;
		}
		const auto row = rows.find(id);
		if (row == rows.end() || !isSameKind(item, *row->second)) {
			changed.push_back(id);
		}
	}
	if (changed.empty()) {
		return std::nullopt;
	}

	std::ranges::sort(changed);
	std::string ids;
	for (const ServerItemId id : std::span(changed).first(std::min(changed.size(), MAX_IDS_IN_MESSAGE))) {
		ids += std::format("{}{}", ids.empty() ? "" : ", ", id);
	}
	if (changed.size() > MAX_IDS_IN_MESSAGE) {
		ids += std::format(" and {} more", changed.size() - MAX_IDS_IN_MESSAGE);
	}
	return std::format("Close the maps first. These items are gone or are now of another kind: {}.", ids);
}

std::optional<std::string>
WhyReloadIsRefused(const ItemReload& reload, const ItemDefinitionStore& loaded, std::span<const ResolvedItemDefinitionRow> reloaded) {
	if (!reload.same_client || !reload.maps_open) {
		return std::nullopt;
	}
	if (reload.loaded_from_ron != reload.reloaded_from_ron) {
		return "The client was changed to or from items.ron. The items of the open maps would become others. Close the maps first.";
	}
	return reload.loaded_from_ron ? WhyReloadNeedsClosedMaps(loaded, reloaded) : std::nullopt;
}
