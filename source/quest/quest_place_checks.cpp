//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/quest_place_checks.h"

#include <algorithm>
#include <format>
#include <optional>
#include <string>
#include <utility>
#include <variant>

namespace rme::quest {

	namespace {

		bool canStand(const TileThings& tile) {
			return tile.ground && !tile.blocked;
		}

		/// On the thing or beside it.
		bool canBeUsed(const LookAt& look, const Position& at) {
			for (int dy = -1; dy <= 1; ++dy) {
				for (int dx = -1; dx <= 1; ++dx) {
					if (canStand(look(at + Position(dx, dy, 0)))) {
						return true;
					}
				}
			}
			return false;
		}

		/// Collects what is wrong with the places of one quest file.
		class PlaceCheck {
		public:
			PlaceCheck(const QuestBook& book, uint32_t quest, const LookAt& look, const ItemName& item_name, std::vector<Finding>& found) :
				book_(book), quest_(quest), look_(look), item_name_(item_name), found_(found) {
				const auto listed = std::ranges::find(book.quests, std::optional(quest), &Quest::file);
				if (listed != book.quests.end()) {
					number_ = listed->numbers.front();
				}
			}

			void check(const QuestStep& step) {
				name_ = &step.name;
				line_ = step.line;
				no_ground_.clear();
				if (const auto* place = std::get_if<PlaceStep>(&step.what)) {
					checkPlace(*place);
					checkTargets(place->does);
					if (place->otherwise && place->otherwise->teleport) {
						checkGround(*place->otherwise->teleport);
					}
				} else if (const auto* talk = std::get_if<QuestTalk>(&step.what)) {
					for (const QuestAnswer& answer : talk->answers) {
						line_ = answer.line;
						checkTargets(answer.does);
					}
				}
			}

		private:
			const QuestBook& book_;
			uint32_t quest_;
			const LookAt& look_;
			const ItemName& item_name_;
			std::vector<Finding>& found_;
			/// Of the quest in the list, if it is there.
			std::optional<uint32_t> number_;

			const std::string* name_ = nullptr;
			uint32_t line_ = 0;
			/// Places of this step that have been named.
			std::vector<Position> no_ground_;

			void add(const Position& at, std::string text) {
				Finding finding;
				finding.kind = Finding::Kind::QuestFile;
				finding.text = std::move(text);
				finding.quest = number_;
				finding.places.push_back({.what = *name_, .source = SourceInQuestFile(book_, quest_, line_), .at = at});
				found_.push_back(std::move(finding));
			}

			void checkPlace(const PlaceStep& place) {
				const Position& at = place.at;
				const TileThings tile = look_(at);
				if (place.kind == PlaceStep::Kind::Walk) {
					checkGround(at);
					if (tile.ground && tile.blocked) {
						add(at, std::format("nobody can stand at {} on this map", PositionText(at)));
					}
				} else if (!std::ranges::contains(tile.items, place.item)) {
					add(at, std::format("there is no {} at {} on this map", item_name_(place.item), PositionText(at)));
				} else if (!canBeUsed(look_, at)) {
					add(at, std::format("nobody can stand at {} or next to it on this map", PositionText(at)));
				}
			}

			/// Where things and players are put.
			void checkTargets(const QuestDoes& does) {
				for (const QuestDrop& drop : does.drops) {
					checkGround(drop.at);
				}
				if (does.teleport) {
					checkGround(*does.teleport);
				}
			}

			void checkGround(const Position& at) {
				if (!look_(at).ground && !std::ranges::contains(no_ground_, at)) {
					no_ground_.push_back(at);
					add(at, std::format("there is no ground at {} on this map", PositionText(at)));
				}
			}
		};

	} // namespace

	std::vector<Finding> CheckPlaces(const QuestBook& book, const LookAt& look, const ItemName& item_name) {
		std::vector<Finding> found;
		const std::vector<QuestFile>& quests = book.quest_files.quests;
		for (uint32_t quest = 0; quest < quests.size(); ++quest) {
			PlaceCheck check(book, quest, look, item_name, found);
			for (const QuestStep& step : quests[quest].steps) {
				check.check(step);
			}
		}
		return found;
	}

} // namespace rme::quest
