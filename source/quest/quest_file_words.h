//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_QUEST_FILE_WORDS_H_
#define RME_QUEST_QUEST_FILE_WORDS_H_

#include "quest/quest_words.h"

#include <cstdint>
#include <string>
#include <vector>

// Says in words what only a quest file knows about a step. All texts are UTF-8.
namespace rme::quest {

	/// Each part is empty when there is nothing to say.
	struct FileStepText {
		/// "talk to Kevin" or "use rake on thread tree at 100, 101, 7".
		std::string where;
		/// What Step has no place for, such as "gives 150 gold".
		std::vector<std::string> effects;
		/// "needs level 20" and "needs premium".
		std::vector<std::string> needs;
		/// What the player reads, and what happens when no step at the place fits.
		std::vector<std::string> tells;
	};
	/// Empty for a step of no quest file.
	[[nodiscard]] FileStepText DescribeFileStep(const QuestBook& book, uint32_t step, const ItemName& item_name);

} // namespace rme::quest

#endif // RME_QUEST_QUEST_FILE_WORDS_H_
