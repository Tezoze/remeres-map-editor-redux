//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_SCRIPT_LOGS_H_
#define RME_QUEST_SCRIPT_LOGS_H_

#include "quest/server_files.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <stop_token>
#include <string>
#include <vector>

// Reads the quest logs that scripts make with Game.createQuest. What is written there as it is can be shown,
// everything else is only known to be worked out by a script. Nothing is ever run.
namespace rme::quest {

	/// A number in the table of a log. Neither: it is not there.
	struct LogNumber {
		std::optional<int64_t> value;
		/// It is code, so nobody can say what it is.
		bool computed = false;
	};

	/// A mission of a log that a script makes.
	struct ScriptMission {
		/// Missing: the server leaves out the whole log then, as it does without a name.
		enum class Text : uint8_t { Written, Computed, Missing };
		/// Nothing: it is computed, or it is not there.
		std::optional<std::string> name;
		bool has_name = false;
		/// `storageId`
		LogNumber number;
		/// `startValue`. The server takes 0 when it is not there.
		LogNumber from;
		/// `endValue`
		LogNumber to;
		/// `ignoreEndValue = true`
		bool completed_beyond = false;
		/// It has `isStarted` or `isCompleted`, or `ignoreEndValue` is computed.
		bool decides_itself = false;
		/// Computed: at least a part of it is. What is written stands in `texts` all the same.
		Text text = Text::Missing;
		/// One text for every value.
		std::string fixed;
		/// Or one for each value.
		std::map<int64_t, std::string> texts;
	};

	struct ScriptLog {
		/// Into ScriptLogSet::files.
		SourceRef where;
		/// Nothing: it is computed.
		std::optional<std::string> name;
		/// `storageId`
		LogNumber number;
		/// `storageValue`. The server takes 0 when it is not there.
		LogNumber from;
		/// It has `isStarted`.
		bool decides_itself = false;
		std::vector<ScriptMission> missions;
		/// Code may add or change missions. When in doubt it is true.
		bool has_more = false;
	};

	struct ScriptLogSet {
		std::vector<ServerFile> files;
		std::vector<ScriptLog> logs;
		std::vector<FileProblem> problems;
	};

	/// Finds a log again after its files were read once more.
	struct ScriptLogKey {
		/// ServerFile::relative
		std::string file;
		std::optional<std::string> name;
		/// How many of that name come before it in the file.
		size_t before = 0;
		bool operator==(const ScriptLogKey&) const = default;
	};
	/// `log` is an index into ScriptLogSet::logs, and so is what FindScriptLog gives.
	[[nodiscard]] ScriptLogKey KeyOfScriptLog(const ScriptLogSet& set, size_t log);
	[[nodiscard]] std::optional<size_t> FindScriptLog(const ScriptLogSet& set, const ScriptLogKey& key);

	[[nodiscard]] ScriptLogSet ReadScriptLogs(const ServerFiles& files, const ReadFile& read, std::stop_token stop);

} // namespace rme::quest

#endif // RME_QUEST_SCRIPT_LOGS_H_
