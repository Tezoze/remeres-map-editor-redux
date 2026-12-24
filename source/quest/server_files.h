//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_SERVER_FILES_H_
#define RME_QUEST_SERVER_FILES_H_

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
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
		/// By the name rules use: "guards-thais" for guards_thais.lua.
		std::map<std::string, ServerFile, std::less<>> catalogs;
	};

	[[nodiscard]] ServerFiles ListServerFiles(const std::filesystem::path& root, uint32_t version);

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
