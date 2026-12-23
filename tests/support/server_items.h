#ifndef RME_TESTS_SUPPORT_SERVER_ITEMS_H_
#define RME_TESTS_SUPPORT_SERVER_ITEMS_H_

#include "app/settings.h"
#include "brushes/brush.h"
#include "editor/persistence/crash_marker.h"
#include "game/materials.h"
#include "io/iomap_otbm.h"
#include "item_definitions/core/item_definition_store.h"
#include "map/map.h"
#include "ext/pugixml.hpp"
#include "map_diff/otbm_meaning.h"
#include "support/otbm_builder.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Items a TFS-RUST map can hold, one small tile for every case, and helpers to load, save and compare such maps.
namespace rme::test {

	inline constexpr MapPosition kPlace{100, 100, 7};

	inline constexpr uint16_t kGrass = 100;
	inline constexpr uint16_t kFloorWithEdge = 441;
	inline constexpr uint16_t kHoleToElsewhere = 516;
	inline constexpr uint16_t kClosedDoor = 1628;
	inline constexpr uint16_t kForcefield = 1949;
	inline constexpr uint16_t kRailing = 2156;
	inline constexpr uint16_t kBox = 2543;
	inline constexpr uint16_t kChest = 2546;
	inline constexpr uint16_t kDeadHuman = 2550;
	inline constexpr uint16_t kSmallHole = 2555;
	inline constexpr uint16_t kLooseBoard = 2556;
	inline constexpr uint16_t kSign = 2811;
	inline constexpr uint16_t kBag = 2853;
	inline constexpr uint16_t kVial = 2874;
	inline constexpr uint16_t kPool = 2886;
	inline constexpr uint16_t kKey = 2970;
	inline constexpr uint16_t kCoin = 3031;
	inline constexpr uint16_t kRune = 3155;
	inline constexpr uint16_t kLocker = 3497;
	inline constexpr uint16_t kNotInTheList = 4786;

	inline constexpr uint8_t kActionId = 4;
	inline constexpr uint8_t kUniqueId = 5;
	inline constexpr uint8_t kText = 6;
	inline constexpr uint8_t kDescription = 7;
	inline constexpr uint8_t kTarget = 8;
	inline constexpr uint8_t kDepot = 10;
	inline constexpr uint8_t kHouseDoor = 14;
	inline constexpr uint8_t kCount = 15;
	inline constexpr uint8_t kKeyNumber = 23;
	inline constexpr uint8_t kKeyhole = 24;
	inline constexpr uint8_t kDoorQuest = 25;
	inline constexpr uint8_t kDoorQuestValue = 26;
	inline constexpr uint8_t kDoorLevel = 27;
	inline constexpr uint8_t kChestQuest = 28;
	inline constexpr uint8_t kNobodyKnows = 99;

	inline void defineItem(ServerItemId id, ItemGroup_t group, ItemTypes_t type = ITEM_TYPE_NONE, uint64_t flags = 0, int top_order = 0) {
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

	[[nodiscard]] inline std::vector<ContainedItem> fifteenCoins() {
		std::vector<ContainedItem> coins;
		for (uint8_t count = 1; count <= 15; ++count) {
			coins.push_back({kCoin, U8Attribute(kCount, count)});
		}
		return coins;
	}

	// A chest that holds a bag that holds a sign and a key.
	[[nodiscard]] inline std::vector<ContainedItem> twoLevels() {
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

	[[nodiscard]] inline Fixture
	oneItem(std::string name, uint16_t id, const Bytes& attributes = {}, const std::vector<ContainedItem>& contents = {}) {
		return {std::move(name), [=](OtbmBuilder& map) { map.inlineItem(kGrass).item(id, attributes, contents); }};
	}

	[[nodiscard]] inline Fixture
	groundItem(std::string name, uint16_t id, const Bytes& attributes = {}, const std::vector<ContainedItem>& contents = {}) {
		return {std::move(name), [=](OtbmBuilder& map) { map.item(id, attributes, contents).item(kSign); }};
	}

	[[nodiscard]] inline std::vector<Fixture> fixtures() {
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
				Attributes(
					{TextAttribute(kText, "R\xE9sum\xE9\n\xFD\xFE\xFF\r\n"),
					 TextAttribute(
						 kDescription,
						 "\xDC"
						 "ber"
					 )}
				)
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

	[[nodiscard]] inline std::string bytesOf(const std::filesystem::path& path) {
		std::ifstream file(path, std::ios::binary);
		return {std::istreambuf_iterator<char>(file), {}};
	}

	struct ItemsFixture {
		std::filesystem::path root
			= std::filesystem::temp_directory_path() / std::format("rme-tfs-items-{}", CrashMarker::CurrentProcessId());

		ItemsFixture() {
			std::filesystem::remove_all(root);
			std::filesystem::create_directories(root);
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
		/// For tests that save through the editor: its crash marker stays out of the real user folder.
		void keepMarkersHere() const {
			g_settings.setInteger(Config::INDIRECTORY_INSTALLATION, 1);
			g_settings.setString(Config::DATA_DIRECTORY, (root / "").string());
		}
		~ItemsFixture() {
			g_materials.clear();
			g_brushes.clear();
			g_item_definitions.clear();
			std::error_code ec;
			std::filesystem::remove_all(root, ec);
		}
		ItemsFixture(const ItemsFixture&) = delete;
		ItemsFixture& operator=(const ItemsFixture&) = delete;

		void load(Map& map, const Bytes& bytes) const {
			const std::filesystem::path path = root / "a.otbm";
			std::ofstream(path, std::ios::binary)
				.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
			IOMapOTBM reader(map.getVersion());
			REQUIRE(reader.loadMap(map, FileName(wxString(path.wstring()))));
		}

		Bytes save(Map& map) const {
			const std::filesystem::path path = root / "saved.otbm";
			IOMapOTBM writer(map.getVersion());
			REQUIRE(writer.saveMap(map, FileName(wxString(path.wstring()))));
			const std::string text = bytesOf(path);
			return {text.begin(), text.end()};
		}
	};

	[[nodiscard]] inline MapVersion versionOf(MapDialect dialect) {
		MapVersion version(MAP_OTBM_3, CLIENT_VERSION_800);
		version.items_major = 2;
		version.dialect = dialect;
		return version;
	}

	/// With the file names the editor gives a map without such files.
	[[nodiscard]] inline OtbmBuilder emptyMap(MapDialect dialect = MapDialect::TfsRust) {
		OtbmBuilder map;
		map.description("").spawnFile("a-spawn.xml").houseFile(dialect == MapDialect::TfsRust ? "a-houses.xml" : "a-house.xml");
		return map;
	}

	[[nodiscard]] inline Bytes mapWith(const Fixture& fixture, MapPosition place = kPlace, MapDialect dialect = MapDialect::TfsRust) {
		OtbmBuilder map = emptyMap(dialect);
		map.tile(place);
		fixture.build(map);
		return map.bytes();
	}

	/// What differs, or an empty text.
	[[nodiscard]] inline std::string differences(const Bytes& before, const Bytes& after) {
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

	[[nodiscard]] inline Position position(MapPosition place) {
		return Position(place.x, place.y, place.z);
	}

} // namespace rme::test

#endif // RME_TESTS_SUPPORT_SERVER_ITEMS_H_
