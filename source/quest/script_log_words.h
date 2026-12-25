//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_SCRIPT_LOG_WORDS_H_
#define RME_QUEST_SCRIPT_LOG_WORDS_H_

#include "quest/quest_words.h"

#include <cstddef>
#include <string>

// Says in words what a quest log is that a script makes. All texts are UTF-8.
namespace rme::quest {

	/// "Quest log: The Hunt"
	[[nodiscard]] std::string ScriptLogTitle(const ScriptLog& log);
	/// In lower case, what a search looks at: the names of the log and its missions, and their numbers.
	[[nodiscard]] std::string SearchText(const ScriptLog& log);
	/// `log` is an index into ScriptLogSet::logs.
	[[nodiscard]] StepText DescribeScriptLog(const QuestBook& book, size_t log);

} // namespace rme::quest

#endif // RME_QUEST_SCRIPT_LOG_WORDS_H_
