#include "app/application.h"
#include "app/client_config/client_version_selector.h"
#include "app/client_config/saved_clients_store.h"
#include "app/client_version.h"
#include "app/managers/prepared_version_load.h"
#include "app/managers/version_manager.h"
#include "app/settings.h"
#include "editor/copybuffer.h"
#include "editor/editor.h"
#include "editor/persistence/crash_marker.h"
#include "game/complexitem.h"
#include "io/iomap_otbm.h"
#include "io/tfs_rust_data.h"
#include "item_definitions/core/item_definition_store.h"
#include "item_definitions/core/item_definition_store_builder.h"
#include "item_definitions/core/item_reload_check.h"
#include "map/map.h"
#include "map/tile.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <ranges>
#include <set>
#include <string>
#include <string_view>
#include <vector>

Application& wxGetApp() {
	static Application* application = nullptr;
	return *application;
}

void Application::Unload() {}

namespace fs = std::filesystem;
using Catch::Matchers::ContainsSubstring;

namespace {

	constexpr uint32_t kDatSignature = 0x439D5A33;
	constexpr uint32_t kSprSignature = 0x439852BE;
	constexpr uint32_t kFirstItem = 100;
	constexpr uint32_t kLastItem = 105;
	constexpr std::string_view kClient = "ron client";

	void write(const fs::path& path, std::string_view content) {
		fs::create_directories(path.parent_path());
		std::ofstream(path, std::ios::binary) << content;
	}

	std::string number(uint32_t value, size_t bytes) {
		std::string text;
		for (size_t i = 0; i < bytes; ++i) {
			text.push_back(static_cast<char>(value >> (8 * i)));
		}
		return text;
	}

	/// A client with one-sprite items 100 to 105, all of them "pickupable" as far as the client knows, and one creature.
	std::string datFile() {
		std::string dat = number(kDatSignature, 4) + number(kLastItem, 2) + number(1, 2) + number(0, 2) + number(0, 2);
		for (uint32_t id = kFirstItem; id <= kLastItem + 1; ++id) {
			dat += number(DatFlagPickupable, 1) + number(DatFlagLast, 1);
			// width, height, layers, three patterns, frames, sprite
			dat += std::string(7, '\1') + number(1, 2);
		}
		return dat;
	}

	std::string sprFile() {
		return number(kSprSignature, 4) + number(1, 2) + number(0, 4);
	}

	std::string catalog(std::string_view rows) {
		return std::format("ItemCatalog(items: [\n{}\n])", rows);
	}

	constexpr std::string_view kRows = R"(Item(id: 5, name: "blood"),
Item(id: 100, name: "grass", group: Ground, speed: 150),
Item(id: 101, name: "coin", flags: [Moveable, Stackable]),
Item(id: 102, name: "bag", group: Container, container_size: 8),
Item(id: 104, name: "door", type: Door),
Item(id: 50000, name: "vote token", disguise: 103),
Item(id: 50001, name: "other grass", disguise: 100),
Item(id: 300, name: "lost", disguise: 4000))";

	class RonFixture {
	public:
		fs::path root = fs::temp_directory_path() / std::format("rme-dat-ron-{}", CrashMarker::CurrentProcessId());
		fs::path items_ron = root / "server" / "items.ron";
		wxString error;
		std::vector<std::string> warnings;

		RonFixture() {
			fs::remove_all(root);
			g_settings.setDefaults();
			g_item_definitions.clear();
			write(root / "client" / "Tibia.dat", datFile());
			write(root / "client" / "Tibia.spr", sprFile());
			std::string materials = "<materials>";
			for (const std::string_view section : {"borders", "brushes", "creatures", "items", "tilesets", "palettes"}) {
				materials += std::format("<{0}><include file=\"{0}.xml\"/></{0}>", section);
				write(root / "data" / std::format("{}.xml", section), "<materials/>");
			}
			write(root / "data" / "materials.xml", materials + "</materials>");
			write(items_ron, catalog(kRows));
			addClient(root / "client", 772, kDatSignature, kSprSignature);
		}
		~RonFixture() {
			ClientVersion::removeVersion(std::string(kClient));
			g_item_definitions.clear();
			std::error_code ec;
			fs::remove_all(root, ec);
		}
		RonFixture(const RonFixture&) = delete;
		RonFixture& operator=(const RonFixture&) = delete;

		ClientVersion& addClient(const fs::path& folder, uint32_t version, uint32_t dat, uint32_t spr) {
			ClientVersion::removeVersion(std::string(kClient));
			OtbVersion otb{std::string(kClient), static_cast<OtbFormatVersion>(2), static_cast<OtbVersionID>(7)};
			auto client = std::make_unique<ClientVersion>(otb, std::string(kClient), wxString((root / "data").wstring()));
			client->setVersion(version);
			client->setConfigType("dat_ron");
			client->setClientData(dat, spr, ClientVersion::getDatFormatForVersion(static_cast<int>(version)));
			client->setMetadataFile("Tibia.dat");
			client->setSpritesFile("Tibia.spr");
			client->setItemsDbFile(items_ron.string());
			client->setExtended(false);
			client->setTransparent(false);
			client->setFrameDurations(false);
			client->setFrameGroups(false);
			client->setClientPath(FileName::DirName(wxString(folder.wstring())));
			ClientVersion::addVersion(std::move(client));
			ClientVersion& added = *ClientVersion::get(std::string(kClient));
			REQUIRE(added.hasValidPaths());
			return added;
		}

		std::optional<PreparedVersionLoad> prepare(const ItemCatalogSource& source) {
			error.clear();
			PreparedVersionLoad prepared;
			if (!g_version.PrepareVersionLoad(std::string(kClient), source, prepared, error, warnings)) {
				return std::nullopt;
			}
			return prepared;
		}

		/// Loads the item list and makes it the editor's.
		void install(const ItemCatalogSource& source) {
			auto prepared = prepare(source);
			INFO(error.utf8_string());
			REQUIRE(prepared);
			ItemDefinitionStoreBuilder::build(g_item_definitions, prepared->bundle.fragments.version, prepared->bundle.rows);
		}
	};

} // namespace

TEST_CASE("client_with_items_ron_loads", "[dat_ron]") {
	RonFixture fixture;
	const auto source = ClientVersion::get(std::string(kClient))->getItemCatalogSource();
	CHECK(source == ItemCatalogSource{.items_ron = fixture.items_ron, .overlays = {}});

	auto prepared = fixture.prepare(source);
	INFO(fixture.error.utf8_string());
	REQUIRE(prepared);
	CHECK_FALSE(prepared->has_otb);
	CHECK(prepared->item_catalog == source);

	// Rows drawn as themselves first. Liquids and rows without a picture are no items.
	std::vector<ServerItemId> ids;
	std::ranges::transform(prepared->bundle.rows, std::back_inserter(ids), &ResolvedItemDefinitionRow::server_id);
	CHECK(ids == std::vector<ServerItemId>{100, 101, 102, 104, 50000, 50001});

	const MissingItemReport& missing = prepared->bundle.missing_items;
	CHECK(missing.items_file == "items.ron");
	REQUIRE(missing.missing_in_dat.size() == 1);
	CHECK(missing.missing_in_dat[0].server_id == 300);
	CHECK(missing.missing_in_dat[0].client_id == 4000);
	REQUIRE(missing.missing_in_otb.size() == 1);
	CHECK(missing.missing_in_otb[0].client_id == 105);

	fixture.install(source);
	CHECK(g_item_definitions.MajorVersion == 2);
	CHECK(g_item_definitions.MinorVersion == 7);
	CHECK(g_item_definitions.get(50000).clientId() == 103);
	CHECK(g_item_definitions.findByClientId(100) == 100);
	CHECK(g_item_definitions.findByClientId(103) == 50000);
	CHECK(g_item_definitions.get(102).isContainer());
	CHECK(g_item_definitions.get(102).isTooltipable());
	CHECK_FALSE(g_item_definitions.get(100).hasFlag(ItemFlag::Pickupable));
}

TEST_CASE("ron_fields_survive_clone_backup_restore", "[dat_ron]") {
	RonFixture fixture;
	ClientVersion& client = *ClientVersion::get(std::string(kClient));
	const std::vector<std::string> maps{"map750", "my town"};
	client.setRulesVersion(740);
	client.setServerMaps(maps);

	const auto copy = client.clone();
	CHECK(copy->getRulesVersion() == 740);
	CHECK(copy->getServerMaps() == maps);

	const auto candidate = client.toCandidate();
	CHECK(candidate.usesItemsRon);
	CHECK(candidate.hasConfiguredPath);
	CHECK(candidate.serverMaps == maps);

	client.backup();
	client.setRulesVersion(860);
	client.setServerMaps({});
	client.restore();
	CHECK(client.getRulesVersion() == 740);
	CHECK(client.getServerMaps() == maps);

	const auto records = ClientVersion::exportProfileRecords();
	const auto record = std::ranges::find(records, kClient, &rme::app::client_config::ClientProfileRecord::name);
	REQUIRE(record != records.end());
	CHECK(record->rulesVersion == 740);
	CHECK(record->serverMaps == maps);
}

TEST_CASE("item_list_of_a_client_and_of_a_map", "[dat_ron]") {
	RonFixture fixture;
	const fs::path server = fixture.root / "server" / "data";
	const fs::path changes = server / "versions" / "740" / "item_changes.ron";
	const fs::path own = fixture.root / "server" / "own";
	const fs::path editor = fixture.root / "data" / "item_changes.ron";
	write(server / "items" / "items.ron", catalog(kRows));
	for (const fs::path& file : {changes, own / "item_changes.ron", editor}) {
		write(file, "ItemChanges(changed: [], added: [])");
	}
	ClientVersion& client = *ClientVersion::get(std::string(kClient));
	client.setRulesVersion(740);

	// The path of the client is used for new maps, and the folder above "items" is then the server.
	client.setItemsDbFile((server / "items" / "items.ron").string());
	const ItemCatalogSource expected{.items_ron = server / "items" / "items.ron", .overlays = {changes, editor}};
	CHECK(client.getItemCatalogSource() == expected);

	// A map in a server folder brings its own list, whatever the client is set up with.
	client.setItemsDbFile("");
	CHECK(client.getItemCatalogSource().items_ron.empty());
	const auto shipped = rme::tfs_rust::FindDataRoot(server / "world" / "map750.otbm");
	REQUIRE(shipped);
	CHECK(client.getItemCatalogSource(*shipped) == expected);
	const auto mine = rme::tfs_rust::FindDataRoot(own / "world" / "mine.otbm");
	REQUIRE(mine);
	CHECK(client.getItemCatalogSource(*mine).overlays == std::vector<fs::path>{changes, own / "item_changes.ron", editor});

	client.setConfigType("dat_otb");
	CHECK_FALSE(client.toCandidate().usesItemsRon);
	CHECK(client.getItemCatalogSource(*shipped) == ItemCatalogSource{});
}

TEST_CASE("start_screen_sees_the_server_folder_of_a_map", "[dat_ron]") {
	RonFixture fixture;
	const fs::path server = fixture.root / "server" / "data";
	write(server / "items" / "items.ron", catalog(kRows));
	OTBMStartupPeekResult info;
	IOMapOTBM::peekStartupInfo(FileName(wxString((server / "world" / "forgotten.otbm").wstring())), info);
	CHECK(info.in_server_folder);
	IOMapOTBM::peekStartupInfo(FileName(wxString((fixture.root / "forgotten.otbm").wstring())), info);
	CHECK_FALSE(info.in_server_folder);
}

TEST_CASE("changes_are_put_on_top_in_order", "[dat_ron]") {
	RonFixture fixture;
	const fs::path first = fixture.root / "server" / "first.ron";
	const fs::path second = fixture.root / "server" / "second.ron";
	write(first, "ItemChanges(changed: [Change(id: 300, disguise: 103)], added: [Item(id: 301, name: \"new\", disguise: 104)])");
	write(second, "ItemChanges(changed: [Change(id: 301, name: \"newer\")], added: [])");

	fixture.install({.items_ron = fixture.items_ron, .overlays = {first, second}});
	CHECK(g_item_definitions.get(300).clientId() == 103);
	CHECK(g_item_definitions.get(301).name() == "newer");
}

TEST_CASE("missing_item_list_is_named", "[dat_ron]") {
	RonFixture fixture;
	const fs::path overlay = fixture.root / "server" / "item_changes.ron";
	const ClientVersion& client = *ClientVersion::get(std::string(kClient));

	CHECK_FALSE(g_version.CheckModularClientData(client, {.items_ron = fixture.items_ron, .overlays = {overlay}}, fixture.error));
	CHECK_THAT(fixture.error.utf8_string(), ContainsSubstring(overlay.string()));

	CHECK_FALSE(g_version.CheckModularClientData(client, {.items_ron = overlay, .overlays = {}}, fixture.error));
	CHECK_THAT(fixture.error.utf8_string(), ContainsSubstring(overlay.string()));

	CHECK_FALSE(g_version.CheckModularClientData(client, {}, fixture.error));
	CHECK_THAT(fixture.error.utf8_string(), ContainsSubstring("has no items.ron"));

	write(overlay, "");
	CHECK(g_version.CheckModularClientData(client, {.items_ron = fixture.items_ron, .overlays = {overlay}}, fixture.error));
}

TEST_CASE("failed_reload_keeps_catalog", "[dat_ron]") {
	RonFixture fixture;
	fixture.install({.items_ron = fixture.items_ron, .overlays = {}});

	SECTION("typing error") {
		write(fixture.items_ron, "ItemCatalog(items: [\nItem(id: 100, name: \"grass\"),\nItem(id 101, name: \"coin\"),\n])");
		CHECK_FALSE(g_version.LoadVersion(std::string(kClient), fixture.error, fixture.warnings, true));
		CHECK_THAT(fixture.error.utf8_string(), ContainsSubstring(fixture.items_ron.string() + ": line 3"));
	}
	SECTION("typing error in the changes") {
		const fs::path overlay = fixture.root / "server" / "item_changes.ron";
		write(overlay, "ItemChanges(\nchanged: [,\nadded: [])");
		CHECK_FALSE(fixture.prepare({.items_ron = fixture.items_ron, .overlays = {overlay}}));
		CHECK_THAT(fixture.error.utf8_string(), ContainsSubstring(overlay.string() + ": line 2"));
	}
	SECTION("value the editor cannot use") {
		const fs::path overlay = fixture.root / "server" / "item_changes.ron";
		write(overlay, "ItemChanges(changed: [Change(id: 101, weight: 99999999999999999999)], added: [])");
		CHECK_FALSE(fixture.prepare({.items_ron = fixture.items_ron, .overlays = {overlay}}));
		CHECK_THAT(fixture.error.utf8_string(), ContainsSubstring(overlay.string() + ": Item id 101: weight must be "));
	}
	CHECK(g_item_definitions.get(101).name() == "coin");
	CHECK(g_item_definitions.get(50000).clientId() == 103);
}

TEST_CASE("reload_that_changes_types_needs_closed_maps", "[dat_ron]") {
	RonFixture fixture;
	const ItemCatalogSource source{.items_ron = fixture.items_ron, .overlays = {}};
	fixture.install(source);
	// The brush files add ids of their own and mark items.
	g_item_definitions.ensureMetaItem(80);
	g_item_definitions.setFlag(104, ItemFlag::AlwaysOnBottom, true);

	const auto refusal_with = [&](std::string_view before, std::string_view after) {
		std::string rows(kRows);
		const size_t place = rows.find(before);
		REQUIRE(place != std::string::npos);
		rows.replace(place, before.size(), after);
		write(fixture.items_ron, catalog(rows));
		const auto prepared = fixture.prepare(source);
		INFO(fixture.error.utf8_string());
		REQUIRE(prepared);
		return WhyReloadNeedsClosedMaps(g_item_definitions, prepared->bundle.rows);
	};
	const auto check_refused = [&](std::string_view before, std::string_view after, std::string_view id) {
		const auto refusal = refusal_with(before, after);
		REQUIRE(refusal);
		CHECK_THAT(*refusal, ContainsSubstring("Close the maps first"));
		CHECK_THAT(*refusal, ContainsSubstring(std::format(": {}.", id)));
	};

	check_refused("Item(id: 104, name: \"door\", type: Door),", "", "104");
	check_refused("group: Ground", "group: Splash", "100");
	check_refused("type: Door", "type: Bed", "104");
	check_refused("group: Ground", "group: Ground, type: Trashholder", "100");
	check_refused("Moveable, Stackable", "Moveable", "101");
	check_refused("container_size: 8", "container_size: 9", "102");
	check_refused("disguise: 103", "disguise: 4000", "50000");

	CHECK_FALSE(refusal_with("\"coin\"", "\"silver coin\""));
	CHECK_FALSE(refusal_with("Moveable, Stackable", "Stackable"));
	CHECK_FALSE(refusal_with("speed: 150", "speed: 90"));
	CHECK_FALSE(refusal_with("Item(id: 104", "Item(id: 105, name: \"new\"), Item(id: 104"));
}

TEST_CASE("long_list_of_changed_items_is_cut", "[dat_ron]") {
	g_item_definitions.clear();
	for (ServerItemId id = 100; id < 125; ++id) {
		ResolvedItemDefinitionRow row;
		row.server_id = id;
		row.client_id = id;
		g_item_definitions.append(row);
	}
	const auto refusal = WhyReloadNeedsClosedMaps(g_item_definitions, {});
	g_item_definitions.clear();
	REQUIRE(refusal);
	CHECK_THAT(*refusal, ContainsSubstring("118, 119 and 5 more."));
}

namespace {

	std::optional<fs::path> folderFrom(const char* variable) {
		const char* folder = std::getenv(variable);
		return folder ? std::optional<fs::path>(folder) : std::nullopt;
	}

	void countUnknown(const Item& item, std::map<ServerItemId, std::set<Position>>& unknown, const Position& position) {
		if (!g_item_definitions.exists(item.getID())) {
			unknown[item.getID()].insert(position);
		}
		if (const auto* container = item.asContainer()) {
			for (const auto& child : container->getVector()) {
				countUnknown(*child, unknown, position);
			}
		}
	}

} // namespace

TEST_CASE("real_772_client_loads", "[real]") {
	const auto data = folderFrom("RME_TFS_DATA");
	const auto folder = folderFrom("RME_TFS_CLIENT_772");
	if (!data || !folder) {
		SKIP("RME_TFS_DATA and RME_TFS_CLIENT_772 are not set");
	}
	RonFixture fixture;
	fixture.addClient(*folder, 772, kDatSignature, kSprSignature);

	const auto prepared = fixture.prepare({.items_ron = *data / "items" / "items.ron", .overlays = {}});
	INFO(fixture.error.utf8_string());
	REQUIRE(prepared);
	const AssetBundle& bundle = prepared->bundle;
	// Only the names of liquids are left out.
	CHECK(bundle.missing_items.missing_in_dat.empty());
	const auto items = std::ranges::count_if(bundle.fragments.ron, [](const auto& entry) { return entry.first >= kFirstItem; });
	CHECK(bundle.rows.size() == static_cast<size_t>(items));
	WARN("7.72: " << bundle.rows.size() << " items, " << bundle.missing_items.missing_in_otb.size() << " client items not in items.ron");

	// Nothing in the lists of the other versions is unknown to the editor either.
	const fs::path versions = *data / "versions";
	const auto later = fixture.prepare({
		.items_ron = *data / "items" / "items.ron",
		.overlays = {versions / "800" / "item_changes.ron", versions / "860" / "item_changes.ron"},
	});
	INFO(fixture.error.utf8_string());
	CHECK(later);
}

TEST_CASE("real_755_client_loads", "[real]") {
	const auto data = folderFrom("RME_TFS_DATA");
	const auto folder = folderFrom("RME_TFS_CLIENT_755");
	if (!data || !folder) {
		SKIP("RME_TFS_DATA and RME_TFS_CLIENT_755 are not set");
	}
	RonFixture fixture;
	fixture.addClient(*folder, 755, 0x437B2B8F, 0x434F9CDE);
	fixture.install({
		.items_ron = *data / "items" / "items.ron",
		.overlays = {*data / "versions" / "740" / "item_changes.ron", fs::path(RME_SOURCE_DIR) / "data" / "tfs-755" / "item_changes.ron"},
	});

	// The companion files stay away, so the reader only warns about them.
	const fs::path copy = fixture.root / "map750.otbm";
	fs::copy_file(*data / "world" / "map750.otbm", copy);
	CopyBuffer copybuffer;
	Editor editor(copybuffer, MapVersion{});
	IOMapOTBM reader(editor.map.getVersion());
	REQUIRE(reader.loadMap(editor.map, FileName(wxString(copy.wstring()))));

	std::map<ServerItemId, std::set<Position>> unknown;
	for (const auto& location : editor.map.tiles()) {
		const Tile* tile = location.get();
		if (!tile) {
			continue;
		}
		if (tile->ground) {
			countUnknown(*tile->ground, unknown, tile->getPosition());
		}
		for (const auto& item : tile->items) {
			countUnknown(*item, unknown, tile->getPosition());
		}
	}
	for (const auto& [id, positions] : unknown) {
		WARN("item " << id << " has no picture, on " << positions.size() << " tiles");
	}
	CHECK(editor.map.getTileCount() > 0);
}
