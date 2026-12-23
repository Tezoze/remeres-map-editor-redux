#include "app/application.h"
#include "app/client_config/client_version_selector.h"
#include "app/client_config/saved_clients_store.h"
#include "app/client_version.h"
#include "app/managers/prepared_version_load.h"
#include "app/managers/version_manager.h"
#include "app/settings.h"
#include "editor/copybuffer.h"
#include "editor/editor.h"
#include "editor/editor_factory.h"
#include "editor/operations/map_version_changer.h"
#include "editor/persistence/crash_marker.h"
#include "editor/persistence/editor_persistence.h"
#include "editor/persistence/map_import_decision.h"
#include "game/complexitem.h"
#include "io/iomap_otbm.h"
#include "io/tfs_rust_data.h"
#include "item_definitions/core/item_definition_store.h"
#include "item_definitions/core/item_definition_store_builder.h"
#include "item_definitions/core/item_reload_check.h"
#include "map/map.h"
#include "map/tile.h"
#include "ui/live_dialogs.h"
#include "support/dialog_answers.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <ranges>
#include <set>
#include <string>
#include <string_view>
#include <utility>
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
			// Keeps the crash marker out of the real user folder.
			g_settings.setInteger(Config::INDIRECTORY_INSTALLATION, 1);
			g_settings.setString(Config::DATA_DIRECTORY, (root / "").string());
			g_item_definitions.clear();
			write(root / "client" / "Tibia.dat", datFile());
			write(root / "client" / "Tibia.spr", sprFile());
			std::string materials = "<materials>";
			for (const std::string_view section : {"borders", "brushes", "creatures", "items", "tilesets", "palettes"}) {
				materials += std::format("<{0}><include file=\"{0}.xml\"/></{0}>", section);
				const std::string_view content = section == "creatures" || section == "palettes" ? section : "materials";
				write(root / "data" / std::format("{}.xml", section), std::format("<{}/>", content));
			}
			write(root / "data" / "materials.xml", materials + "</materials>");
			write(items_ron, catalog(kRows));
			addClient(root / "client", 772, kDatSignature, kSprSignature);
		}
		~RonFixture() {
			g_version.UnloadVersion();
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

		/// Makes the client the one the editor works with.
		void loadClient() {
			const bool loaded = g_version.LoadVersion(std::string(kClient), error, warnings, true);
			INFO(error.utf8_string());
			REQUIRE(loaded);
		}

		/// A map with one tile, written with the numbers a map of that dialect has.
		FileName writeMap(const fs::path& path, MapDialect dialect = MapDialect::TfsRust, uint32_t copies_of_coin = 0) const {
			fs::create_directories(path.parent_path());
			MapVersion version(MAP_OTBM_3, CLIENT_VERSION_800);
			version.items_major = 2;
			version.dialect = dialect;
			Map map;
			map.convert(version);
			map.getOrCreateTile(Position(100, 100, 7))->ground = Item::Create(100);
			for (uint32_t i = 0; i < copies_of_coin; ++i) {
				map.getOrCreateTile(Position(200 + i % 100, 200 + i / 100, 7))->ground = Item::Create(101);
			}
			const FileName file(wxString(path.wstring()));
			IOMapOTBM writer(map.getVersion());
			REQUIRE(writer.saveMap(map, file));
			return file;
		}
	};

	std::string bytesOf(const fs::path& path) {
		std::ifstream file(path, std::ios::binary);
		return {std::istreambuf_iterator<char>(file), {}};
	}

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

TEST_CASE("reload_is_refused_only_when_open_maps_would_change", "[dat_ron]") {
	g_item_definitions.clear();
	ResolvedItemDefinitionRow row;
	row.server_id = 100;
	row.client_id = 100;
	g_item_definitions.append(row);
	const std::vector<ResolvedItemDefinitionRow> same{row};
	std::vector<ResolvedItemDefinitionRow> changed{row};
	changed.front().group = ITEM_GROUP_CONTAINER;

	constexpr ItemReload ron{.same_client = true, .maps_open = true, .loaded_from_ron = true, .reloaded_from_ron = true};
	const auto refusal = [&](const ItemReload& reload, const std::vector<ResolvedItemDefinitionRow>& rows) {
		return WhyReloadIsRefused(reload, g_item_definitions, rows).value_or("");
	};
	const auto with = [&](auto change) {
		ItemReload reload = ron;
		change(reload);
		return reload;
	};

	CHECK(refusal(ron, same).empty());
	CHECK_THAT(refusal(ron, changed), ContainsSubstring("another kind: 100."));

	// The items became others, even when they look the same.
	const auto to_ron = with([](ItemReload& reload) { reload.loaded_from_ron = false; });
	const auto from_ron = with([](ItemReload& reload) { reload.reloaded_from_ron = false; });
	CHECK_THAT(refusal(to_ron, same), ContainsSubstring("to or from items.ron"));
	CHECK_THAT(refusal(from_ron, same), ContainsSubstring("to or from items.ron"));

	// Standard clients reload as before.
	CHECK(refusal({.same_client = true, .maps_open = true}, changed).empty());

	for (ItemReload reload : {ron, to_ron, from_ron}) {
		reload.maps_open = false;
		CHECK(refusal(reload, changed).empty());
		reload.maps_open = true;
		reload.same_client = false;
		CHECK(refusal(reload, changed).empty());
	}
	g_item_definitions.clear();
}

TEST_CASE("opened_map_has_the_mark", "[dat_ron][mark]") {
	RonFixture fixture;
	fixture.loadClient();
	CHECK(g_item_definitions.dialect() == MapDialect::TfsRust);
	const FileName file = fixture.writeMap(fixture.root / "copy" / "a.otbm");
	CopyBuffer copybuffer;

	const auto opened = EditorFactory::LoadFromFile(copybuffer, file);
	CHECK(opened->map.getTileCount() == 1);
	CHECK(opened->map.isTfsRust());
	CHECK(EditorFactory::CreateEmpty(copybuffer, kClient)->map.isTfsRust());
	// Copied tiles lie in a map without the mark.
	CHECK_FALSE(BaseMap().isTfsRust());

	const Editor standard(copybuffer, MapVersion(MAP_OTBM_3, CLIENT_VERSION_800), file);
	CHECK(standard.map.getTileCount() == 1);
	CHECK_FALSE(standard.map.isTfsRust());
}

TEST_CASE("compressed_server_map_counts_as_uncompressed", "[dat_ron][mark]") {
	RonFixture fixture;
	fixture.loadClient();
	const fs::path path = fixture.root / "copy" / "a.otbm";
	fs::create_directories(path.parent_path());
	const FileName file(wxString(path.wstring()));
	const bool compressed = GENERATE(true, false);
	Map map;
	map.convert(MapVersion(MAP_OTBM_3, CLIENT_VERSION_800));
	map.setCompression(compressed ? OtbmCompression::Gzip : OtbmCompression::None);
	IOMapOTBM writer(map.getVersion());
	REQUIRE(writer.saveMap(map, file));
	const auto warned = [](const Editor& editor) {
		return std::ranges::any_of(editor.map.getWarnings(), [](const std::string& warning) { return warning.contains("compress"); });
	};

	CopyBuffer copybuffer;
	const auto server_map = EditorFactory::LoadFromFile(copybuffer, file);
	REQUIRE(server_map->map.isTfsRust());
	CHECK(server_map->map.getCompression() == OtbmCompression::None);
	CHECK(warned(*server_map) == compressed);
	CHECK_FALSE(server_map->map.hasChanged());

	const Editor standard(copybuffer, MapVersion(MAP_OTBM_3, CLIENT_VERSION_800), file);
	CHECK(standard.map.getCompression() == (compressed ? OtbmCompression::Gzip : OtbmCompression::None));
	CHECK_FALSE(warned(standard));
}

TEST_CASE("warnings_of_the_spawn_file_reach_the_user", "[dat_ron][mark]") {
	RonFixture fixture;
	fixture.loadClient();
	const FileName file = fixture.writeMap(fixture.root / "copy" / "a.otbm");
	constexpr std::string_view kSpawn = R"(<spawn centerx="100" centery="100" centerz="7" radius="5" />)";
	write(fixture.root / "copy" / "a-spawn.xml", std::format("<spawns>{0}{0}</spawns>", kSpawn));
	CopyBuffer copybuffer;
	const auto editor = EditorFactory::LoadFromFile(copybuffer, file);
	REQUIRE(editor->map.getWarnings().size() == 1);
	CHECK_THAT(editor->map.getWarnings()[0], ContainsSubstring("100, 100, 7"));
	CHECK_FALSE(editor->map.hasChanged());
}

TEST_CASE("map_properties_keep_the_mark", "[dat_ron][mark]") {
	RonFixture fixture;
	fixture.loadClient();
	CopyBuffer copybuffer;
	const auto editor = EditorFactory::LoadFromFile(copybuffer, fixture.writeMap(fixture.root / "copy" / "a.otbm"));
	const MapVersion own = editor->map.getVersion();

	REQUIRE(MapVersionChanger::changeMapVersion(nullptr, *editor, own));
	CHECK(editor->map.isTfsRust());
	CHECK_FALSE(editor->map.hasChanged());

	// The window locks these, and nothing else may change them either.
	DialogAnswers dialogs(wxID_YES);
	MapVersion other = own;
	other.otbm = MAP_OTBM_5;
	CHECK_FALSE(MapVersionChanger::changeMapVersion(nullptr, *editor, other));
	other = own;
	other.client = CLIENT_VERSION_860;
	CHECK_FALSE(MapVersionChanger::changeMapVersion(nullptr, *editor, other));
	CHECK(dialogs.messages.size() == 2);
	CHECK(editor->map.getVersion().otbm == MAP_OTBM_3);
	CHECK(editor->map.getVersion().client == CLIENT_VERSION_800);
	CHECK(editor->map.isTfsRust());
}

TEST_CASE("standard_map_does_not_become_a_server_map", "[dat_ron][mark]") {
	RonFixture fixture;
	CopyBuffer copybuffer;
	const MapVersion version(MAP_OTBM_3, CLIENT_VERSION_860);
	Editor editor(copybuffer, version);
	DialogAnswers dialogs(wxID_YES);
	CHECK_FALSE(MapVersionChanger::changeMapVersion(nullptr, editor, MapVersion(MAP_OTBM_3, CLIENT_VERSION_800), std::string(kClient)));
	REQUIRE(dialogs.messages.size() == 1);
	CHECK(editor.map.getVersion().client == CLIENT_VERSION_860);
	CHECK_FALSE(editor.map.isTfsRust());
}

TEST_CASE("converting_keeps_the_mark", "[dat_ron][mark]") {
	MapVersion marked(MAP_OTBM_5, CLIENT_VERSION_860);
	marked.dialect = MapDialect::TfsRust;
	Map map;
	map.convert(marked);
	CHECK(map.isTfsRust());
	// The server reads no other format.
	CHECK(map.getVersion().otbm == MAP_OTBM_3);
	CHECK(map.getVersion().client == CLIENT_VERSION_800);
	CHECK(map.getVersion().items_major == 2);

	map.getOrCreateTile(Position(100, 100, 7));
	map.convert(MapVersion{});
	CHECK(map.isTfsRust());
	CHECK(map.getVersion().otbm == MAP_OTBM_3);

	Map standard;
	standard.convert(MapVersion(MAP_OTBM_2, CLIENT_VERSION_860));
	standard.getOrCreateTile(Position(100, 100, 7));
	standard.convert(marked);
	CHECK_FALSE(standard.isTfsRust());
	CHECK(standard.getVersion().otbm == MAP_OTBM_5);
}

TEST_CASE("marked_map_saves_in_and_outside_a_server_folder", "[dat_ron][mark]") {
	RonFixture fixture;
	const fs::path server = fixture.root / "server" / "data";
	write(server / "items" / "items.ron", catalog(kRows));
	fixture.loadClient();
	const bool in_server_folder = GENERATE(true, false);
	const fs::path path = (in_server_folder ? server / "world" : fixture.root / "copy") / "a.otbm";
	CopyBuffer copybuffer;
	const auto editor = EditorFactory::LoadFromFile(copybuffer, fixture.writeMap(path));
	const auto descriptionOf = [&](const fs::path& map) {
		return EditorFactory::LoadFromFile(copybuffer, FileName(wxString(map.wstring())))->map.getMapDescription();
	};

	DialogAnswers dialogs(wxID_CANCEL);
	editor->map.setMapDescription("changed");
	CHECK(EditorPersistence::saveMap(*editor, FileName(), false));
	CHECK_FALSE(editor->map.hasChanged());
	CHECK(descriptionOf(path) == "changed");

	const fs::path other = path.parent_path() / "b.otbm";
	editor->map.setMapDescription("other");
	CHECK(EditorPersistence::saveMap(*editor, FileName(wxString(other.wstring())), false));
	CHECK(descriptionOf(other) == "other");
	CHECK(descriptionOf(path) == "changed");
	CHECK(fs::exists(path.parent_path() / "b-houses.xml"));
	CHECK(dialogs.messages.empty());
}

TEST_CASE("marked_map_is_written_in_the_format_of_the_server", "[dat_ron][mark]") {
	RonFixture fixture;
	fixture.loadClient();
	MapVersion version(MAP_OTBM_5, CLIENT_VERSION_860);
	version.items_major = 3;
	const auto dialect = GENERATE(MapDialect::TfsRust, MapDialect::Standard);
	version.dialect = dialect;
	Map map;
	map.convert(version);
	map.setCompression(OtbmCompression::Gzip);
	g_item_definitions.MajorVersion = 3;
	g_item_definitions.MinorVersion = 57;

	const fs::path path = fixture.root / "copy" / "a.otbm";
	fs::create_directories(path.parent_path());
	IOMapOTBM writer(map.getVersion());
	REQUIRE(writer.saveMap(map, FileName(wxString(path.wstring()))));

	MapVersion written;
	REQUIRE(IOMapOTBM::getVersionInfo(FileName(wxString(path.wstring())), written));
	const bool server_map = dialect == MapDialect::TfsRust;
	CHECK(written.otbm == (server_map ? MAP_OTBM_3 : MAP_OTBM_5));
	CHECK(written.items_major == (server_map ? 2 : 3));
	CHECK(written.client == (server_map ? 7 : 57));
	CHECK(bytesOf(path).starts_with("\x1f\x8b") == !server_map);
}

TEST_CASE("unreadable_map_is_an_error", "[dat_ron][mark]") {
	RonFixture fixture;
	fixture.loadClient();
	const fs::path path = fixture.root / "copy" / "a.otbm";
	const FileName file = fixture.writeMap(path);
	const std::string whole = bytesOf(path);
	// Cut inside the tiles, behind the numbers in the header.
	write(path, std::string_view(whole).substr(0, whole.size() - 12));

	CopyBuffer copybuffer;
	CHECK_THROWS_WITH(EditorFactory::LoadFromFile(copybuffer, file), ContainsSubstring("a.otbm") && ContainsSubstring("damaged"));
}

TEST_CASE("import_needs_the_same_catalog", "[dat_ron][mark]") {
	const ItemCatalogSource loaded{.items_ron = "a/items.ron", .overlays = {"a/item_changes.ron"}};
	const ItemCatalogSource other{.items_ron = "b/items.ron", .overlays = {}};
	const auto decide = [&](MapDialect target, std::optional<ItemCatalogSource> file, bool known, bool header) {
		return DecideMapImport({
			.target = target,
			.file_catalog = std::move(file),
			.client_known = known,
			.has_server_header = header,
			.loaded_catalog = target == MapDialect::TfsRust ? loaded : ItemCatalogSource{},
		});
	};
	using enum MapDialect;
	CHECK(decide(TfsRust, loaded, true, true) == MapImportDecision::Import);
	CHECK(decide(TfsRust, loaded, false, true) == MapImportDecision::Ask);
	CHECK(decide(TfsRust, other, true, true) == MapImportDecision::RefuseOtherItems);
	CHECK(decide(TfsRust, other, false, true) == MapImportDecision::RefuseOtherItems);
	CHECK(decide(TfsRust, std::nullopt, false, true) == MapImportDecision::Ask);
	CHECK(decide(TfsRust, std::nullopt, false, false) == MapImportDecision::RefuseOtherItems);
	CHECK(decide(Standard, loaded, true, true) == MapImportDecision::RefuseServerMap);
	CHECK(decide(Standard, std::nullopt, false, true) == MapImportDecision::Import);
	CHECK(decide(Standard, std::nullopt, false, false) == MapImportDecision::Import);
}

TEST_CASE("import_checks_where_the_file_comes_from", "[dat_ron][mark]") {
	RonFixture fixture;
	const fs::path server = fixture.root / "server" / "data";
	const fs::path other_server = fixture.root / "other" / "data";
	write(server / "items" / "items.ron", catalog(kRows));
	write(other_server / "items" / "items.ron", catalog(kRows));
	ClientVersion::get(std::string(kClient))->setItemsDbFile((server / "items" / "items.ron").string());
	fixture.loadClient();
	const FileName inside = fixture.writeMap(server / "world" / "a.otbm");
	const FileName outside = fixture.writeMap(fixture.root / "copy" / "a.otbm");
	const FileName foreign = fixture.writeMap(other_server / "world" / "a.otbm");

	CopyBuffer copybuffer;
	const auto import = [](Editor& editor, const FileName& file, int answer) {
		DialogAnswers dialogs(answer);
		const bool imported = EditorPersistence::importMap(editor, file, 0, 0, IMPORT_DONT, IMPORT_DONT, false);
		CHECK(imported == (editor.map.getTileCount() > 0));
		return std::pair(imported, dialogs.messages.empty() ? std::string() : dialogs.messages.front());
	};

	SECTION("into a server map") {
		const auto editor = EditorFactory::CreateEmpty(copybuffer, kClient);
		CHECK_FALSE(import(*editor, foreign, wxID_OK).first);
		const auto cancelled = import(*editor, outside, wxID_CANCEL);
		CHECK_FALSE(cancelled.first);
		CHECK_THAT(cancelled.second, ContainsSubstring("a.otbm"));
		CHECK(import(*editor, inside, wxID_OK).first);
	}
	SECTION("a copy, after the question") {
		const auto editor = EditorFactory::CreateEmpty(copybuffer, kClient);
		CHECK(import(*editor, outside, wxID_OK).first);
	}
	SECTION("into a standard map") {
		Editor editor(copybuffer, MapVersion(MAP_OTBM_3, CLIENT_VERSION_800));
		CHECK_FALSE(import(editor, inside, wxID_OK).first);
		CHECK(import(editor, outside, wxID_CANCEL).first);
	}
}

TEST_CASE("standard_map_with_client_ids_opens_after_a_question", "[dat_ron][mark]") {
	RonFixture fixture;
	fixture.loadClient();
	// Coins lie where an editor writes only ground.
	const FileName odd = fixture.writeMap(fixture.root / "copy" / "odd.otbm", MapDialect::Standard, 1500);
	const FileName usual = fixture.writeMap(fixture.root / "copy" / "usual.otbm", MapDialect::Standard, 900);
	const MapVersion standard(MAP_OTBM_3, CLIENT_VERSION_800);
	CopyBuffer copybuffer;

	{
		DialogAnswers dialogs(wxID_CANCEL);
		CHECK_THROWS_AS(Editor(copybuffer, standard, odd), MapLoadCancelled);
		REQUIRE(dialogs.messages.size() == 1);
		CHECK_THAT(dialogs.messages[0], ContainsSubstring("client ids"));
	}
	{
		DialogAnswers dialogs(wxID_OK);
		const Editor editor(copybuffer, standard, odd);
		CHECK(editor.map.getTileCount() == 1501);
		CHECK(dialogs.messages.size() == 1);
	}
	{
		DialogAnswers dialogs(wxID_CANCEL);
		Editor editor(copybuffer, standard);
		CHECK_FALSE(EditorPersistence::importMap(editor, odd, 0, 0, IMPORT_DONT, IMPORT_DONT, false));
		CHECK(dialogs.messages.size() == 1);
		CHECK(editor.map.getTileCount() == 0);
	}
	DialogAnswers dialogs(wxID_CANCEL);
	CHECK(Editor(copybuffer, standard, usual).map.getTileCount() == 901);
	// Right for a map read with items.ron.
	CHECK(EditorFactory::LoadFromFile(copybuffer, odd)->map.getTileCount() == 1501);
	CHECK(dialogs.messages.empty());
}

TEST_CASE("paste_from_other_catalog_is_refused", "[dat_ron][mark]") {
	RonFixture fixture;
	fixture.loadClient();
	CopyBuffer copybuffer;
	{
		const auto editor = EditorFactory::CreateEmpty(copybuffer, kClient);
		Tile* tile = editor->map.getOrCreateTile(Position(100, 100, 7));
		tile->addItem(Item::Create(kFirstItem));
		editor->selection.start();
		editor->selection.add(tile);
		editor->selection.finish();
		copybuffer.copy(*editor, 7);
	}
	REQUIRE(copybuffer.canPaste());

	const auto pasted = [&] {
		const auto editor = EditorFactory::CreateEmpty(copybuffer, kClient);
		copybuffer.paste(*editor, Position(50, 50, 7));
		const Tile* tile = editor->map.getTile(50, 50, 7);
		return tile && tile->hasGround();
	};
	DialogAnswers dialogs(wxID_OK);
	CHECK(pasted());
	CHECK(dialogs.messages.empty());

	const fs::path other = fixture.root / "other" / "items.ron";
	write(other, catalog(kRows));
	ClientVersion::get(std::string(kClient))->setItemsDbFile(other.string());
	g_version.UnloadVersion();
	fixture.loadClient();
	CHECK_FALSE(pasted());
	REQUIRE(dialogs.messages.size() == 1);
	CHECK_THAT(dialogs.messages[0], ContainsSubstring("another item list"));
}

TEST_CASE("live_sessions_are_refused", "[dat_ron][mark]") {
	RonFixture fixture;
	fixture.loadClient();
	CopyBuffer copybuffer;
	const auto editor = EditorFactory::CreateEmpty(copybuffer, kClient);
	DialogAnswers dialogs(wxID_CANCEL);
	LiveDialogs::ShowHostDialog(nullptr, editor.get());
	LiveDialogs::ShowJoinDialog(nullptr);
	REQUIRE(dialogs.messages.size() == 2);
	CHECK_THAT(dialogs.messages[0], ContainsSubstring("TFS-RUST"));
	CHECK_THAT(dialogs.messages[1], ContainsSubstring("TFS-RUST"));
	CHECK_FALSE(editor->live_manager.IsLive());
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
