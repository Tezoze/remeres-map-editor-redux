//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_QUEST_DRAFT_CHECKS_H_
#define RME_QUEST_QUEST_DRAFT_CHECKS_H_

#include "quest/quest_file_writer.h"
#include "quest/quest_form.h"
#include "quest/quest_graph.h"
#include "quest/worn_items.h"

#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// What a quest that is being edited must fit to, and what is wrong with it.
namespace rme::quest {

	/// All that is needed to check a draft, without the book it comes from.
	struct DraftSource {
		std::filesystem::path root;
		ServerFiles files;
		/// Those in the folders of every version, also when they do not count for this one.
		std::vector<ServerFile> all_quests;
		/// The same for quest logs made by scripts.
		std::vector<ServerFile> all_script_logs;
		/// With their first own rule only.
		NpcSet npcs;
		/// Those of the book. Reading them again for every check would be too slow.
		ServerItems items;
		/// Quest numbers that something in the book has to do with.
		std::set<uint32_t> used_numbers;
		/// ServerFile::relative of the quest files that are left out already.
		std::set<std::string> left_out;
		ReadFile read;
	};
	[[nodiscard]] DraftSource MakeDraftSource(const std::filesystem::path& root, ServerFiles files, const QuestBook& book, ReadFile read);

	struct DraftMessage {
		std::string text;
		QuestNode at;
		/// The server would leave out this quest or another one.
		bool stops = false;
		/// `text` names something that is not filled in yet.
		bool unfilled = false;
		/// Of what stops saving, when it is one field of the form.
		std::optional<FieldId> field = std::nullopt;
		bool operator==(const DraftMessage&) const = default;
	};
	/// "Missing: ...", "Mistake: ..." or "Note: ...".
	[[nodiscard]] std::string LineOf(const DraftMessage& message);
	/// How much there is to do before the quest can be saved. Empty when it can be.
	[[nodiscard]] std::string SaveHint(std::span<const DraftMessage> messages);
	/// The same checks as for the files, on what would be written.
	[[nodiscard]] std::vector<DraftMessage> CheckDraft(const DraftSource& source, const ServerFile& file, const QuestFile& quest);
	/// Call it when `quest` is in the file: another quest may count again now, and must not fall out unnoticed later.
	void MarkDraftSaved(DraftSource& source, const ServerFile& file, const QuestFile& quest);

	/// The lowest number for own quests that is neither in the book, nor in the draft, nor in a quest file or script log of any version.
	[[nodiscard]] std::optional<uint32_t> FreeNumber(const DraftSource& source, const QuestFile& draft);

	/// The file of a new quest in "quests/own/" of a version folder; 0 is the data folder. The error says why the name does not do.
	[[nodiscard]] std::expected<ServerFile, std::string> PlaceOfNewQuest(const DraftSource& source, uint32_t layer, std::string_view name);
	[[nodiscard]] QuestFile NewQuest(std::string name, uint32_t number);

} // namespace rme::quest

#endif // RME_QUEST_QUEST_DRAFT_CHECKS_H_
