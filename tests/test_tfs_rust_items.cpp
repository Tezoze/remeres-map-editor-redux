#include "app/application.h"
#include "app/settings.h"
#include "brushes/brush.h"
#include "editor/action_queue.h"
#include "editor/copybuffer.h"
#include "editor/editor.h"
#include "editor/operations/selection_operations.h"
#include "editor/persistence/crash_marker.h"
#include "game/complexitem.h"
#include "game/materials.h"
#include "io/iomap_otbm.h"
#include "item_definitions/core/item_definition_store.h"
#include "map/map.h"
#include "map/tile.h"
#include "map/tile_operations.h"
#include "ui/properties/property_applier.h"
#include "map_diff/otbm_meaning.h"
#include "support/otbm_builder.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>

#include <algorithm>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

Application& wxGetApp() {
	static Application* application = nullptr;
	return *application;
}

void Application::Unload() {}

namespace fs = std::filesystem;
using namespace rme::test;

namespace {

	constexpr MapPosition kPlace{100, 100, 7};

	constexpr uint16_t kGrass = 100;
	constexpr uint16_t kFloorWithEdge = 441;
	constexpr uint16_t kHoleToElsewhere = 516;
	constexpr uint16_t kClosedDoor = 1628;
	constexpr uint16_t kForcefield = 1949;
	constexpr uint16_t kRailing = 2156;
	constexpr uint16_t kBox = 2543;
	constexpr uint16_t kChest = 2546;
	constexpr uint16_t kDeadHuman = 2550;
	constexpr uint16_t kSmallHole = 2555;
	constexpr uint16_t kLooseBoard = 2556;
	constexpr uint16_t kSign = 2811;
	constexpr uint16_t kBag = 2853;
	constexpr uint16_t kVial = 2874;
	constexpr uint16_t kPool = 2886;
	constexpr uint16_t kKey = 2970;
	constexpr uint16_t kCoin = 3031;
	constexpr uint16_t kRune = 3155;
	constexpr uint16_t kLocker = 3497;
	constexpr uint16_t kNotInTheList = 4786;

	constexpr uint8_t kActionId = 4;
	constexpr uint8_t kUniqueId = 5;
	constexpr uint8_t kText = 6;
	constexpr uint8_t kDescription = 7;
	constexpr uint8_t kTarget = 8;
	constexpr uint8_t kDepot = 10;
	constexpr uint8_t kHouseDoor = 14;
	constexpr uint8_t kCount = 15;
	constexpr uint8_t kKeyNumber = 23;
	constexpr uint8_t kKeyhole = 24;
	constexpr uint8_t kDoorQuest = 25;
	constexpr uint8_t kDoorQuestValue = 26;
	constexpr uint8_t kDoorLevel = 27;
	constexpr uint8_t kChestQuest = 28;
	constexpr uint8_t kNobodyKnows = 99;

	void defineItem(ServerItemId id, ItemGroup_t group, ItemTypes_t type = ITEM_TYPE_NONE, uint64_t flags = 0, int top_order = 0) {
		ResolvedItemDefinitionRow row;
		row.server_id = id;
		row.client_id = id;
		row.group = group;
		row.type = type;
		row.flags = flags;
		row.always_on_top_order = top_order;
		row.volume = type == ITEM_TYPE_CONTAINER ? 8 : 0;
		row.name = std::format("item {}", id);
		g_item_definitions.append(std::move(row));
	}

	std::vector<ContainedItem> fifteenCoins() {
		std::vector<ContainedItem> coins;
		for (uint8_t count = 1; count <= 15; ++count) {
			coins.push_back({kCoin, U8Attribute(kCount, count)});
		}
		return coins;
	}

	// A chest that holds a bag that holds a sign and a key.
	std::vector<ContainedItem> twoLevels() {
		return {
			{kBag, {}, {{kSign, TextAttribute(kText, "Meet me\nat midnight")}, {kKey, U16Attribute(kKeyNumber, 4501)}}},
			{kVial, U8Attribute(kCount, 11)},
		};
	}

	/// One tile of a server map. `build` adds its items to the last tile of the builder.
	struct Fixture {
		std::string name;
		std::function<void(OtbmBuilder&)> build;
	};

	Fixture oneItem(std::string name, uint16_t id, const Bytes& attributes = {}, const std::vector<ContainedItem>& contents = {}) {
		return {std::move(name), [=](OtbmBuilder& map) { map.inlineItem(kGrass).item(id, attributes, contents); }};
	}

	Fixture groundItem(std::string name, uint16_t id, const Bytes& attributes = {}, const std::vector<ContainedItem>& contents = {}) {
		return {std::move(name), [=](OtbmBuilder& map) { map.item(id, attributes, contents).item(kSign); }};
	}

	std::vector<Fixture> fixtures() {
		return {
			oneItem("keyhole", kClosedDoor, U16Attribute(kKeyhole, 3301)),
			oneItem(
				"keyhole and quest door",
				kClosedDoor,
				Attributes({U16Attribute(kKeyhole, 0), U16Attribute(kDoorQuest, 311), U16Attribute(kDoorQuestValue, 1)})
			),
			oneItem("quest door", kClosedDoor, Attributes({U16Attribute(kDoorQuest, 311), U16Attribute(kDoorQuestValue, 0)})),
			oneItem("quest door without value", kClosedDoor, U16Attribute(kDoorQuest, 0xFFFF)),
			oneItem("level door", kClosedDoor, U16Attribute(kDoorLevel, 25)),
			oneItem("quest chest", kChest, U16Attribute(kChestQuest, 253)),
			oneItem("key with a text", kKey, Attributes({U16Attribute(kKeyNumber, 4501), TextAttribute(kText, "back door")})),

			oneItem("chest", kChest, U16Attribute(kActionId, 2000), fifteenCoins()),
			oneItem("box", kBox, {}, fifteenCoins()),
			oneItem("dead human", kDeadHuman, {}, twoLevels()),
			oneItem("chest in a chest", kChest, U16Attribute(kChestQuest, 7), {{kChest, U16Attribute(kUniqueId, 8), fifteenCoins()}}),
			groundItem("hole with contents", kSmallHole, {}, fifteenCoins()),
			groundItem("loose board with contents", kLooseBoard, U16Attribute(kActionId, 1000), twoLevels()),
			oneItem("bag", kBag, {}, twoLevels()),
			oneItem(
				"contents of an item that is not in the list",
				kChest,
				{},
				{{kNotInTheList, U8Attribute(kCount, 3), {{kCoin, U8Attribute(kCount, 3)}}}}
			),
			oneItem(
				"door and locker with contents",
				kLocker,
				U16Attribute(kDepot, 3),
				{{kClosedDoor, U8Attribute(kHouseDoor, 2), {{kSign}}}}
			),

			oneItem("vial without count", kVial),
			oneItem("empty vial", kVial, U8Attribute(kCount, 0)),
			oneItem("vial of water", kVial, U8Attribute(kCount, 1)),
			oneItem("pool", kPool, U8Attribute(kCount, 5)),
			oneItem("pool without count", kPool, U16Attribute(kActionId, 77)),
			oneItem("coins", kCoin, U8Attribute(kCount, 100)),
			oneItem("coins without count", kCoin),
			{"coins as a bare id", [](OtbmBuilder& map) { map.inlineItem(kGrass).inlineItem(kCoin); }},
			oneItem("rune", kRune, U8Attribute(kCount, 2)),
			oneItem("rune with action id", kRune, Attributes({U8Attribute(kCount, 2), U16Attribute(kActionId, 5)})),

			oneItem("teleport", kForcefield, PositionAttribute(kTarget, {32000, 31000, 9})),
			oneItem("teleport to 0,0,0", kForcefield, PositionAttribute(kTarget, {0, 0, 0})),
			oneItem("teleport without target", kForcefield),
			{"ground that could teleport", [](OtbmBuilder& map) { map.inlineItem(kHoleToElsewhere); }},
			groundItem("ground that teleports", kHoleToElsewhere, PositionAttribute(kTarget, {253, 254, 7})),
			oneItem("target on a sign", kSign, Attributes({PositionAttribute(kTarget, {1, 2, 3}), U16Attribute(kUniqueId, 900)})),

			oneItem("depot", kLocker, U16Attribute(kDepot, 11)),
			oneItem("depot number too large for the editor", kLocker, Attributes({U16Attribute(kDepot, 700), U16Attribute(kActionId, 6)})),
			oneItem("depot number on a door", kClosedDoor, Attributes({U16Attribute(kDepot, 11), U8Attribute(kHouseDoor, 4)})),
			oneItem("house door", kClosedDoor, U8Attribute(kHouseDoor, 9)),
			oneItem("house door number on a sign", kSign, U8Attribute(kHouseDoor, 9)),

			oneItem(
				"Latin-1 text",
				kSign,
				Attributes({TextAttribute(kText, "R\xE9sum\xE9\n\xFD\xFE\xFF\r\n"), TextAttribute(kDescription, "\xDCber")})
			),
			{"order of the file",
			 [](OtbmBuilder& map) {
				 map.inlineItem(kGrass).item(kRailing).item(kFloorWithEdge).item(kSign).item(kPool, U8Attribute(kCount, 1));
			 }},
			{"border above another ground", [](OtbmBuilder& map) { map.item(kRailing).item(kGrass).item(kLooseBoard); }},
			{"two grounds", [](OtbmBuilder& map) { map.inlineItem(kGrass).inlineItem(kLooseBoard).item(kSign); }},

			oneItem("unknown attribute", kSign, Attributes({U16Attribute(kActionId, 12), Bytes{kNobodyKnows, 0xFD, 0xFF, 4, 1}})),
			oneItem("unknown attribute, contents", kChest, Bytes{kNobodyKnows, 6, 9}, fifteenCoins()),
			{"item that is not in the list",
			 [](OtbmBuilder& map) { map.inlineItem(kGrass).item(kNotInTheList, U16Attribute(kActionId, 3), fifteenCoins()).item(kSign); }},
			{"bare id that is not in the list",
			 [](OtbmBuilder& map) { map.inlineItem(kNotInTheList).inlineItem(kNotInTheList + 1).item(kSign); }},
			{"contents that cannot be read", [](OtbmBuilder& map) {
				 map.inlineItem(kGrass).item(kBag, {}, {{kCoin}, {0}, {kSign}}).item(kSign).item(kChest, {}, fifteenCoins());
			 }},
		};
	}

	std::string bytesOf(const fs::path& path) {
		std::ifstream file(path, std::ios::binary);
		return {std::istreambuf_iterator<char>(file), {}};
	}

	struct ItemsFixture {
		fs::path root = fs::temp_directory_path() / std::format("rme-tfs-items-{}", CrashMarker::CurrentProcessId());

		ItemsFixture() {
			fs::remove_all(root);
			fs::create_directories(root);
			g_settings.setDefaults();
			// Borders and walls that adapt to their neighbours are another matter.
			g_settings.setInteger(Config::USE_AUTOMAGIC, 0);
			g_item_definitions.clear();
			g_brushes.clear();
			g_materials.clear();

			constexpr uint64_t kOnTop = flagMask(ItemFlag::AlwaysOnBottom);
			defineItem(kGrass, ITEM_GROUP_GROUND);
			defineItem(kFloorWithEdge, ITEM_GROUP_NONE);
			defineItem(kHoleToElsewhere, ITEM_GROUP_GROUND, ITEM_TYPE_TELEPORT);
			defineItem(kClosedDoor, ITEM_GROUP_DOOR, ITEM_TYPE_DOOR, kOnTop, 2);
			defineItem(kForcefield, ITEM_GROUP_TELEPORT, ITEM_TYPE_TELEPORT, kOnTop, 2);
			for (const uint16_t id : {kRailing, kBox, kChest, kDeadHuman, kSign}) {
				defineItem(id, ITEM_GROUP_NONE);
			}
			defineItem(kSmallHole, ITEM_GROUP_GROUND);
			defineItem(kLooseBoard, ITEM_GROUP_GROUND);
			defineItem(kBag, ITEM_GROUP_CONTAINER, ITEM_TYPE_CONTAINER);
			defineItem(kVial, ITEM_GROUP_FLUID);
			defineItem(kPool, ITEM_GROUP_SPLASH, ITEM_TYPE_NONE, kOnTop, 2);
			defineItem(kKey, ITEM_GROUP_KEY, ITEM_TYPE_KEY);
			defineItem(kCoin, ITEM_GROUP_NONE, ITEM_TYPE_NONE, flagMask(ItemFlag::Stackable));
			defineItem(kRune, ITEM_GROUP_RUNE);
			defineItem(kLocker, ITEM_GROUP_CONTAINER, ITEM_TYPE_DEPOT);
			g_item_definitions.MajorVersion = 2;
			g_item_definitions.MinorVersion = 7;

			// Loading a border file marks its items as "bottom", which items.ron does not.
			pugi::xml_document border;
			constexpr std::string_view kBorder = R"(<border id="1"><borderitem edge="n" item="441"/></border>)";
			REQUIRE(border.load_buffer(kBorder.data(), kBorder.size()));
			std::vector<std::string> warnings;
			REQUIRE(g_brushes.unserializeBorder(border.document_element(), warnings));
			REQUIRE(g_item_definitions.get(kFloorWithEdge).hasFlag(ItemFlag::AlwaysOnBottom));
		}
		~ItemsFixture() {
			g_materials.clear();
			g_brushes.clear();
			g_item_definitions.clear();
			std::error_code ec;
			fs::remove_all(root, ec);
		}
		ItemsFixture(const ItemsFixture&) = delete;
		ItemsFixture& operator=(const ItemsFixture&) = delete;

		void load(Map& map, const Bytes& bytes) const {
			const fs::path path = root / "a.otbm";
			std::ofstream(path, std::ios::binary)
				.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
			IOMapOTBM reader(map.getVersion());
			REQUIRE(reader.loadMap(map, FileName(wxString(path.wstring()))));
		}

		Bytes save(Map& map) const {
			const fs::path path = root / "saved.otbm";
			IOMapOTBM writer(map.getVersion());
			REQUIRE(writer.saveMap(map, FileName(wxString(path.wstring()))));
			const std::string text = bytesOf(path);
			return {text.begin(), text.end()};
		}
	};

	MapVersion versionOf(MapDialect dialect) {
		MapVersion version(MAP_OTBM_3, CLIENT_VERSION_800);
		version.items_major = 2;
		version.dialect = dialect;
		return version;
	}

	/// With the file names the editor gives a map without such files.
	OtbmBuilder emptyMap(MapDialect dialect = MapDialect::TfsRust) {
		OtbmBuilder map;
		map.description("").spawnFile("a-spawn.xml").houseFile(dialect == MapDialect::TfsRust ? "a-houses.xml" : "a-house.xml");
		return map;
	}

	Bytes mapWith(const Fixture& fixture, MapPosition place = kPlace, MapDialect dialect = MapDialect::TfsRust) {
		OtbmBuilder map = emptyMap(dialect);
		map.tile(place);
		fixture.build(map);
		return map.bytes();
	}

	/// What differs, or an empty text.
	std::string differences(const Bytes& before, const Bytes& after) {
		const auto found = rme::map_diff::CompareOtbm(before, after);
		if (!found) {
			return found.error();
		}
		std::string text;
		for (const auto& difference : *found) {
			text += std::format("{}: {} -> {}\n", difference.where, difference.before, difference.after);
		}
		return text;
	}

	Position position(MapPosition place) {
		return Position(place.x, place.y, place.z);
	}

	/// A server map in an editor.
	struct OpenMap {
		ItemsFixture& files;
		CopyBuffer copybuffer;
		Editor editor{copybuffer, versionOf(MapDialect::TfsRust)};

		OpenMap(ItemsFixture& files, const Bytes& bytes) : files(files) {
			files.load(editor.map, bytes);
			REQUIRE(editor.map.isTfsRust());
		}

		void select(MapPosition place) {
			editor.selection.start();
			editor.selection.add(editor.map.getTile(position(place)));
			editor.selection.finish();
			REQUIRE(editor.selection.size() == 1);
		}

		std::string changesFrom(const Bytes& expected) {
			return differences(expected, files.save(editor.map));
		}
	};

} // namespace

TEST_CASE("server_items_come_back", "[tfs_rust_items]") {
	const auto all = fixtures();
	const Fixture fixture = GENERATE_REF(from_range(all));
	INFO(fixture.name);
	ItemsFixture files;
	const Bytes before = mapWith(fixture);

	Map map;
	map.convert(versionOf(MapDialect::TfsRust));
	files.load(map, before);
	const Bytes after = files.save(map);
	CHECK(differences(before, after) == "");

	Map again;
	again.convert(versionOf(MapDialect::TfsRust));
	files.load(again, after);
	CHECK(files.save(again) == after);
}

TEST_CASE("copy_keeps_everything", "[tfs_rust_items]") {
	const auto all = fixtures();
	const Fixture fixture = GENERATE_REF(from_range(all));
	INFO(fixture.name);
	ItemsFixture files;
	const Bytes before = mapWith(fixture);
	constexpr MapPosition kElsewhere{103, 105, 7};
	const Bytes elsewhere = mapWith(fixture, kElsewhere);
	OpenMap open(files, before);
	Editor& editor = open.editor;

	SECTION("copy of the tile") {
		auto copy = editor.map.getTile(position(kPlace))->deepCopy();
		copy = TileOperations::deepCopy(copy.get(), editor.map);
		static_cast<void>(editor.map.setTile(position(kPlace), std::move(copy)));
		CHECK(open.changesFrom(before) == "");
	}
	SECTION("select") {
		open.select(kPlace);
		CHECK(open.changesFrom(before) == "");
		editor.actionQueue->undo();
		CHECK(open.changesFrom(before) == "");
	}
	SECTION("move") {
		g_settings.setInteger(Config::MERGE_MOVE, GENERATE(0, 1));
		open.select(kPlace);
		SelectionOperations::moveSelection(editor, position(kPlace) - position(kElsewhere));
		CHECK(open.changesFrom(elsewhere) == "");
		editor.actionQueue->undo();
		CHECK(open.changesFrom(before) == "");
		editor.actionQueue->redo();
		CHECK(open.changesFrom(elsewhere) == "");
	}
	SECTION("cut and paste") {
		g_settings.setInteger(Config::MERGE_PASTE, GENERATE(0, 1));
		open.select(kPlace);
		open.copybuffer.cut(editor, 7);
		CHECK(open.changesFrom(emptyMap().bytes()) == "");
		open.copybuffer.paste(editor, position(kElsewhere));
		CHECK(open.changesFrom(elsewhere) == "");
		editor.actionQueue->undo();
		editor.actionQueue->undo();
		CHECK(open.changesFrom(before) == "");
		editor.actionQueue->redo();
		editor.actionQueue->redo();
		CHECK(open.changesFrom(elsewhere) == "");
	}
	SECTION("copy and paste") {
		open.select(kPlace);
		open.copybuffer.copy(editor, 7);
		open.copybuffer.paste(editor, position(kElsewhere));
		OtbmBuilder both = emptyMap();
		both.tile(kPlace);
		fixture.build(both);
		both.tile(kElsewhere);
		fixture.build(both);
		CHECK(open.changesFrom(both.bytes()) == "");
	}
}

TEST_CASE("moved_part_of_a_tile_keeps_its_order", "[tfs_rust_items]") {
	ItemsFixture files;
	OtbmBuilder map = emptyMap();
	map.tile(kPlace).inlineItem(kGrass).item(kRailing).item(kFloorWithEdge).item(kLooseBoard);
	map.tile({101, 100, 7}).inlineItem(kGrass);
	OpenMap open(files, map.bytes());
	Editor& editor = open.editor;

	// Otherwise selecting an edge selects the ground as well.
	g_settings.setInteger(Config::BORDER_IS_GROUND, 0);
	for (size_t i = 0; i < 3; ++i) {
		Tile* tile = editor.map.getTile(position(kPlace));
		editor.selection.start();
		editor.selection.add(tile, tile->items.at(i).get());
		editor.selection.finish();
	}
	SelectionOperations::moveSelection(editor, Position(-1, 0, 0));

	OtbmBuilder moved = emptyMap();
	moved.tile(kPlace).inlineItem(kGrass);
	moved.tile({101, 100, 7}).inlineItem(kGrass).item(kRailing).item(kFloorWithEdge).item(kLooseBoard);
	CHECK(open.changesFrom(moved.bytes()) == "");
}

TEST_CASE("kept_bytes_are_no_invalid_item", "[tfs_rust_items]") {
	ItemsFixture files;
	const Bytes tail{kNobodyKnows, 1, 2, 3};
	OpenMap open(files, mapWith(oneItem("", kSign, Attributes({U16Attribute(kActionId, 12), tail}))));
	Map& map = open.editor.map;
	Item* item = map.getTile(position(kPlace))->items.at(0).get();
	CHECK(item->getActionID() == 12);
	CHECK_FALSE(item->isInvalidOTBMItem());
	CHECK(item->carriesValues());

	// Still editable, and what the editor does not know stays behind what it writes.
	item->setUniqueID(77);
	const Fixture edited = oneItem("", kSign, Attributes({U16Attribute(kActionId, 12), U16Attribute(kUniqueId, 77), tail}));
	CHECK(open.changesFrom(mapWith(edited)) == "");
}

TEST_CASE("text_that_ends_too_early_is_kept", "[tfs_rust_items]") {
	ItemsFixture files;
	const Bytes text{kText, 40, 0, 'a', 0xFE};
	OpenMap open(files, mapWith(oneItem("", kSign, Attributes({U16Attribute(kUniqueId, 257), text}))));
	Map again;
	again.convert(versionOf(MapDialect::TfsRust));
	files.load(again, files.save(open.editor.map));
	const Item* item = again.getTile(position(kPlace))->items.at(0).get();
	CHECK(item->getUniqueID() == 257);
	CHECK(std::ranges::equal(item->getRawTail(), text));
}

TEST_CASE("missing_values_stay_missing_until_set", "[tfs_rust_items]") {
	ItemsFixture files;
	OtbmBuilder map = emptyMap();
	map.tile(kPlace).inlineItem(kGrass).item(kCoin).item(kVial).item(kForcefield);
	OpenMap open(files, map.bytes());
	Tile* tile = open.editor.map.getTile(position(kPlace));
	Item* coin = tile->items.at(0).get();
	Item* vial = tile->items.at(1).get();
	Teleport* teleport = tile->items.at(2)->asTeleport();
	REQUIRE(teleport);
	// The server takes a stack without count as one piece.
	CHECK(coin->getSubtype() == 1);

	// OK in the properties window sets everything, also what was not touched.
	PropertyApplier::applyItemProperties(coin, coin->getCount(), 0, 0, 0);
	PropertyApplier::applyTeleportProperties(teleport, teleport->getDestination());
	CHECK(open.changesFrom(map.bytes()) == "");

	coin->setSubtype(1);
	vial->setSubtype(0);
	teleport->setDestination(Position(5, 6, 7));
	OtbmBuilder set = emptyMap();
	set.tile(kPlace).inlineItem(kGrass);
	set.item(kCoin, U8Attribute(kCount, 1)).item(kVial, U8Attribute(kCount, 0)).item(kForcefield, PositionAttribute(kTarget, {5, 6, 7}));
	CHECK(open.changesFrom(set.bytes()) == "");
}

TEST_CASE("values_have_names", "[tfs_rust_items]") {
	ItemsFixture files;
	Bytes attributes;
	for (uint8_t number = kKeyNumber; number <= kChestQuest; ++number) {
		const Bytes one = U16Attribute(number, number * 100);
		attributes.insert(attributes.end(), one.begin(), one.end());
	}
	OpenMap open(files, mapWith(oneItem("", kClosedDoor, attributes)));
	const Item* item = open.editor.map.getTile(position(kPlace))->items.at(0).get();
	for (const auto& [name, value] : std::initializer_list<std::pair<const char*, int32_t>>{
			 {"keynumber", 2300},
			 {"keyholenumber", 2400},
			 {"doorquestnumber", 2500},
			 {"doorquestvalue", 2600},
			 {"doorlevel", 2700},
			 {"chestquestnumber", 2800},
		 }) {
		INFO(name);
		const int32_t* stored = item->getIntegerAttribute(name);
		REQUIRE(stored);
		CHECK(*stored == value);
	}
}

TEST_CASE("items_that_carry_values", "[tfs_rust_items]") {
	ItemsFixture files;
	const auto create = [](uint16_t id) { return Item::Create(id); };
	for (const uint16_t id : {kGrass, kClosedDoor, kLocker, kForcefield, kBag, kSign}) {
		INFO(id);
		CHECK_FALSE(create(id)->carriesValues());
	}
	const auto door = create(kClosedDoor);
	door->asDoor()->setDoorID(4);
	CHECK(door->carriesValues());
	const auto depot = create(kLocker);
	depot->asDepot()->setDepotID(4);
	CHECK(depot->carriesValues());
	const auto teleport = create(kForcefield);
	teleport->asTeleport()->setDestination(Position(0, 0, 0));
	CHECK(teleport->carriesValues());
	const auto bag = create(kBag);
	bag->asContainer()->getVector().push_back(create(kSign));
	CHECK(bag->carriesValues());
	const auto sign = create(kSign);
	sign->setActionID(1);
	CHECK(sign->carriesValues());
}

TEST_CASE("standard_map_is_unchanged", "[tfs_rust_items]") {
	ItemsFixture files;
	OtbmBuilder before = emptyMap(MapDialect::Standard);
	OtbmBuilder expected = emptyMap(MapDialect::Standard);
	uint16_t x = 100;
	const auto tile = [&](const auto& build, const auto& build_expected) {
		build(before.tile({x, 100, 7}));
		build_expected(expected.tile({x, 100, 7}));
		++x;
	};
	const Bytes action = U16Attribute(kActionId, 9);

	// The reader stops at 24, but attributes with a known length are stepped over.
	tile(
		[&](OtbmBuilder& map) { map.item(kClosedDoor, Attributes({action, U16Attribute(kKeyhole, 3301), U16Attribute(kUniqueId, 4)})); },
		[&](OtbmBuilder& map) { map.item(kClosedDoor, action); }
	);
	tile(
		[&](OtbmBuilder& map) { map.item(kSign, Attributes({U16Attribute(kDepot, 7), action})); },
		[&](OtbmBuilder& map) { map.item(kSign, action); }
	);
	// Only containers have contents.
	tile(
		[&](OtbmBuilder& map) { map.item(kChest, {}, fifteenCoins()).item(kBag, {}, fifteenCoins()); },
		[&](OtbmBuilder& map) { map.item(kChest).item(kBag, {}, fifteenCoins()); }
	);
	tile(
		[&](OtbmBuilder& map) { map.item(kForcefield).item(kVial); },
		[&](OtbmBuilder& map) { map.item(kForcefield, PositionAttribute(kTarget, {0, 0, 0})).item(kVial, U8Attribute(kCount, 0)); }
	);
	// Items are sorted, and a second ground takes the place of the first.
	tile(
		[&](OtbmBuilder& map) { map.inlineItem(kGrass).item(kRailing).item(kFloorWithEdge); },
		[&](OtbmBuilder& map) { map.inlineItem(kGrass).item(kFloorWithEdge).item(kRailing); }
	);
	tile([&](OtbmBuilder& map) { map.inlineItem(kGrass).inlineItem(kLooseBoard); }, [&](OtbmBuilder& map) { map.inlineItem(kLooseBoard); });
	tile(
		[&](OtbmBuilder& map) { map.item(kHoleToElsewhere, PositionAttribute(kTarget, {1, 1, 1})); },
		[&](OtbmBuilder& map) { map.inlineItem(kHoleToElsewhere); }
	);

	Map map;
	map.convert(versionOf(MapDialect::Standard));
	files.load(map, before.bytes());
	CHECK(differences(expected.bytes(), files.save(map)) == "");
}

TEST_CASE("damaged_container_leaves_the_next_items_alone", "[tfs_rust_items]") {
	ItemsFixture files;
	const Bytes before = mapWith(
		{"", [](OtbmBuilder& map) { map.inlineItem(kGrass).item(kBag, {}, {{kCoin, U8Attribute(kCount, 4)}, {0}}).item(kSign); }},
		kPlace,
		MapDialect::Standard
	);
	Map map;
	map.convert(versionOf(MapDialect::Standard));
	files.load(map, before);
	const Tile* tile = map.getTile(position(kPlace));
	REQUIRE(tile->items.size() == 2);
	CHECK(tile->items[0]->isInvalidOTBMItem());
	CHECK(tile->items[1]->getID() == kSign);
	CHECK(differences(before, files.save(map)) == "");
}
