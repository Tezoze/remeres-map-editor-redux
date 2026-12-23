#include "io/tfs_rust_data.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;
using namespace rme::tfs_rust;

namespace {

	class ServerTree {
	public:
		fs::path root
			= fs::temp_directory_path() / std::format("rme-tfs-rust-{}", std::chrono::steady_clock::now().time_since_epoch().count());
		fs::path data = root / "server" / "data";

		ServerTree() {
			touch(data / "items" / "items.ron");
			for (const char* version : {"740", "800", "860"}) {
				touch(data / "versions" / version / "item_changes.ron");
			}
		}
		~ServerTree() {
			std::error_code ec;
			fs::remove_all(root, ec);
		}
		ServerTree(const ServerTree&) = delete;
		ServerTree& operator=(const ServerTree&) = delete;

		static void touch(const fs::path& path) {
			fs::create_directories(path.parent_path());
			std::ofstream(path) << "";
		}

		[[nodiscard]] fs::path changes(const char* version) const {
			return data / "versions" / version / "item_changes.ron";
		}
	};

} // namespace

TEST_CASE("finds_data_root", "[tfs_rust]") {
	const ServerTree tree;
	const auto found = FindDataRoot(tree.data / "world" / "forgotten.otbm");
	REQUIRE(found);
	CHECK(found->root == tree.data);
	CHECK(found->layer == tree.data);
	CHECK_FALSE(found->own);

	// A folder below "world" belongs to the same server, however the path is written.
	const auto deeper = FindDataRoot(tree.data / "items" / ".." / "world" / "old" / "forgotten.otbm");
	REQUIRE(deeper);
	CHECK(deeper->root == tree.data);
}

TEST_CASE("finds_version_layer", "[tfs_rust]") {
	const ServerTree tree;
	const auto found = FindDataRoot(tree.data / "versions" / "860" / "world" / "town.otbm");
	REQUIRE(found);
	CHECK(found->root == tree.data);
	CHECK(found->layer == tree.data / "versions" / "860");
	CHECK_FALSE(found->own);
}

TEST_CASE("finds_own_folder", "[tfs_rust]") {
	const ServerTree tree;
	const fs::path own = tree.root / "server" / "own";
	for (const fs::path& layer : {own, own / "second"}) {
		const auto found = FindDataRoot(layer / "world" / "mine.otbm");
		REQUIRE(found);
		CHECK(found->root == tree.data);
		CHECK(found->layer == layer);
		CHECK(found->own);
	}
}

TEST_CASE("none_outside_world", "[tfs_rust]") {
	const ServerTree tree;
	CHECK_FALSE(FindDataRoot(tree.data / "forgotten.otbm"));
	CHECK_FALSE(FindDataRoot(tree.data / "maps" / "forgotten.otbm"));
	// A map called "world" is no folder.
	CHECK_FALSE(FindDataRoot(tree.data / "world"));
	// Other servers have a "world" folder too.
	CHECK_FALSE(FindDataRoot(tree.root / "other" / "data" / "world" / "forgotten.otbm"));
	CHECK_FALSE(FindDataRoot({}));
}

TEST_CASE("overlay_chain_860", "[tfs_rust]") {
	const ServerTree tree;
	const DataRoot data{.root = tree.data, .layer = tree.data};
	using Files = std::vector<fs::path>;
	CHECK(ItemOverlays(data, 860) == Files{tree.changes("800"), tree.changes("860")});
	CHECK(ItemOverlays(data, 800) == Files{tree.changes("800")});
	CHECK(ItemOverlays(data, 740) == Files{tree.changes("740")});
	CHECK(ItemOverlays(data, 0).empty());
	CHECK(ItemOverlays(data, 772).empty());

	fs::remove(tree.changes("800"));
	CHECK(ItemOverlays(data, 860) == Files{tree.changes("860")});
}

TEST_CASE("own_folder_overlay_is_last", "[tfs_rust]") {
	const ServerTree tree;
	const fs::path own = tree.root / "server" / "own";
	const auto data = FindDataRoot(own / "world" / "mine.otbm");
	REQUIRE(data);
	using Files = std::vector<fs::path>;
	CHECK(ItemOverlays(*data, 740) == Files{tree.changes("740")});

	ServerTree::touch(own / "item_changes.ron");
	CHECK(ItemOverlays(*data, 740) == Files{tree.changes("740"), own / "item_changes.ron"});
	CHECK(ItemOverlays(*data, 0) == Files{own / "item_changes.ron"});

	// Only an own folder has changes of its own. A version is chosen by its number.
	const auto version = FindDataRoot(tree.data / "versions" / "860" / "world" / "town.otbm");
	REQUIRE(version);
	CHECK(ItemOverlays(*version, 0).empty());
}

TEST_CASE("warns_about_client_ids_in_standard_mode", "[tfs_rust_data]") {
	CHECK_FALSE(LooksLikeClientIds(1000, 1000));
	CHECK(LooksLikeClientIds(1001, 1001));
	CHECK_FALSE(LooksLikeClientIds(2000, 40));
	CHECK(LooksLikeClientIds(2000, 41));
	// The two real maps with their own item list, and one of them with the list of 8.00.
	CHECK_FALSE(LooksLikeClientIds(7777051, 0));
	CHECK_FALSE(LooksLikeClientIds(7525695, 60205));
	CHECK(LooksLikeClientIds(7777051, 2154243));
}

namespace {

	std::string companion(Companion kind, std::string_view stem, std::string_view header_name, const std::set<std::string>& files) {
		return CompanionName(kind, stem, header_name, [&](const std::string& name) { return files.contains(name); });
	}

} // namespace

TEST_CASE("houses_prefer_plural_name", "[tfs_rust]") {
	const auto houses = [](std::string_view header, const std::set<std::string>& files) {
		return companion(Companion::Houses, "forgotten", header, files);
	};
	CHECK(houses("forgotten-house.xml", {"forgotten-houses.xml"}) == "forgotten-houses.xml");
	CHECK(houses("other.xml", {"other.xml", "forgotten-house.xml", "forgotten-houses.xml"}) == "forgotten-houses.xml");
	CHECK(houses("other.xml", {"other.xml", "forgotten-house.xml"}) == "forgotten-house.xml");
	CHECK(houses("other.xml", {"other.xml"}) == "other.xml");
	CHECK(houses("", {}) == "forgotten-houses.xml");
	CHECK(houses("other.xml", {}) == "forgotten-houses.xml");
}

TEST_CASE("spawns_prefer_the_name_of_the_map", "[tfs_rust]") {
	const auto spawns = [](std::string_view header, const std::set<std::string>& files) {
		return companion(Companion::Spawns, "mine", header, files);
	};
	CHECK(spawns("spawns.xml", {"spawns.xml"}) == "spawns.xml");
	// A copied map still names the file of the map it was made from.
	CHECK(spawns("spawns.xml", {"spawns.xml", "mine-spawn.xml"}) == "mine-spawn.xml");
	CHECK(spawns("", {}) == "mine-spawn.xml");
	CHECK(spawns("spawns.xml", {"mine-houses.xml"}) == "mine-spawn.xml");
}
