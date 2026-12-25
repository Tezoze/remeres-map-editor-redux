//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_QUEST_FILE_STORE_H_
#define RME_QUEST_QUEST_FILE_STORE_H_

#include "editor/persistence/save_guard.h"
#include "quest/quest_file.h"
#include "quest/whole_file.h"

#include <expected>
#include <filesystem>
#include <string>

// The one way to write a quest file of the server.
namespace rme::quest {

	class QuestFileStore {
	public:
		struct Opened;

		/// The error says why the file cannot be edited, with the line when there is one.
		[[nodiscard]] static std::expected<Opened, std::string> Open(const std::filesystem::path& file);
		/// For a file that is not there yet. Its folder is made when it is saved.
		[[nodiscard]] static QuestFileStore New(const std::filesystem::path& file);

		[[nodiscard]] SaveResult save(const QuestFile& quest, bool overwrite_changes = false);
		[[nodiscard]] const std::filesystem::path& file() const {
			return stamp_.path;
		}

	private:
		FileStamp stamp_;
		bool windows_lines_ = false;
	};

	struct QuestFileStore::Opened {
		QuestFileStore store;
		QuestFile quest;
		/// The file looks different when it is saved, even without a change.
		bool changes_layout = false;
	};

} // namespace rme::quest

#endif // RME_QUEST_QUEST_FILE_STORE_H_
