//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_QUEST_LOADER_H_
#define RME_QUEST_QUEST_LOADER_H_

#include "quest/quest_checks.h"
#include "quest/quest_walk.h"
#include "quest/server_lists.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>
#include <thread>
#include <vector>

// Reads the quests of a server and walks through them in the background.
namespace rme::quest {

	struct QuestSource {
		/// The data folder of the server.
		std::filesystem::path root;
		uint32_t version = 0;
		/// Of the open map. The map itself must not be read in the background.
		QuestPlaces places;
	};

	/// Every call comes from one thread, except those to `on_news`.
	class QuestLoader {
	public:
		/// `on_news` is called in the background, for the book, for each quest that has been walked, and at the end.
		explicit QuestLoader(std::function<void()> on_news);
		~QuestLoader();
		QuestLoader(const QuestLoader&) = delete;
		QuestLoader& operator=(const QuestLoader&) = delete;

		/// Reads the files. What was read before is gone, and so is every pointer to it.
		void read(QuestSource source, Corrections corrections);
		/// Reads the files again, with the same version and the same places on the map.
		void readAgain(Corrections corrections);
		/// Groups the quests again, from the files already read.
		void rebuild(Corrections corrections);
		/// Stops, and forgets what was read.
		void clear();
		/// Waits until the background work has ended. Nothing more is reported.
		void stop();

		/// Nullptr until the files are read.
		[[nodiscard]] const QuestBook* book() const;
		/// Which files it was read from, there together with the book. Empty before.
		[[nodiscard]] const ServerFiles& files() const;
		/// Of CheckBook, there together with the book. Empty before.
		[[nodiscard]] const std::vector<Finding>& findings() const;
		/// By the index into QuestBook::quests. Nullptr until the quest has been walked.
		[[nodiscard]] const QuestWalks* walksOf(size_t quest) const;
		[[nodiscard]] bool isBusy() const;
		/// Why nothing could be read, or empty.
		[[nodiscard]] std::string error() const;

	private:
		struct FilesRead {
			ServerFiles files;
			/// With the talks of the quest files.
			NpcSet npcs;
			ScriptSet scripts;
			ServerLists lists;
			QuestFileSet quest_files;
			ScriptLogSet script_logs;
		};

		std::function<void()> on_news_;
		QuestSource source_;
		mutable std::mutex mutex_;
		std::unique_ptr<QuestBook> book_;
		ServerFiles files_;
		std::vector<Finding> findings_;
		std::vector<std::unique_ptr<const QuestWalks>> walks_;
		bool busy_ = false;
		std::string error_;
		/// Last, so it ends before anything it uses.
		std::jthread thread_;

		void start(std::optional<FilesRead> files, Corrections corrections);
		void work(std::optional<FilesRead> files, const Corrections& corrections, std::stop_token stop);
	};

} // namespace rme::quest

#endif // RME_QUEST_QUEST_LOADER_H_
