//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_QUEST_WORDS_H_
#define RME_QUEST_QUEST_WORDS_H_

#include "quest/quest_play.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <span>
#include <string>
#include <vector>

// Says in words what quests and their steps are. All texts are UTF-8.
namespace rme::quest {

	struct PlayedLog;

	using ItemName = std::function<std::string(uint32_t item)>;

	/// The name the user gave, else "Number 47" or "Numbers 227 to 251".
	[[nodiscard]] std::string QuestTitle(const Quest& quest);
	[[nodiscard]] std::string RowTitle(const QuestRow& row);

	/// "Kevin", "Chest", "Use crowbar on mailbox" or "Step on a tile".
	[[nodiscard]] std::string StepTitle(const QuestBook& book, uint32_t step, const ItemName& item_name);
	/// In lower case, what a search for a quest looks at: its name and numbers, and the titles of its rows and steps.
	[[nodiscard]] std::string SearchText(const QuestBook& book, const Quest& quest, const ItemName& item_name);
	/// "say: hi, mission, yes", "go on: yes" in a talk that is still open, or empty.
	[[nodiscard]] std::string SaidText(const Move& move);
	/// What moves of one step change together, such as "234: 0 → 20, gives present".
	[[nodiscard]] std::string EffectText(std::span<const WalkedMove* const> moves, const ItemName& item_name);
	/// What one move changes.
	[[nodiscard]] std::string ResultText(const Move& move, const ItemName& item_name);
	/// What the step does by itself, such as "sets 227 to 5" and "gives present".
	[[nodiscard]] std::vector<std::string> StepEffects(const QuestBook& book, uint32_t step, const ItemName& item_name);
	/// "needs first: 278 = 2, from Umar", or empty when nothing is given.
	[[nodiscard]] std::string GivenText(const QuestBook& book, const Given& given, const ItemName& item_name);

	/// "232 = 6"
	[[nodiscard]] std::string TestText(const NumberTest& test);

	/// "needs 232 = 6, now 1; needs present". When nothing is missing: why the step may not be possible all the same.
	[[nodiscard]] std::string MissingText(const Missing& missing, const ItemName& item_name);
	/// "3 steps done, 2 possible".
	[[nodiscard]] std::string PlayStatus(const QuestPlay& play);
	/// The results of moves of one step, to choose from. Where two look the same, what is said tells them apart.
	[[nodiscard]] std::vector<std::string> ResultChoices(std::span<const Move* const> moves, const ItemName& item_name);
	/// The quest numbers a player has. What is given stays until something changes it.
	[[nodiscard]] std::map<uint32_t, int64_t> NumbersNow(const PlayState& state, const Given& given);
	/// What a player has: "227 = 3", "has present".
	[[nodiscard]] std::vector<std::string> StateLines(const PlayState& state, const Given& given, const ItemName& item_name);

	/// "Quest log: The cure (completed)", then "The cactus: You brought it." for each mission that is shown.
	[[nodiscard]] std::vector<std::string> LogLines(const PlayedLog& log);

	/// A script sets a number to a value it computes, so no walk can include the step.
	[[nodiscard]] bool IsComputed(const Step& step);

	struct StepSource {
		std::filesystem::path path;
		/// As in the data folder, such as "versions/860/npc/scripts/kroox.lua".
		std::string name;
		uint32_t line = 0;
	};
	/// `files` is the list the place belongs to.
	[[nodiscard]] StepSource SourceIn(std::span<const ServerFile> files, const SourceRef& where);
	/// `quest` is an index into QuestFileSet::quests.
	[[nodiscard]] StepSource SourceInQuestFile(const QuestBook& book, uint32_t quest, uint32_t line);
	[[nodiscard]] StepSource SourceOf(const QuestBook& book, uint32_t step);

	/// Something the reader could not read, and why.
	struct ReadingGap {
		StepSource source;
		std::string text;
		/// A quest value is part of it, or may be.
		bool hides_quest = false;
		/// Somebody should repair the file.
		bool is_mistake = false;
	};
	/// Files that are missing as a whole first, then what hides a quest value, then the rest.
	[[nodiscard]] std::vector<ReadingGap> ReadingGaps(const QuestBook& book);

	struct StepText {
		std::string title;
		std::vector<std::string> lines;
		StepSource source;
		/// Every NPC that uses the file, when several do.
		std::vector<std::string> shared_with;
	};
	/// `quest` and `walks` are empty for a single chest.
	[[nodiscard]] StepText
	DescribeStep(const QuestBook& book, const Quest& quest, const QuestWalks& walks, uint32_t step, const ItemName& item_name);

} // namespace rme::quest

#endif // RME_QUEST_QUEST_WORDS_H_
