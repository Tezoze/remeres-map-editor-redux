//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_QUEST_FILE_SET_H_
#define RME_QUEST_QUEST_FILE_SET_H_

#include "quest/npc_dialogue.h"
#include "quest/quest_file.h"
#include "quest/server_lists.h"

#include <cstdint>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

// All quest files of a version, compared with the NPCs and with each other. The rules are those of the server's
// quest_files/check.rs. Of its rules for items only those for `wears` are here, the others stay with its --check-data.
namespace rme::quest {

	/// The quest runs, but this looks wrong.
	struct QuestFileNote {
		uint32_t file = 0;
		uint32_t line = 0;
		/// The name of the step, or empty.
		std::string step;
		std::string text;
		/// As ReadError::field.
		std::string field;
		/// Nothing looks wrong, but something could not be read.
		bool unread = false;
	};

	struct QuestFileSet {
		std::vector<ServerFile> files;
		/// Those that run, in the order of their files.
		std::vector<QuestFile> quests;
		/// Of those that are left out.
		std::vector<FileProblem> problems;
		std::vector<QuestFileNote> notes;
	};

	/// The script of a step as ServerFile::relative writes it.
	[[nodiscard]] std::string ScriptPath(const ScriptStep& script);

	/// The end of each message in QuestFileSet::problems.
	inline constexpr std::string_view LEFT_OUT = ". This quest is left out.";

	/// Every NPC with its first own rule only, without the talks of quest files. That is all ReadQuestFiles looks at, so a
	/// quest can be compared with the NPCs of a finished book.
	[[nodiscard]] NpcSet FirstRules(const NpcSet& npcs);

	[[nodiscard]] QuestFileSet
	ReadQuestFiles(const ServerFiles& files, const ReadFile& read, const NpcSet& npcs, const ServerLists& lists, std::stop_token stop);

} // namespace rme::quest

#endif // RME_QUEST_QUEST_FILE_SET_H_
