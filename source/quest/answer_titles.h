//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_ANSWER_TITLES_H_
#define RME_QUEST_ANSWER_TITLES_H_

#include "quest/quest_file.h"
#include "quest/worn_items.h"

#include <cstdint>
#include <string>

namespace rme::quest {

	/// The words of an answer and the question it belongs to. When others of its step look the same, also what it asks for and
	/// they do not: `yes [takes garlic bread] (after "say aaah")`. It says nothing about which of them the server takes.
	/// Answers that ask for the same keep the same title. `quest` must be without lines, as a draft is.
	[[nodiscard]] std::string AnswerTitle(const QuestFile& quest, uint32_t step, uint32_t answer, const ServerItems& items);

} // namespace rme::quest

#endif // RME_QUEST_ANSWER_TITLES_H_
