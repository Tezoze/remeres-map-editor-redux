//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_SERVER_FILES_H_
#define RME_QUEST_SERVER_FILES_H_

#include "quest/lua_reader.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// Which files a TFS-RUST server reads for a version. The rules are those of its data_paths.rs.
namespace rme::quest {

	struct ServerFile {
		std::filesystem::path path;
		/// Below the data folder or its version folder, such as "npc/scripts/kevin.lua".
		std::string relative;
		/// The version folder it comes from; 0 is the data folder itself.
		uint32_t layer = 0;
	};

	struct ServerFiles {
		uint32_t version = 772;
		std::vector<ServerFile> npcs;
		std::vector<ServerFile> scripts;
		/// In the order in which the server reads them: an earlier one can own what a later one wants.
		std::vector<ServerFile> quests;
		/// Quest logs made by scripts.
		std::vector<ServerFile> script_logs;
		/// By the name rules use: "guards-thais" for guards_thais.lua.
		std::map<std::string, ServerFile, std::less<>> catalogs;
		/// ServerFile::relative of every Lua file in "npc", "scripts" and "lib", whether the editor reads it or not.
		std::set<std::string, std::less<>> lua_files;
	};

	/// A place in one of the files of a list.
	struct SourceRef {
		/// Index into the list of files that comes with it.
		uint32_t file = 0;
		SourcePlace place;
	};

	/// Something in a file that cannot be read without running it.
	struct Unread {
		enum class Kind : uint8_t {
			Price,
			/// Any other value.
			Value,
			Condition,
			/// What an answer does.
			Action,
			/// Code instead of a list of answers, or around one.
			Answers,
			SharedAnswers,
			/// The number of a quest value.
			Number,
			/// A quest value that is set after a condition nobody can read.
			AfterCondition,
		};
		SourceRef where;
		Kind kind = Kind::Value;
		/// A quest value is part of it, or may be.
		bool hides_quest = false;
	};

	/// Code outside the answers and arms that sets a quest number. Without a value: it is computed.
	struct UnreadSet {
		uint32_t number = 0;
		std::optional<int64_t> value;
		SourceRef where;
	};

	struct FileProblem {
		uint32_t file = 0;
		ReadError error;
		/// Somebody should repair it.
		bool is_mistake = true;
	};

	/// The content of a file, or nothing when it cannot be read.
	using ReadFile = std::function<std::optional<std::string>(const std::filesystem::path&)>;

	[[nodiscard]] ServerFiles ListServerFiles(const std::filesystem::path& root, uint32_t version);

	/// Puts a quest file where the server would read it, or in the place of the one with the same `relative`.
	void AddQuestFile(ServerFiles& files, ServerFile file);
	/// The quest files in the folders of all versions, whether another one replaces them or not.
	[[nodiscard]] std::vector<ServerFile> AllQuestFiles(const std::filesystem::path& root);
	/// The same for quest logs made by scripts.
	[[nodiscard]] std::vector<ServerFile> AllScriptLogs(const std::filesystem::path& root);
	/// The version folders that a version reads, from the bottom up. 0 is the data folder itself.
	[[nodiscard]] std::vector<uint32_t> LayersOf(uint32_t version);
	/// Those of them that the server has a folder for.
	[[nodiscard]] std::vector<uint32_t> ExistingLayersOf(const std::filesystem::path& root, uint32_t version);
	/// The other versions of VersionChoices that read this file, or would once it is there.
	[[nodiscard]] std::vector<uint32_t> OtherVersionsOf(const std::filesystem::path& root, const ServerFile& file, uint32_t version);

	/// The version a config.lua asks for: mechanicsVersion if set, else clientVersion, else 1098 as in the server.
	[[nodiscard]] uint32_t ConfiguredVersion(std::string_view config_lua);

	struct VersionChoice {
		uint32_t version;
		std::string_view name;
		/// False when the server also changes rules while it loads them.
		bool exact;
	};
	[[nodiscard]] std::span<const VersionChoice> VersionChoices();

	/// The version of the config.lua beside the data folder, or 772 when it is missing or not a choice.
	[[nodiscard]] uint32_t StartVersion(const std::filesystem::path& root);

} // namespace rme::quest

#endif // RME_QUEST_SERVER_FILES_H_
