//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_QUEST_FILE_SET_H_
#define RME_QUEST_QUEST_FILE_SET_H_

#include "quest/npc_dialogue.h"
#include "quest/quest_file.h"

#include <cstdint>
#include <stop_token>
#include <string>
#include <vector>

// All quest files of a version, compared with the NPCs and with each other. The rules are those of the server's
// quest_files/check.rs. What needs its items stays with its --check-data.
namespace rme::quest {

	/// The quest runs, but this looks wrong.
	struct QuestFileNote {
		uint32_t file = 0;
		uint32_t line = 0;
		/// The name of the step, or empty.
		std::string step;
		std::string text;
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

	[[nodiscard]] QuestFileSet ReadQuestFiles(const ServerFiles& files, const ReadFile& read, const NpcSet& npcs, std::stop_token stop);

} // namespace rme::quest

#endif // RME_QUEST_QUEST_FILE_SET_H_
