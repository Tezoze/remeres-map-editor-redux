//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_NPC_ANSWER_H_
#define RME_QUEST_NPC_ANSWER_H_

#include "quest/npc_dialogue.h"

#include <array>
#include <compare>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

// Which answer an NPC picks and what it does. The rules are those of the server (npc/words.rs, match_rule.rs, react.rs).
namespace rme::quest {

	/// Where a word begins in a spoken line. A "$" at the end of the pattern asks for the whole word.
	[[nodiscard]] std::optional<size_t> FindWord(std::string_view pattern, std::string_view text);
	/// Where the nth number of a line begins, counted from 1.
	[[nodiscard]] std::optional<size_t> FindNumber(int nth, std::string_view text);

	/// What an NPC remembers during one conversation.
	struct Session {
		int64_t topic = 0;
		int64_t price = 0;
		int64_t amount = 0;
		int64_t type = 0;
		int64_t data = 0;
		auto operator<=>(const Session&) const = default;
	};

	/// The quest numbers and quest items a player has.
	struct PlayState {
		std::map<uint32_t, int64_t> numbers;
		std::map<uint32_t, int64_t> items;
		auto operator<=>(const PlayState&) const = default;
	};

	enum class Vocation : uint8_t { None, Knight, Paladin, Sorcerer, Druid };

	/// Healthy, on an ordinary world (not pvp-enforced, not non-pvp), without a fight behind them, and knows no spell yet.
	struct PlayerFacts {
		bool premium = true;
		bool promoted = true;
		bool male = true;
		Vocation vocation = Vocation::Knight;
		int64_t level = 200;
		int64_t magic_level = 100;
		auto operator<=>(const PlayerFacts&) const = default;
	};

	/// Questions only the caller can answer. It returns one value and remembers that it was asked.
	struct Unknowns {
		std::function<int64_t(int64_t low, int64_t high)> chance;
		/// A quest number that is not in PlayState.
		std::function<int64_t(uint32_t number)> outside_number;
	};

	struct TalkWorld {
		const PlayState& state;
		/// These are counted in the state. Of every other item the player has as many as needed.
		const std::set<uint32_t>& quest_items;
		const PlayerFacts& facts;
		const Unknowns& unknowns;
	};

	enum class Situation : uint8_t { Address, Default };

	struct Answer {
		size_t rule = 0;
		std::array<int64_t, 2> captures{-1, -1};
		/// False when something unreadable may have changed the choice, or belongs to the chosen rule.
		bool certain = true;
	};
	[[nodiscard]] std::optional<Answer>
	ChooseAnswer(const NpcScript& npc, Situation situation, std::string_view text, const Session& session, const TalkWorld& world);

	struct NumberChange {
		uint32_t number = 0;
		int64_t before = 0;
		int64_t after = 0;
	};

	struct ItemChange {
		uint32_t item = 0;
		/// Negative: taken.
		int64_t count = 0;
	};

	struct AnswerEffect {
		Session session;
		PlayState state;
		std::vector<NumberChange> numbers;
		std::vector<ItemChange> items;
		std::vector<std::string> said;
		/// The NPC turns away.
		bool ended = false;
	};
	[[nodiscard]] AnswerEffect RunAnswer(const NpcScript& npc, const Answer& answer, const Session& session, const TalkWorld& world);

	/// The actions of a rule in the order they run, those it repeats from the rule before it included.
	[[nodiscard]] std::vector<const NpcAction*> EffectiveActions(const NpcScript& npc, size_t rule);

} // namespace rme::quest

#endif // RME_QUEST_NPC_ANSWER_H_
