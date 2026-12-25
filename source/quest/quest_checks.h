//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_QUEST_CHECKS_H_
#define RME_QUEST_QUEST_CHECKS_H_

#include "quest/quest_words.h"

#include <cstdint>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <vector>

// Finds mistakes in quests: numbers nobody sets, chests without an entry, steps without a way.
// What depends on something that cannot be read is no mistake but "cannot tell".
namespace rme::quest {

	struct Finding {
		/// In the order of the list.
		enum class Kind : uint8_t {
			/// Something sets the number, but never to such a value.
			NeverTrue,
			NeverSet,
			ChestWithoutEntry,
			EntryWithoutChest,
			/// Something in a quest file looks wrong, or its quest cannot be shown.
			QuestFile,
			/// Nothing looks wrong, but something was not read.
			NotRead,
			CannotTell,
			/// No proof: the search may not have tried the right order.
			NoWayFound,
			NobodyGives,
		};
		struct Place {
			/// Such as "Kevin", "Door" or "Chest 1014".
			std::string what;
			std::optional<StepSource> source;
			std::optional<Position> at;
		};
		Kind kind = Kind::NeverTrue;
		/// Of NeverTrue, NeverSet and CannotTell. Without it, CannotTell is about chests.
		std::optional<NumberTest> test;
		/// The values the number gets, with the one it has from the start.
		std::set<int64_t> known;
		/// Of QuestFile and NotRead.
		std::string text;
		/// Of NobodyGives.
		std::vector<uint32_t> items;
		/// Of NoWayFound: the search stopped.
		bool stopped = false;
		/// A number of the quest it belongs to.
		std::optional<uint32_t> quest;
		std::vector<Place> places;
	};

	/// Everything that needs no walk. Can run in the background.
	[[nodiscard]] std::vector<Finding> CheckBook(const QuestBook& book);
	/// What the walks of one quest add.
	[[nodiscard]] std::optional<Finding> CheckWalks(const QuestBook& book, const Quest& quest, const QuestWalks& walks);
	[[nodiscard]] std::string FindingText(const Finding& finding, const ItemName& item_name);

	struct FindingLine {
		std::string text;
		/// "npc/scripts/kevin.lua:625", or the position on the map.
		std::string where;
		std::optional<StepSource> source;
		std::optional<Position> at;
		std::optional<uint32_t> quest;
	};
	struct FindingGroup {
		enum class Kind : uint8_t { Mistakes, CannotTell, CannotBeRead, Hints };
		Kind kind = Kind::Mistakes;
		std::string title;
		std::vector<FindingLine> lines;
	};
	/// What the window lists: a line for each place of a finding, and one for a hint. Files with a mistake stand first in
	/// their group. Groups without lines are left out.
	[[nodiscard]] std::vector<FindingGroup>
	GroupFindings(std::span<const Finding> findings, std::span<const ReadingGap> gaps, const ItemName& item_name);
	/// The lines that belong to the quest with these numbers. Groups without lines are left out.
	[[nodiscard]] std::vector<FindingGroup> FindingsOf(std::span<const FindingGroup> groups, std::span<const uint32_t> numbers);
	/// The button that opens the list. It counts what somebody should repair.
	[[nodiscard]] std::string FindingsLabel(std::span<const FindingGroup> groups, bool all_checked);

} // namespace rme::quest

#endif // RME_QUEST_QUEST_CHECKS_H_
