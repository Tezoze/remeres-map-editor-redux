//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////
// Remere's Map Editor is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// Remere's Map Editor is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program. If not, see <http://www.gnu.org/licenses/>.
//////////////////////////////////////////////////////////////////////

#include "editor/operations/bulk_spawn_operations.h"

#include "editor/action.h"
#include "editor/action_queue.h"
#include "editor/editor.h"
#include "editor/operations/spawn_home_edits.h"
#include "game/creature.h"
#include "game/spawn.h"
#include "map/tile.h"
#include "map/tile_operations.h"

#include <algorithm>
#include <memory>
#include <ranges>
#include <vector>

namespace EditorOperations {

	namespace {

		template <typename PredicateFn, typename MutateFn>
		std::size_t ApplySelectedTileMutation(Editor& editor, PredicateFn&& should_mutate, MutateFn&& mutate_tile) {
			if (!editor.actionQueue) {
				return 0;
			}

			auto action = editor.actionQueue->createAction(ActionIdentifier::ACTION_CHANGE_PROPERTIES);
			if (!action) {
				return 0;
			}

			std::size_t updated_count = 0;
			for (const Tile* tile : editor.selection.getTiles()) {
				if (!tile || !should_mutate(*tile)) {
					continue;
				}
				std::unique_ptr<Tile> new_tile = TileOperations::deepCopy(tile, editor.map);
				if (!new_tile) {
					continue;
				}
				mutate_tile(*new_tile);
				action->addChange(std::make_unique<Change>(std::move(new_tile)));
				++updated_count;
			}

			if (action->size() > 0) {
				editor.addAction(std::move(action));
			}
			return updated_count;
		}

		void AccumulateSelectedValue(int value, std::size_t& count, std::optional<int>& common_value, int& initial_value) noexcept
		{
			if (count == 0) {
				initial_value = value;
				common_value = value;
			} else if (common_value.has_value() && *common_value != value) {
				common_value.reset();
			}
			++count;
		}

		[[nodiscard]] bool isMonster(const SpawnEntry& entry) noexcept {
			return entry.kind == SpawnEntry::Kind::Monster;
		}

		[[nodiscard]] bool hasSelectedSpawn(const Tile& tile) noexcept {
			return tile.spawn && tile.spawn->isSelected();
		}

		[[nodiscard]] bool hasSelectedMonster(const Tile& tile) noexcept {
			return tile.creature && tile.creature->isSelected() && !tile.creature->isNpc();
		}

	} // namespace

	BulkSpawnSelectionSummary SummarizeSelectedSpawnsAndCreatures(std::span<Tile* const> tiles) noexcept
	{
		BulkSpawnSelectionSummary summary;
		for (const Tile* tile : tiles) {
			if (!tile) {
				continue;
			}
			if (hasSelectedSpawn(*tile)) {
				AccumulateSelectedValue(tile->spawn->getSize(), summary.spawn_count, summary.common_spawn_size, summary.initial_spawn_size);
				for (const SpawnEntry& entry : tile->spawn->getEntries() | std::views::filter(isMonster)) {
					AccumulateSelectedValue(
						entry.spawntime.value_or(DEFAULT_SPAWN_TIME),
						summary.monster_count,
						summary.common_monster_spawntime,
						summary.initial_monster_spawntime
					);
				}
			}
			if (hasSelectedMonster(*tile)) {
				AccumulateSelectedValue(
					tile->creature->getSpawnTime(), summary.monster_count, summary.common_monster_spawntime,
					summary.initial_monster_spawntime
				);
			}
		}
		return summary;
	}

	int ClampSpawnTimer(int value) noexcept
	{
		return std::clamp(value, kMinSpawnTimerSeconds, kMaxSpawnTimerSeconds);
	}

	std::size_t ApplyBulkSpawnSize(Editor& editor, int new_size) {
		const int clamped_size = SpawnHomeEdits::RadiusRangeFor(editor.map).clamp(new_size);
		return ApplySelectedTileMutation(
			editor,
			[clamped_size](const Tile& tile) -> bool { return hasSelectedSpawn(tile) && tile.spawn->getRadius() != clamped_size; },
			[clamped_size](Tile& tile) { tile.spawn->setSize(clamped_size); }
		);
	}

	std::size_t ApplyBulkMonsterSpawnTimer(Editor& editor, int new_timer)
	{
		const int clamped_timer = ClampSpawnTimer(new_timer);
		const auto needs_timer = [clamped_timer](const SpawnEntry& entry) { return isMonster(entry) && entry.spawntime != clamped_timer; };
		std::size_t updated_count = 0;
		ApplySelectedTileMutation(
			editor,
			[&](const Tile& tile) -> bool {
				return (hasSelectedMonster(tile) && tile.creature->getSpawnTime() != clamped_timer)
					|| (hasSelectedSpawn(tile) && std::ranges::any_of(tile.spawn->getEntries(), needs_timer));
			},
			[&](Tile& tile) {
				if (hasSelectedMonster(tile) && tile.creature->getSpawnTime() != clamped_timer) {
					tile.creature->setSpawnTime(clamped_timer);
					++updated_count;
				}
				if (hasSelectedSpawn(tile)) {
					std::vector<SpawnEntry> entries = tile.spawn->getEntries();
					for (SpawnEntry& entry : entries | std::views::filter(needs_timer)) {
						entry.spawntime = clamped_timer;
						++updated_count;
					}
					tile.spawn->setEntries(std::move(entries));
				}
			}
		);
		return updated_count;
	}

} // namespace EditorOperations
