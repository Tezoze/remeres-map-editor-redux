//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_QUEST_VALUES_H_
#define RME_QUEST_QUEST_VALUES_H_

#include "quest/quest_graph.h"

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <vector>

// Which values a quest number can ever have, whatever a player does, and which steps that rules out.
namespace rme::quest {

	/// A quest value that was never set. Doors count like NPCs, and chests like scripts.
	inline constexpr int64_t NOT_SET_FOR_NPCS = 0;
	inline constexpr int64_t NOT_SET_FOR_SCRIPTS = -1;

	enum class Possible : uint8_t { Yes, No, CannotTell };

	class QuestValues {
	public:
		explicit QuestValues(const QuestBook& book);
		/// Only by these steps and by code that cannot be read.
		QuestValues(const QuestBook& book, std::span<const uint32_t> steps);

		/// Adds what a step sets.
		void add(const QuestBook& book, uint32_t step);

		/// `not_set` is one of the two above.
		[[nodiscard]] Possible canHold(const NumberTest& test, int64_t not_set) const;
		/// By a step or by code that cannot be read.
		[[nodiscard]] bool isSet(uint32_t number) const;
		/// Those that are known, `not_set` left out.
		[[nodiscard]] std::set<int64_t> known(uint32_t number) const;

	private:
		struct Values {
			std::set<int64_t> known;
			/// Something counts, so every value is possible.
			bool every = false;
			/// Something sets it to a value nobody can read.
			bool unread = false;
		};
		std::map<uint32_t, Values> numbers_;
	};

	struct Need {
		NumberTest test;
		/// What the number counts as while nothing has set it.
		int64_t not_set = NOT_SET_FOR_NPCS;
		/// Index into QuestPlaces::doors, when the test is that of a door.
		std::optional<uint32_t> door;
	};
	/// What a step asks of quest numbers: its own tests, those before it in the talk, and that of the door in front of it.
	[[nodiscard]] std::vector<Need> NeedsOf(const QuestBook& book, const Step& step);

	/// Steps of the quest that no player can do, because a number of this quest never gets the value they need.
	[[nodiscard]] std::set<uint32_t> StepsOutOfReach(const QuestBook& book, const Quest& quest);

} // namespace rme::quest

#endif // RME_QUEST_QUEST_VALUES_H_
