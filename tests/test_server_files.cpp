#include "quest/server_files.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;
using namespace rme::quest;

namespace {

	class ServerTree {
	public:
		fs::path data = fs::temp_directory_path()
			/ std::format("rme-server-files-{}", std::chrono::steady_clock::now().time_since_epoch().count()) / "data";

		ServerTree() {
			fs::create_directories(data);
		}
		~ServerTree() {
			std::error_code ec;
			fs::remove_all(data.parent_path(), ec);
		}
		ServerTree(const ServerTree&) = delete;
		ServerTree& operator=(const ServerTree&) = delete;

		void write(const std::string& relative, std::string_view text = "") const {
			fs::create_directories((data / relative).parent_path());
			std::ofstream(data / relative, std::ios::binary) << text;
		}
	};

	std::vector<std::string> names(const std::vector<ServerFile>& files) {
		std::vector<std::string> all;
		for (const ServerFile& file : files) {
			all.push_back(file.relative);
		}
		return all;
	}

	std::optional<uint32_t> layerOf(const std::vector<ServerFile>& files, std::string_view relative) {
		const auto found = std::ranges::find(files, relative, &ServerFile::relative);
		return found == files.end() ? std::nullopt : std::optional(found->layer);
	}

	using Names = std::vector<std::string>;

} // namespace

TEST_CASE("newer_layer_wins", "[quest]") {
	const ServerTree tree;
	for (const char* layer : {"", "versions/800/", "versions/860/"}) {
		tree.write(std::string(layer) + "npc/scripts/kroox.lua");
	}
	tree.write("npc/scripts/lokur.lua");
	tree.write("versions/800/npc/scripts/lokur.lua");
	tree.write("npc/scripts/kevin.lua");

	const ServerFiles newest = ListServerFiles(tree.data, 860);
	CHECK(newest.version == 860);
	CHECK(layerOf(newest.npcs, "npc/scripts/kroox.lua") == 860);
	CHECK(layerOf(newest.npcs, "npc/scripts/lokur.lua") == 800);
	CHECK(layerOf(newest.npcs, "npc/scripts/kevin.lua") == 0);
	REQUIRE(newest.npcs.size() == 3);
	CHECK(newest.npcs[1].path == tree.data / "versions/860/npc/scripts/kroox.lua");

	for (const uint32_t version : {772U, 740U}) {
		const ServerFiles base = ListServerFiles(tree.data, version);
		CHECK(base.npcs.size() == 3);
		CHECK(layerOf(base.npcs, "npc/scripts/kroox.lua") == 0);
	}
}

TEST_CASE("removed_file_is_gone", "[quest]") {
	const ServerTree tree;
	for (const char* name :
		 {"scripts/spells/a.lua", "scripts/spells/old/b.lua", "scripts/spells/older.lua", "scripts/spells/c.lua", "npc/catalogs/x.lua"}) {
		tree.write(name);
	}
	tree.write(
		"versions/800/removed.txt",
		"\xEF\xBB\xBF# scripts/spells/older.lua\r\n./scripts/spells/a.lua # 8.0\r\nscripts/spells/old/\n "
		"scripts/spells/c.lua\nnpc/catalogs/x.lua\n"
	);
	tree.write("versions/860/scripts/spells/c.lua");

	const ServerFiles files = ListServerFiles(tree.data, 860);
	CHECK(names(files.scripts) == Names{"scripts/spells/c.lua", "scripts/spells/older.lua"});
	CHECK(layerOf(files.scripts, "scripts/spells/c.lua") == 860);
	CHECK(files.catalogs.empty());
	CHECK(ListServerFiles(tree.data, 800).scripts.size() == 1);
	CHECK(ListServerFiles(tree.data, 772).scripts.size() == 4);
}

TEST_CASE("switched_off_and_subfolders", "[quest]") {
	const ServerTree tree;
	for (const char* name :
		 {"npc/scripts/#old.lua",
		  "npc/scripts/a/b.lua",
		  "npc/scripts/notes.txt",
		  "npc/scripts/.git/x.lua",
		  "npc/catalogs/a/b.lua",
		  "npc/lib/npc.lua",
		  "scripts/functions.lua",
		  "scripts/other/x.lua",
		  "scripts/weapons/wands.lua",
		  "scripts/weapons/a/x.lua",
		  "scripts/actions/map/quests.lua",
		  "scripts/lib/a/x.lua"}) {
		tree.write(name);
	}
	const ServerFiles files = ListServerFiles(tree.data, 772);
	CHECK(names(files.npcs) == Names{"npc/scripts/a/b.lua"});
	CHECK(files.catalogs.empty());
	CHECK(
		names(files.scripts)
		== Names{"scripts/actions/map/quests.lua", "scripts/functions.lua", "scripts/lib/a/x.lua", "scripts/weapons/wands.lua"}
	);
}

TEST_CASE("catalog_names", "[quest]") {
	const ServerTree tree;
	tree.write("npc/catalogs/gen_bank.lua");
	tree.write("versions/860/npc/catalogs/gen_bank.lua");
	const ServerFiles files = ListServerFiles(tree.data, 860);
	REQUIRE(files.catalogs.size() == 1);
	REQUIRE(files.catalogs.contains("gen-bank"));
	CHECK(files.catalogs.at("gen-bank").layer == 860);
	CHECK(files.catalogs.at("gen-bank").relative == "npc/catalogs/gen_bank.lua");
}

TEST_CASE("sorted_by_path", "[quest]") {
	const ServerTree tree;
	tree.write("versions/860/npc/scripts/a.lua");
	tree.write("npc/scripts/b.lua");
	tree.write("versions/800/npc/scripts/c.lua");
	tree.write("npc/scripts/d.lua");
	CHECK(
		names(ListServerFiles(tree.data, 860).npcs)
		== Names{"npc/scripts/a.lua", "npc/scripts/b.lua", "npc/scripts/c.lua", "npc/scripts/d.lua"}
	);
	CHECK(ListServerFiles(tree.data / "nowhere", 860).npcs.empty());
}

TEST_CASE("quest_files_follow_the_versions", "[quest]") {
	const ServerTree tree;
	for (const char* name :
		 {"quests/own.lua",
		  "quests/own/key.lua",
		  "quests/README.lua",
		  "quests/old.lua",
		  "quests/isles.lua",
		  "versions/860/quests/new.lua",
		  "versions/860/quests/isles.lua"}) {
		tree.write(name);
	}
	tree.write("versions/860/removed.txt", "quests/old.lua\n");
	CHECK(
		names(ListServerFiles(tree.data, 772).quests) == Names{"quests/isles.lua", "quests/old.lua", "quests/own/key.lua", "quests/own.lua"}
	);
	const std::vector<ServerFile> newest = ListServerFiles(tree.data, 860).quests;
	CHECK(names(newest) == Names{"quests/isles.lua", "quests/new.lua", "quests/own/key.lua", "quests/own.lua"});
	CHECK(layerOf(newest, "quests/isles.lua") == 860);
}

TEST_CASE("config_version", "[quest]") {
	CHECK(ConfiguredVersion("clientVersion = 860") == 860);
	CHECK(ConfiguredVersion("mechanicsVersion = 740\nclientVersion = 772") == 740);
	CHECK(ConfiguredVersion("clientVersion = 860\n-- mechanicsVersion = 740\n") == 860);
	CHECK(ConfiguredVersion("clientVersion = 860\n--[[ \nmechanicsVersion = 740 ]]\n") == 860);
	CHECK(ConfiguredVersion("clientVersion = 772\nclientVersion = 860") == 860);
	CHECK(ConfiguredVersion("text = \"clientVersion = 860\"") == 1098);
	CHECK(ConfiguredVersion("") == 1098);
	CHECK(ConfiguredVersion("clientVersion = 860\nx = \"open") == 1098);
}

TEST_CASE("start_version", "[quest]") {
	const ServerTree tree;
	CHECK(StartVersion(tree.data) == 772);
	tree.write("../config.lua", "clientVersion = 860\n");
	CHECK(StartVersion(tree.data) == 860);
	tree.write("../config.lua", "clientVersion = 1098\n");
	CHECK(StartVersion(tree.data) == 772);
}

TEST_CASE("version_choices", "[quest]") {
	std::vector<uint32_t> all;
	std::vector<uint32_t> exact;
	for (const VersionChoice& choice : VersionChoices()) {
		all.push_back(choice.version);
		if (choice.exact) {
			exact.push_back(choice.version);
		}
	}
	CHECK(all == std::vector<uint32_t>{740, 772, 800, 860});
	CHECK(exact == std::vector<uint32_t>{772, 860});
}

TEST_CASE("notes_are_no_scripts", "[quest]") {
	const ServerTree tree;
	tree.write("npc/scripts/README.lua");
	tree.write("npc/scripts/LICENSE-old.lua");
	tree.write("npc/scripts/kevin.lua");
	CHECK(names(ListServerFiles(tree.data, 772).npcs) == Names{"npc/scripts/kevin.lua"});
}

TEST_CASE("new_quest_file_gets_its_place", "[quest]") {
	ServerFiles files;
	for (const std::string name : {"quests/a.lua", "quests/own/key.lua", "quests/own.lua"}) {
		files.quests.push_back({.path = name, .relative = name, .layer = 0});
	}
	AddQuestFile(files, {.path = "new", .relative = "quests/own/lamp.lua", .layer = 860});
	CHECK(names(files.quests) == Names{"quests/a.lua", "quests/own/key.lua", "quests/own/lamp.lua", "quests/own.lua"});
	AddQuestFile(files, {.path = "other", .relative = "quests/a.lua", .layer = 860});
	CHECK(files.quests.size() == 4);
	CHECK(files.quests[0].path == "other");
	AddQuestFile(files, {.path = "last", .relative = "quests/z.lua", .layer = 0});
	CHECK(files.quests.back().path == "last");
}

TEST_CASE("all_quest_files_of_all_versions", "[quest]") {
	const ServerTree tree;
	for (const char* name :
		 {"quests/a.lua",
		  "versions/860/quests/a.lua",
		  "versions/800/quests/own/b.lua",
		  "versions/860/npc/scripts/x.lua",
		  "versions/old/quests/c.lua"}) {
		tree.write(name);
	}
	const std::vector<ServerFile> all = AllQuestFiles(tree.data);
	CHECK(names(all) == Names{"quests/a.lua", "quests/own/b.lua", "quests/a.lua"});
	CHECK(all[1].layer == 800);
	CHECK(all[2].layer == 860);
	CHECK(AllQuestFiles(tree.data / "none").empty());
	CHECK(LayersOf(772) == std::vector<uint32_t>{0});
	CHECK(LayersOf(860) == std::vector<uint32_t>{0, 800, 860});
}

TEST_CASE("all_script_logs_of_all_versions", "[quest]") {
	const ServerTree tree;
	for (const char* name :
		 {"scripts/quests/a.lua",
		  "scripts/actions/x.lua",
		  "quests/a.lua",
		  "versions/860/scripts/quests/a.lua",
		  "versions/800/scripts/quests/own/b.lua",
		  "versions/old/scripts/quests/c.lua"}) {
		tree.write(name);
	}
	tree.write("versions/860/removed.txt", "scripts/quests/own/b.lua\n");
	const std::vector<ServerFile> all = AllScriptLogs(tree.data);
	CHECK(names(all) == Names{"scripts/quests/a.lua", "scripts/quests/own/b.lua", "scripts/quests/a.lua"});
	CHECK(all[1].layer == 800);
	CHECK(all[2].layer == 860);
}

TEST_CASE("new_file_goes_in_a_folder_that_exists", "[quest]") {
	const ServerTree tree;
	CHECK(ExistingLayersOf(tree.data, 860) == std::vector<uint32_t>{0});
	tree.write("versions/860/quests/a.lua");
	CHECK(ExistingLayersOf(tree.data, 860) == std::vector<uint32_t>{0, 860});
	CHECK(ExistingLayersOf(tree.data / "none", 860).empty());
}

TEST_CASE("other_versions_are_named", "[quest]") {
	const ServerTree tree;
	const auto others = [&](const std::string& relative, uint32_t layer, uint32_t version) {
		return OtherVersionsOf(tree.data, {.path = {}, .relative = relative, .layer = layer}, version);
	};
	using Versions = std::vector<uint32_t>;
	// Nothing is saved yet.
	CHECK(others("quests/a.lua", 0, 860) == Versions{740, 772, 800});
	CHECK(others("quests/a.lua", 860, 860).empty());
	CHECK(others("quests/a.lua", 800, 800) == Versions{860});
	tree.write("versions/860/quests/a.lua");
	CHECK(others("quests/a.lua", 0, 772) == Versions{740, 800});
	tree.write("versions/800/removed.txt", "quests/\n");
	CHECK(others("quests/a.lua", 0, 772) == Versions{740});
	CHECK(others("quests/b.lua", 0, 772) == Versions{740});
}

TEST_CASE("every_lua_file_is_known", "[quest]") {
	const ServerTree tree;
	const std::vector<std::string> there{
		"lib/core/quests.lua",
		"npc/lib/npc.lua",
		"npc/scripts/kevin.lua",
		"scripts/actions/map/rake.lua",
		"scripts/creaturescripts/deep/x.lua",
		"scripts/quests/log.lua",
	};
	for (const std::string& name : there) {
		tree.write(name);
	}
	tree.write("npc/lib/old.lua");
	tree.write("raids/x.lua");
	tree.write("versions/860/scripts/quests/new.lua");
	tree.write("versions/860/removed.txt", "npc/lib/old.lua\nscripts/quests/log.lua\n");
	const ServerFiles old = ListServerFiles(tree.data, 772);
	CHECK(old.lua_files.size() == there.size() + 1);
	CHECK(std::ranges::all_of(there, [&](const std::string& name) { return old.lua_files.contains(name); }));
	CHECK(old.lua_files.contains("npc/lib/old.lua"));
	CHECK(names(old.script_logs) == Names{"scripts/quests/log.lua"});
	CHECK(names(old.scripts) == Names{"scripts/actions/map/rake.lua"});
	const ServerFiles files = ListServerFiles(tree.data, 860);
	CHECK_FALSE(files.lua_files.contains("npc/lib/old.lua"));
	CHECK(names(files.script_logs) == Names{"scripts/quests/new.lua"});
}
