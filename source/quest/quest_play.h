//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_QUEST_PLAY_H_
#define RME_QUEST_QUEST_PLAY_H_

#include "quest/quest_walk.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <vector>

// Plays a quest step by step, by the same rules as the walks.
namespace rme::quest {

	/// What a step still lacks.
	struct Missing {
		struct Number {
			NumberTest test;
			/// NOT_SET_FOR_SCRIPTS when a script asks for it and nothing has set it.
			int64_t now = 0;
			bool operator==(const Number&) const = default;
		};
		std::vector<Number> numbers;
		std::vector<ChestItem> items;
		/// Items the player must not have.
		std::vector<uint32_t> too_many;
		/// What the closed door in front of it asks for.
		std::vector<Number> door;
		/// That door asks for more than numbers, or in several ways.
		bool door_asks_more = false;
		/// A part of it can only be seen in the script.
		bool script = false;

		[[nodiscard]] bool empty() const;
	};

	/// The book and the quest must live as long as this.
	class QuestPlay {
	public:
		QuestPlay(const QuestBook& book, const Quest& quest, Given given);

		/// One for each step and result, those that begin with a greeting first.
		[[nodiscard]] const std::vector<Move>& possible() const;
		/// False: a talk had too many ways, so a step may be missing.
		[[nodiscard]] bool isComplete() const;
		/// `index` into possible().
		void make(size_t index);
		/// False when nothing was done.
		bool undo();
		void restart();

		[[nodiscard]] const PlayState& state() const;
		[[nodiscard]] const Given& given() const;
		[[nodiscard]] size_t movesMade() const;
		[[nodiscard]] uint32_t timesDone(uint32_t step) const;
		[[nodiscard]] Missing missingFor(uint32_t step) const;

	private:
		/// Where the player was before a move.
		struct Before {
			PlayState state;
			std::optional<OpenTalk> talk;
			uint32_t step = 0;
		};

		const QuestBook& book_;
		const Quest& quest_;
		Given given_;
		std::unique_ptr<MoveFinder> finder_;
		PlayState state_;
		/// The one the last move left open.
		std::optional<OpenTalk> talk_;
		std::vector<Before> made_;
		std::map<uint32_t, uint32_t> times_;
		std::vector<Move> possible_;

		void findPossible();
	};

	/// What can be true from the start: nothing given first, then what the walks needed first.
	[[nodiscard]] std::vector<Given> StartsOf(const QuestWalks& walks);

} // namespace rme::quest

#endif // RME_QUEST_QUEST_PLAY_H_
