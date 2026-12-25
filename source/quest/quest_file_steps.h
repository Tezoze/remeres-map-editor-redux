//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_QUEST_FILE_STEPS_H_
#define RME_QUEST_QUEST_FILE_STEPS_H_

#include "quest/quest_graph.h"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

// What a quest file means for the steps and quests of a book.
namespace rme::quest {

	/// The quest each number belongs to: the one that sets it, else the first with a mission for it.
	[[nodiscard]] std::map<uint32_t, uint32_t> OwnersOfNumbers(const QuestFileSet& quests);
	/// Of the mission with the most texts for the number, else that of the number itself. Empty when it is no number of the file.
	[[nodiscard]] std::string NameOfNumber(const QuestFile& quest, uint32_t number);

	/// The step for something at a place, or for a script. The door in front of a chest is not looked for.
	[[nodiscard]] Step StepAtPlace(const QuestStepRef& at, const QuestStep& step, const PlaceStep& place);
	[[nodiscard]] Step StepOfScript(const QuestStepRef& at, const QuestStep& step, const ScriptStep& script);

	/// The names of the NPCs that this script makes, each once. Empty for any other script.
	[[nodiscard]] std::vector<std::string> NpcsOfScript(const NpcSet& npcs, const ScriptStep& script);

	struct StepDestination {
		Position at;
		/// For a player for whom no step at the place fits.
		bool otherwise = false;
		bool operator==(const StepDestination&) const = default;
	};
	/// Where the step of a quest file brings the player: at most one of each kind, that of the step first.
	[[nodiscard]] std::vector<StepDestination> DestinationsOf(const QuestBook& book, uint32_t step);

	/// A script does this step and the file does not say what it sets, so nobody can walk or play it.
	[[nodiscard]] bool IsLeftToScript(const QuestFileSet& quests, const Step& step);
	/// The answers that do something. When none does, the first, so that the step is not lost.
	[[nodiscard]] std::vector<uint32_t> AnswersThatCount(const QuestTalk& talk);
	/// The item an answer before this one takes and that decides alone between the two.
	[[nodiscard]] std::optional<uint32_t> LostItem(const QuestFile& quest, const QuestAnswerRef& answer);

	/// The door of a quest file next to one of these places, unless it opens with the number of the chest itself.
	[[nodiscard]] std::optional<StepDoor> DoorOfFile(const QuestFileSet& quests, const std::vector<Position>& chest, uint32_t chest_number);

	/// Whether a quest file says already what this arm of a script sets.
	[[nodiscard]] bool IsDeclared(const QuestFileSet& quests, const std::string& script, const ScriptBranch& branch);

	/// Takes out the doors and chests of the map that belong to a quest file: their own numbers do not count any more.
	void RemoveOwned(QuestPlaces& places, const QuestFileSet& quests);

} // namespace rme::quest

#endif // RME_QUEST_QUEST_FILE_STEPS_H_
