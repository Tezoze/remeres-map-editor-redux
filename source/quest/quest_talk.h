//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_QUEST_TALK_H_
#define RME_QUEST_QUEST_TALK_H_

#include "quest/npc_dialogue.h"
#include "quest/quest_file_set.h"
#include "quest/quest_scripts.h"

#include <cstdint>
#include <vector>

// Puts the answers of quest files before the rules of an NPC. The rules are those of the server's quest_files/talk.rs.
namespace rme::quest {

	/// Topics from here on are questions of quest files.
	inline constexpr int64_t FIRST_QUESTION = 1'000'000;

	/// Counts stop here, so that adding them up while playing stays far from any limit. The server allows much less.
	inline constexpr int64_t MOST_OF_ONE_ITEM = 1'000'000'000;

	/// Every item with what is inside it, each kind once.
	[[nodiscard]] std::vector<ChestItem> AllItems(const std::vector<QuestItem>& items);
	/// What a player must have and keeps. Something worn counts as one, unless `has` asks for it already.
	[[nodiscard]] std::vector<ChestItem> KeptItems(const QuestAsks& asks);
	/// One or two tests for each. "At least 0" says nothing and is left out.
	[[nodiscard]] std::vector<NumberTest> TestsOf(const std::vector<QuestNeed>& needs);

	/// Each answer asks for the usual situation and ends in `select`, so the first one that fits wins, and the NPC's own
	/// rules choose as before when none does. The quest files are added to `npcs.files`. Only once for a set.
	void JoinTalks(NpcSet& npcs, const QuestFileSet& quests);

} // namespace rme::quest

#endif // RME_QUEST_QUEST_TALK_H_
