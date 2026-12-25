//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_QUEST_FILE_WRITER_H_
#define RME_QUEST_QUEST_FILE_WRITER_H_

#include "quest/quest_file.h"

#include <compare>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

// Turns a quest into the text of its file, in one fixed layout. See docs/editor/quest-files.md.
namespace rme::quest {

	/// A part of a quest that can be edited by itself.
	struct QuestNode {
		enum class Kind : uint8_t { Quest, Numbers, Step, Answer, Log, Mission };
		Kind kind = Kind::Quest;
		/// Of the step or the mission.
		uint32_t index = 0;
		uint32_t answer = 0;
		auto operator<=>(const QuestNode&) const = default;
	};

	struct WrittenQuest {
		std::string text;
		/// The line where each part begins, in the order of the file.
		std::vector<std::pair<uint32_t, QuestNode>> begins;
		/// So too for the fields. One in "otherwise" is called "otherwise.teleport".
		std::vector<std::pair<uint32_t, std::string>> fields;
	};

	enum class QuestLayout : uint8_t {
		/// As it is saved.
		File,
		/// No line holds two fields of the form, so the line of a mistake tells its field.
		OneFieldPerLine,
	};

	/// A number that the quest does not name is left out, so reading the text reports it.
	[[nodiscard]] WrittenQuest WriteQuestFile(const QuestFile& quest, QuestLayout layout = QuestLayout::File);
	/// The part that a line belongs to.
	[[nodiscard]] QuestNode NodeAt(const WrittenQuest& written, uint32_t line);
	/// The name of the field of that part. Empty when the line is before its first one.
	[[nodiscard]] std::string FieldAt(const WrittenQuest& written, uint32_t line);

} // namespace rme::quest

#endif // RME_QUEST_QUEST_FILE_WRITER_H_
