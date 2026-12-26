//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_QUEST_MOVES_H_
#define RME_QUEST_QUEST_MOVES_H_

#include "quest/npc_answer.h"
#include "quest/quest_alike.h"
#include "quest/quest_graph.h"

#include <compare>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stop_token>
#include <string>
#include <vector>

// What a pretend player can do next in a quest.
namespace rme::quest {

	/// What is true from the start: "needs first".
	struct Given {
		std::map<uint32_t, int64_t> numbers;
		PlayerFacts facts;
		auto operator<=>(const Given&) const = default;
	};

	/// `not_set` when neither the player nor what is given has a value.
	[[nodiscard]] int64_t ValueOf(uint32_t number, const PlayState& state, const Given& given, int64_t not_set);

	/// A conversation the NPC has not ended. Only the MoveFinder that made it knows the speaker.
	struct OpenTalk {
		size_t speaker = 0;
		Session session;
		auto operator<=>(const OpenTalk&) const = default;
	};

	/// One step that changes a number or an item of the quest, or that counts always.
	struct Move {
		uint32_t step = 0;
		/// To an NPC, from the greeting on.
		std::vector<std::string> said;
		/// `said` goes on in the talk of the move before it, without a greeting.
		bool goes_on = false;
		/// The results of every chance on the way.
		std::vector<int64_t> chances;
		/// A number that was not set counts as 0 before.
		std::vector<NumberChange> numbers;
		std::vector<ItemChange> items;
		PlayState after;
		bool certain = true;
		/// Open after it.
		std::optional<OpenTalk> talk;
	};

	class MoveFinder {
	public:
		/// The book and the quest must live as long as this. After a stop, moves are missing.
		MoveFinder(const QuestBook& book, const Quest& quest, std::stop_token stop = {});
		~MoveFinder();
		MoveFinder(const MoveFinder&) = delete;
		MoveFinder& operator=(const MoveFinder&) = delete;

		/// Remembers conversations, so that asking again in another state is fast.
		/// From `talk` come only the moves that no greeting leads to.
		[[nodiscard]] std::vector<Move> find(const PlayState& state, const Given& given, const std::optional<OpenTalk>& talk = {});

		/// False: a conversation had more ways than are worth trying, so moves may be missing.
		[[nodiscard]] bool isComplete() const;
		/// No new conversation is tried any more.
		[[nodiscard]] bool isExhausted() const;

		/// Every quest number that decides whether the step is possible, or that it changes.
		[[nodiscard]] const std::set<uint32_t>& numbersOf(uint32_t step) const;
		/// What could be given first to make the step possible, the plainest first and at most 64.
		[[nodiscard]] std::vector<Given> givenFor(uint32_t step) const;
		/// False for a script that computes a value.
		[[nodiscard]] bool canBeWalked(uint32_t step) const;
		/// The same for all states that nothing in the quest can tell apart, see AlikeStates.
		[[nodiscard]] PlayState alike(PlayState state) const;
		/// An answer that only changes numbers no other step has to do with, such as that an NPC has met the player.
		[[nodiscard]] bool leavesOnlyAMark(uint32_t step) const;

	private:
		class Talks;
		/// A step at a place, as the server compares it.
		struct FilePlace {
			const PlaceStep* place = nullptr;
			Step step;
		};

		const QuestBook& book_;
		const Quest& quest_;
		std::unique_ptr<Talks> talks_;
		std::map<uint32_t, std::set<uint32_t>> numbers_;
		/// For a step of a quest file, those at the same place that come first.
		std::map<uint32_t, std::vector<FilePlace>> before_;
		AlikeStates alike_;

		[[nodiscard]] std::vector<FilePlace> placesBefore(const QuestStepRef& at) const;
		[[nodiscard]] bool fits(const PlaceStep& place, const Step& step, const PlayState& state, const Given& given) const;
		[[nodiscard]] bool hasItem(uint32_t item, int64_t count, const PlayState& state) const;
		/// What the step does, whether it is possible or not.
		[[nodiscard]] Move moveOf(uint32_t step, const PlayState& state, const Given& given, int64_t not_set) const;
		void useFile(uint32_t step, const PlayState& state, const Given& given, std::vector<Move>& moves) const;
		void useBranch(uint32_t step, const PlayState& state, const Given& given, std::vector<Move>& moves) const;
		void openChest(uint32_t step, const PlayState& state, const Given& given, std::vector<Move>& moves) const;
	};

} // namespace rme::quest

#endif // RME_QUEST_QUEST_MOVES_H_
