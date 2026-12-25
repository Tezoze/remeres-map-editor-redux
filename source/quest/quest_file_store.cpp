//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/quest_file_store.h"

#include "quest/quest_file_writer.h"

#include <format>
#include <system_error>
#include <utility>

namespace fs = std::filesystem;

namespace rme::quest {

	namespace {

		std::string withWindowsLines(std::string_view text) {
			std::string changed;
			changed.reserve(text.size() + text.size() / 16);
			for (const char c : text) {
				if (c == '\n') {
					changed += '\r';
				}
				changed += c;
			}
			return changed;
		}

		/// Makes the folders of a file inside `quests`. A data folder that is gone stays gone.
		bool makeFolder(const fs::path& folder) {
			std::error_code ec;
			if (fs::is_directory(folder, ec)) {
				return true;
			}
			const bool is_quests = folder.filename() == "quests";
			if (!is_quests && !makeFolder(folder.parent_path())) {
				return false;
			}
			return fs::create_directory(folder, ec);
		}

	} // namespace

	std::expected<QuestFileStore::Opened, std::string> QuestFileStore::Open(const fs::path& file) {
		Opened opened;
		opened.store.stamp_ = StampFile(file);
		const auto text = ReadWholeFile(file);
		if (!text) {
			return std::unexpected("The file cannot be opened.");
		}
		auto quest = ReadQuestFile(*text);
		if (!quest) {
			const ReadError& first = quest.error().front();
			return std::unexpected(std::format("The file has a mistake in line {}: {}.", first.line, first.message));
		}
		if (!quest->lost_comments.empty()) {
			return std::unexpected(
				std::format(
					"The comment in line {} would be lost. Comments are kept at the top of the file, and before or right behind "
					"the opening brace of a step, an answer or a mission.",
					quest->lost_comments.front()
				)
			);
		}
		const std::string written = WriteQuestFile(*quest).text;
		const auto again = ReadQuestFile(written);
		if (!again || WithoutLines(*again) != WithoutLines(*quest)) {
			return std::unexpected("Something in the file cannot be written again as it is.");
		}
		opened.store.windows_lines_ = text->contains("\r\n");
		opened.changes_layout = (opened.store.windows_lines_ ? withWindowsLines(written) : written) != *text;
		opened.quest = std::move(*quest);
		return opened;
	}

	QuestFileStore QuestFileStore::New(const fs::path& file) {
		QuestFileStore store;
		store.stamp_.path = StampFile(file).path;
		return store;
	}

	SaveResult QuestFileStore::save(const QuestFile& quest, bool overwrite_changes) {
		if (!overwrite_changes && !FilesChangedSince({&stamp_, 1}, {&stamp_.path, 1}).empty()) {
			return SaveResult::ChangedByOthers;
		}
		const std::string text = WriteQuestFile(quest).text;
		if (!makeFolder(stamp_.path.parent_path()) || !WriteWholeFile(stamp_.path, windows_lines_ ? withWindowsLines(text) : text)) {
			return SaveResult::Failed;
		}
		stamp_ = StampFile(stamp_.path);
		return SaveResult::Saved;
	}

} // namespace rme::quest
