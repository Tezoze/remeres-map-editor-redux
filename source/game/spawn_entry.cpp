//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "game/spawn_entry.h"

#include <algorithm>
#include <format>

const SpawnEntry* FirstCreature(std::span<const SpawnEntry> entries) {
	const auto it = std::ranges::find_if(entries, [](const SpawnEntry& entry) { return entry.kind != SpawnEntry::Kind::Raw; });
	return it == entries.end() ? nullptr : &*it;
}

std::string SpawnLabel(std::span<const SpawnEntry> entries) {
	std::string label;
	for (auto entry = entries.begin(); entry != entries.end(); ++entry) {
		const auto is_same = [&entry](const SpawnEntry& other) { return other.kind == entry->kind && other.name == entry->name; };
		if (entry->kind == SpawnEntry::Kind::Raw || std::any_of(entries.begin(), entry, is_same)) {
			continue;
		}
		if (!label.empty()) {
			label += ", ";
		}
		label += entry->name;
		if (const auto count = std::count_if(entry, entries.end(), is_same); count > 1) {
			label += std::format(" x{}", count);
		}
	}
	return label;
}
