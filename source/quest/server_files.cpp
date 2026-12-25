//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/server_files.h"

#include "io/tfs_rust_data.h"
#include "quest/whole_file.h"

#include <algorithm>
#include <charconv>
#include <ranges>
#include <system_error>
#include <utility>

namespace fs = std::filesystem;

namespace rme::quest {

	namespace {

		using Files = std::map<std::string, ServerFile, std::less<>>;

		struct Folder {
			std::string_view name;
			bool subfolders;
		};

		constexpr Folder NPC_FOLDER = {.name = "npc/scripts", .subfolders = true};
		constexpr Folder QUEST_FOLDER = {.name = "quests", .subfolders = true};
		constexpr Folder CATALOG_FOLDER = {.name = "npc/catalogs", .subfolders = false};
		constexpr Folder SCRIPT_LOG_FOLDER = {.name = "scripts/quests", .subfolders = true};
		constexpr Folder LUA_FOLDERS[] = {
			{.name = "lib", .subfolders = true},
			{.name = "npc", .subfolders = true},
			{.name = "scripts", .subfolders = true},
		};
		constexpr Folder SCRIPT_FOLDERS[] = {
			{.name = "scripts/actions", .subfolders = true},
			{.name = "scripts/movements", .subfolders = true},
			{.name = "scripts/spells", .subfolders = true},
			{.name = "scripts/talkactions", .subfolders = true},
			{.name = "scripts/eventcallbacks", .subfolders = true},
			{.name = "scripts/globalevents", .subfolders = true},
			{.name = "scripts/lib", .subfolders = true},
			{.name = "scripts/creaturescripts", .subfolders = false},
			{.name = "scripts/weapons", .subfolders = false},
			{.name = "scripts/chatchannels", .subfolders = false},
			{.name = "scripts", .subfolders = false},
		};

		struct Layer {
			fs::path path;
			uint32_t version = 0;
			/// What the layers below must not bring in. A folder ends in '/'.
			std::vector<std::string> removed;
		};

		std::string utf8(const fs::path& path) {
			const std::u8string text = path.generic_u8string();
			return std::string(text.begin(), text.end());
		}

		std::string_view trimmed(std::string_view text) {
			static constexpr std::string_view BLANK = " \t\r\n";
			const size_t begin = text.find_first_not_of(BLANK);
			return begin == std::string_view::npos ? std::string_view() : text.substr(begin, text.find_last_not_of(BLANK) - begin + 1);
		}

		std::vector<std::string> readRemoved(const fs::path& file) {
			std::vector<std::string> removed;
			const std::string text = ReadWholeFile(file).value_or("");
			std::string_view rest = text;
			if (rest.starts_with("\xEF\xBB\xBF")) {
				rest.remove_prefix(3);
			}
			for (const auto part : std::views::split(rest, '\n')) {
				std::string_view line(part.begin(), part.end());
				line = trimmed(line.substr(0, line.find('#')));
				if (!line.empty()) {
					removed.push_back(utf8(fs::path(line).lexically_normal()));
				}
			}
			return removed;
		}

		std::vector<Layer> layersOf(const fs::path& root, uint32_t version) {
			std::vector<Layer> layers{{.path = root, .version = 0, .removed = {}}};
			for (const uint32_t above : tfs_rust::VersionChain(version)) {
				const fs::path folder = root / "versions" / std::to_string(above);
				layers.push_back({.path = folder, .version = above, .removed = readRemoved(folder / "removed.txt")});
			}
			return layers;
		}

		bool isRemoved(std::string_view relative, const std::string& removed) {
			return removed.ends_with('/') ? relative.starts_with(removed) : relative == removed;
		}

		/// A file the server skips.
		bool isNote(std::string_view name) {
			return name.starts_with('#') || name.starts_with('.') || name.starts_with("README") || name.starts_with("LICENSE");
		}

		void addLayer(Files& files, const Layer& layer, const Folder& folder) {
			std::error_code ec;
			constexpr auto OPTIONS = fs::directory_options::follow_directory_symlink | fs::directory_options::skip_permission_denied;
			fs::recursive_directory_iterator entry(layer.path / folder.name, OPTIONS, ec);
			for (const fs::recursive_directory_iterator end; !ec && entry != end; entry.increment(ec)) {
				const std::string name = utf8(entry->path().filename());
				std::error_code unknown;
				if (entry->is_directory(unknown)) {
					if (!folder.subfolders || name.starts_with('.')) {
						entry.disable_recursion_pending();
					}
				} else if (entry->path().extension() == ".lua" && !isNote(name)) {
					std::string relative = utf8(entry->path().lexically_relative(layer.path));
					ServerFile file{.path = entry->path(), .relative = relative, .layer = layer.version};
					files.insert_or_assign(std::move(relative), std::move(file));
				}
			}
		}

		Files filesIn(std::span<const Layer> layers, std::span<const Folder> folders) {
			Files files;
			for (const Layer& layer : layers) {
				for (const std::string& removed : layer.removed) {
					std::erase_if(files, [&](const auto& file) { return isRemoved(file.first, removed); });
				}
				for (const Folder& folder : folders) {
					addLayer(files, layer, folder);
				}
			}
			return files;
		}

		std::vector<ServerFile> listOf(Files files) {
			std::vector<ServerFile> list;
			list.reserve(files.size());
			for (ServerFile& file : files | std::views::values) {
				list.push_back(std::move(file));
			}
			return list;
		}

		std::vector<ServerFile> filesOfAllVersions(const fs::path& root, const Folder& folder) {
			std::vector<Layer> layers{{.path = root, .version = 0, .removed = {}}};
			std::error_code ec;
			for (fs::directory_iterator entry(root / "versions", ec), end; !ec && entry != end; entry.increment(ec)) {
				const std::string name = utf8(entry->path().filename());
				uint32_t version = 0;
				if (std::from_chars(name.data(), name.data() + name.size(), version).ptr == name.data() + name.size() && version > 0) {
					layers.push_back({.path = entry->path(), .version = version, .removed = {}});
				}
			}
			std::ranges::sort(layers, {}, &Layer::version);
			std::vector<ServerFile> all;
			for (const Layer& layer : layers) {
				all.append_range(listOf(filesIn(std::span(&layer, 1), std::span(&folder, 1))));
			}
			return all;
		}

		/// Folder by folder: "own/key.lua" comes before "own.lua".
		fs::path questOrder(const ServerFile& file) {
			return file.relative;
		}

		std::optional<uint32_t> assignedNumber(std::span<const LuaToken> tokens, std::string_view name) {
			std::optional<uint32_t> number;
			for (size_t i = 0; i + 2 < tokens.size(); ++i) {
				if (tokens[i].kind != LuaToken::Kind::Name || tokens[i].text != name || tokens[i + 1].text != "="
					|| tokens[i + 2].kind != LuaToken::Kind::Number) {
					continue;
				}
				const std::string& text = tokens[i + 2].text;
				uint32_t value = 0;
				if (std::from_chars(text.data(), text.data() + text.size(), value).ptr == text.data() + text.size()) {
					number = value;
				}
			}
			return number;
		}

	} // namespace

	ServerFiles ListServerFiles(const fs::path& root, uint32_t version) {
		const std::vector<Layer> layers = layersOf(root, version);
		ServerFiles files;
		files.version = version;
		files.npcs = listOf(filesIn(layers, std::span(&NPC_FOLDER, 1)));
		files.scripts = listOf(filesIn(layers, SCRIPT_FOLDERS));
		files.quests = listOf(filesIn(layers, std::span(&QUEST_FOLDER, 1)));
		std::ranges::sort(files.quests, {}, questOrder);
		files.script_logs = listOf(filesIn(layers, std::span(&SCRIPT_LOG_FOLDER, 1)));
		files.lua_files.insert_range(filesIn(layers, LUA_FOLDERS) | std::views::keys);
		for (ServerFile& file : listOf(filesIn(layers, std::span(&CATALOG_FOLDER, 1)))) {
			std::string name = utf8(file.path.stem());
			std::ranges::replace(name, '_', '-');
			files.catalogs.insert_or_assign(std::move(name), std::move(file));
		}
		return files;
	}

	void AddQuestFile(ServerFiles& files, ServerFile file) {
		const auto place = std::ranges::lower_bound(files.quests, questOrder(file), {}, questOrder);
		if (place != files.quests.end() && place->relative == file.relative) {
			*place = std::move(file);
		} else {
			files.quests.insert(place, std::move(file));
		}
	}

	std::vector<ServerFile> AllQuestFiles(const fs::path& root) {
		return filesOfAllVersions(root, QUEST_FOLDER);
	}

	std::vector<ServerFile> AllScriptLogs(const fs::path& root) {
		return filesOfAllVersions(root, SCRIPT_LOG_FOLDER);
	}

	std::vector<uint32_t> LayersOf(uint32_t version) {
		std::vector<uint32_t> layers{0};
		layers.append_range(tfs_rust::VersionChain(version));
		return layers;
	}

	std::vector<uint32_t> ExistingLayersOf(const fs::path& root, uint32_t version) {
		std::vector<uint32_t> layers;
		for (const Layer& layer : layersOf(root, version)) {
			if (std::error_code ec; fs::is_directory(layer.path, ec)) {
				layers.push_back(layer.version);
			}
		}
		return layers;
	}

	std::vector<uint32_t> OtherVersionsOf(const fs::path& root, const ServerFile& file, uint32_t version) {
		std::vector<uint32_t> others;
		for (const VersionChoice& choice : VersionChoices()) {
			bool reads = false;
			for (const Layer& layer : layersOf(root, choice.version)) {
				const auto takes_away = [&](const std::string& removed) { return isRemoved(file.relative, removed); };
				std::error_code ec;
				if (layer.version == file.layer) {
					reads = true;
				} else if (std::ranges::any_of(layer.removed, takes_away) || fs::exists(layer.path / file.relative, ec)) {
					reads = false;
				}
			}
			if (reads && choice.version != version) {
				others.push_back(choice.version);
			}
		}
		return others;
	}

	uint32_t ConfiguredVersion(std::string_view config_lua) {
		static constexpr uint32_t SERVER_DEFAULT = 1098;
		const auto tokens = ReadLuaTokens(config_lua);
		if (!tokens) {
			return SERVER_DEFAULT;
		}
		const auto mechanics = assignedNumber(*tokens, "mechanicsVersion");
		return mechanics ? *mechanics : assignedNumber(*tokens, "clientVersion").value_or(SERVER_DEFAULT);
	}

	std::span<const VersionChoice> VersionChoices() {
		static constexpr VersionChoice CHOICES[] = {
			{.version = 740, .name = "7.4", .exact = false},
			{.version = 772, .name = "7.72", .exact = true},
			{.version = 800, .name = "8.0", .exact = false},
			{.version = 860, .name = "8.60", .exact = true},
		};
		return CHOICES;
	}

	uint32_t StartVersion(const fs::path& root) {
		const uint32_t version = ConfiguredVersion(ReadWholeFile(root.parent_path() / "config.lua").value_or(""));
		return std::ranges::contains(VersionChoices(), version, &VersionChoice::version) ? version : 772;
	}

} // namespace rme::quest
