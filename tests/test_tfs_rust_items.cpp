#include "app/application.h"
#include "app/settings.h"
#include "editor/action_queue.h"
#include "editor/copybuffer.h"
#include "editor/editor.h"
#include "editor/operations/search_query.h"
#include "editor/operations/selection_operations.h"
#include "game/complexitem.h"
#include "game/server_numbers.h"
#include "io/iomap_otbm.h"
#include "item_definitions/core/item_definition_store.h"
#include "lua/lua_api_item.h"
#include "map/map.h"
#include "map/tile.h"
#include "map/tile_operations.h"
#include "rendering/utilities/pattern_calculator.h"
#include "rendering/utilities/tile_describer.h"
#include "ui/dialog_helper.h"
#include "ui/properties/property_applier.h"
#include "ui/tile_properties/panel_editor.h"
#include "util/nvg_utils.h"
#include "support/dialog_answers.h"
#include "support/server_items.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>

#include <algorithm>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

Application& wxGetApp() {
	static Application* application = nullptr;
	return *application;
}

void Application::Unload() {}

using namespace rme::test;

namespace {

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

TEST_CASE("set_values_replace_kept_bytes", "[tfs_rust_items]") {
	ItemsFixture files;
	const Bytes unknown{kNobodyKnows, kDepot, 2, 3};
	const Bytes action = U16Attribute(kActionId, 12);
	const auto load
		= [&](uint16_t id, const Bytes& attributes) { return std::make_unique<OpenMap>(files, mapWith(oneItem("", id, attributes))); };
	const auto itemOf = [](OpenMap& open) { return open.editor.map.getTile(position(kPlace))->items.at(0).get(); };
	const auto becomes = [&](OpenMap& open, uint16_t id) {
		Item* changed = TileOperations::transformItem(itemOf(open), id, open.editor.map.getTile(position(kPlace)));
		REQUIRE(changed);
		return changed;
	};
	const auto isSaved
		= [&](OpenMap& open, uint16_t id, const Bytes& attributes) { CHECK(open.changesFrom(mapWith(oneItem("", id, attributes))) == ""); };

	SECTION("depot number the editor could not hold") {
		const auto open = load(kLocker, Attributes({U16Attribute(kDepot, 700), action, U8Attribute(kHouseDoor, 9), unknown}));
		itemOf(*open)->asDepot()->setDepotID(5);
		// The other kept bytes stay.
		isSaved(*open, kLocker, Attributes({action, U16Attribute(kDepot, 5), U8Attribute(kHouseDoor, 9), unknown}));
	}
	SECTION("sign that becomes a locker") {
		const auto open = load(kSign, U16Attribute(kDepot, 7));
		Item* locker = becomes(*open, kLocker);
		isSaved(*open, kLocker, U16Attribute(kDepot, 7));
		locker->asDepot()->setDepotID(5);
		isSaved(*open, kLocker, U16Attribute(kDepot, 5));
	}
	SECTION("sign that becomes a door") {
		const auto open = load(kSign, U8Attribute(kHouseDoor, 9));
		becomes(*open, kClosedDoor)->asDoor()->setDoorID(4);
		isSaved(*open, kClosedDoor, U8Attribute(kHouseDoor, 4));
	}
	SECTION("sign that becomes a teleport") {
		const auto open = load(kSign, PositionAttribute(kTarget, {1, 2, 3}));
		becomes(*open, kForcefield)->asTeleport()->setDestination(Position(5, 6, 7));
		isSaved(*open, kForcefield, PositionAttribute(kTarget, {5, 6, 7}));
	}
	SECTION("sign that becomes coins") {
		const auto open = load(kSign, U8Attribute(kCount, 9));
		becomes(*open, kCoin)->setSubtype(3);
		isSaved(*open, kCoin, U8Attribute(kCount, 3));
	}
	SECTION("cleared numbers do not bring the kept bytes back") {
		const auto depot = load(kLocker, Attributes({U16Attribute(kDepot, 700), action, U8Attribute(kHouseDoor, 9), unknown}));
		itemOf(*depot)->asDepot()->setDepotID(0);
		isSaved(*depot, kLocker, Attributes({U16Attribute(kDepot, 700), action, U8Attribute(kHouseDoor, 9), unknown}));
		itemOf(*depot)->asDepot()->setDepotID(5);
		itemOf(*depot)->asDepot()->setDepotID(0);
		isSaved(*depot, kLocker, Attributes({action, U8Attribute(kHouseDoor, 9), unknown}));

		const auto open = load(kSign, U8Attribute(kHouseDoor, 9));
		Door* door = becomes(*open, kClosedDoor)->asDoor();
		door->setDoorID(4);
		door->setDoorID(0);
		isSaved(*open, kClosedDoor, {});
		CHECK_FALSE(door->carriesValues());
	}
	SECTION("the last of two depot numbers counts") {
		const Bytes small = U16Attribute(kDepot, 5);
		const Bytes large = U16Attribute(kDepot, 700);
		isSaved(*load(kLocker, Attributes({small, large})), kLocker, large);
		isSaved(*load(kLocker, Attributes({large, small})), kLocker, small);
	}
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

TEST_CASE("zero_erases_value", "[tfs_rust_items]") {
	ItemsFixture files;
	const Bytes quest = Attributes({U16Attribute(kKeyhole, 0), U16Attribute(kDoorQuest, 311)});
	OpenMap open(files, mapWith(oneItem("", kClosedDoor, quest)));
	Item* door = open.editor.map.getTile(position(kPlace))->items.at(0).get();
	const auto is_saved = [&](const Bytes& attributes) { CHECK(open.changesFrom(mapWith(oneItem("", kClosedDoor, attributes))) == ""); };

	// OK in the window sets every number it shows, also those the user did not touch.
	PropertyApplier::applyValue(door, Item::ATTR_KEYHOLE_NUMBER, 0);
	PropertyApplier::applyValue(door, Item::ATTR_DOOR_LEVEL, 0);
	PropertyApplier::applyValue(door, Item::ATTR_DOOR_QUEST_NUMBER, 311);
	is_saved(quest);

	PropertyApplier::applyValue(door, Item::ATTR_DOOR_LEVEL, 0xFFFF);
	is_saved(Attributes({quest, U16Attribute(kDoorLevel, 0xFFFF)}));
	PropertyApplier::applyValue(door, Item::ATTR_DOOR_LEVEL, 0);
	PropertyApplier::applyValue(door, Item::ATTR_DOOR_QUEST_NUMBER, 0);
	is_saved(U16Attribute(kKeyhole, 0));
	CHECK_FALSE(door->hasIntegerAttribute(Item::ATTR_DOOR_LEVEL));
}

TEST_CASE("value_change_is_undoable", "[tfs_rust_items]") {
	ItemsFixture files;
	const Bytes before = mapWith(oneItem("", kClosedDoor, U16Attribute(kDoorLevel, 25)));
	const Bytes after = mapWith(oneItem("", kClosedDoor, U16Attribute(kDoorLevel, 30)));
	OpenMap open(files, before);
	Editor& editor = open.editor;
	Tile* tile = editor.map.getTile(position(kPlace));

	ChangeItemOfTile(editor, *tile, *tile->items.at(0), [](Item& door) {
		PropertyApplier::applyValue(&door, Item::ATTR_DOOR_LEVEL, 30);
	});
	CHECK(open.changesFrom(after) == "");
	editor.actionQueue->undo();
	CHECK(open.changesFrom(before) == "");
	editor.actionQueue->redo();
	CHECK(open.changesFrom(after) == "");
}

TEST_CASE("door_with_keyhole_is_locked", "[tfs_rust_items]") {
	const ItemsFixture files;
	const auto locked = [](const std::string& key, int value) {
		const auto door = Item::Create(kClosedDoor);
		door->setAttribute(key, value);
		return door->isLocked();
	};
	CHECK_FALSE(Item::Create(kClosedDoor)->isLocked());
	CHECK(locked(Item::ATTR_KEYHOLE_NUMBER, 4501));
	CHECK(locked(Item::ATTR_DOOR_LEVEL, 25));
	CHECK(locked(Item::ATTR_DOOR_QUEST_NUMBER, 311));
	CHECK_FALSE(locked(Item::ATTR_KEYHOLE_NUMBER, 0));
	CHECK_FALSE(locked(Item::ATTR_CHEST_QUEST_NUMBER, 94));
}

TEST_CASE("windows_offer_the_numbers_an_item_can_use", "[tfs_rust_items]") {
	using enum ServerNumber;
	using Numbers = std::vector<ServerNumber>;
	ItemsFixture files;
	const auto offered = [&](uint16_t id, const Bytes& attributes = {}, const std::vector<ContainedItem>& contents = {}) {
		OpenMap open(files, mapWith(oneItem("", id, attributes, contents)));
		return OfferedServerNumbers(*open.editor.map.getTile(position(kPlace))->items.at(0));
	};
	const Numbers door{KeyholeNumber, DoorLevel, QuestNumber, QuestValue};
	CHECK(offered(kClosedDoor) == door);
	CHECK(offered(kKey) == Numbers{KeyNumber});
	CHECK(offered(kBag) == Numbers{ChestQuestNumber});
	CHECK(offered(kChest, {}, fifteenCoins()) == Numbers{ChestQuestNumber});
	CHECK(offered(kClosedDoor, {}, fifteenCoins()) == Numbers{KeyholeNumber, DoorLevel, QuestNumber, QuestValue, ChestQuestNumber});
	CHECK(offered(kChest) == Numbers{});
	CHECK(offered(kSign) == Numbers{});
	CHECK(offered(kSign, U16Attribute(kKeyNumber, 0)) == Numbers{KeyNumber});
	for (size_t number = 0; number < kServerNumberCount; ++number) {
		const ServerNumberInfo& info = InfoOf(static_cast<ServerNumber>(number));
		REQUIRE(info.key);
		CHECK(offered(kSign).empty());
		const auto sign = Item::Create(kSign);
		sign->setAttribute(*info.key, 7);
		CHECK(OfferedServerNumbers(*sign) == Numbers{static_cast<ServerNumber>(number)});
	}
}

TEST_CASE("numbers_are_shown_by_name", "[tfs_rust_items]") {
	ItemsFixture files;
	const auto shown = [&](const Bytes& attributes, MapDialect dialect = MapDialect::TfsRust) {
		OpenMap open(files, mapWith(oneItem("", kClosedDoor, attributes)));
		const std::string text = TileDescriber::GetDescription(open.editor.map.getTile(position(kPlace)), true, true, dialect);
		const std::string item = std::format("Item \"item {}\" id:{} cid:{}", kClosedDoor, kClosedDoor, kClosedDoor);
		REQUIRE(text.starts_with(item));
		return text.substr(item.size());
	};
	CHECK(shown({}) == "");
	CHECK(shown(U16Attribute(kKeyhole, 4501)) == " Keyhole 4501");
	CHECK(shown(U16Attribute(kDoorLevel, 25)) == " Level 25");
	CHECK(shown(Attributes({U16Attribute(kDoorQuest, 311), U16Attribute(kDoorQuestValue, 1)})) == " Quest 311, value 1");
	CHECK(shown(U16Attribute(kDoorQuest, 205)) == " Quest 205");
	CHECK(shown(U16Attribute(kDoorQuestValue, 2)) == " Quest 0, value 2");
	CHECK(shown(Attributes({U16Attribute(kKeyNumber, 30), U16Attribute(kKeyhole, 0), U16Attribute(kChestQuest, 94)}))
		  == " Key 30, Keyhole 0, Chest quest 94");
	CHECK(shown(U16Attribute(kDoorLevel, 25), MapDialect::Standard) == "");
}

TEST_CASE("slots_for_contents_beyond_the_volume", "[tfs_rust_items]") {
	ItemsFixture files;
	const auto slots = [&](uint16_t id, const std::vector<ContainedItem>& contents) {
		OpenMap open(files, mapWith(oneItem("", id, {}, contents)));
		return open.editor.map.getTile(position(kPlace))->items.at(0)->asContainer()->getSlotCount();
	};
	CHECK(slots(kBag, {}) == 8);
	CHECK(slots(kBag, fifteenCoins()) == 15);
	CHECK(slots(kChest, fifteenCoins()) == 15);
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

TEST_CASE("items_saved_as_read_cannot_be_edited", "[tfs_rust_items]") {
	ItemsFixture files;
	const Bytes action = U16Attribute(kActionId, 3);
	const auto check = [&](MapDialect dialect, const Fixture& fixture, bool locked) {
		const Bytes before = mapWith(fixture, kPlace, dialect);
		Map map;
		map.convert(versionOf(dialect));
		files.load(map, before);
		Item* item = map.getTile(position(kPlace))->items.back().get();
		CHECK(item->isSavedAsRead() == locked);

		sol::state lua;
		LuaAPI::registerItem(lua);
		lua["item"] = item;
		const auto result = lua.safe_script("item.actionId = 9", sol::script_pass_on_error);
		CHECK(result.valid() == !locked);
		CHECK((item->getActionID() == 9) == !locked);
		CHECK((differences(before, files.save(map)) == "") == locked);
	};
	const Fixture bare{"", [](OtbmBuilder& map) { map.inlineItem(kGrass).inlineItem(kNotInTheList); }};
	const Fixture damaged{"", [](OtbmBuilder& map) { map.inlineItem(kGrass).item(kBag, {}, {{0}}); }};
	for (const MapDialect dialect : {MapDialect::TfsRust, MapDialect::Standard}) {
		check(dialect, oneItem("", kNotInTheList, action), true);
		check(dialect, damaged, true);
		check(dialect, oneItem("", kBag, action), false);
	}
	check(MapDialect::Standard, bare, true);
	// Its id is all it has, so there are no bytes to keep.
	check(MapDialect::TfsRust, bare, false);
}

TEST_CASE("properties_say_why_an_item_is_locked", "[tfs_rust_items]") {
	ItemsFixture files;
	OpenMap open(files, mapWith(oneItem("", kNotInTheList, U16Attribute(kActionId, 3))));
	const DialogAnswers dialogs(wxID_OK);
	DialogHelper::OpenProperties(open.editor, open.editor.map.getTile(position(kPlace)));
	REQUIRE(dialogs.messages.size() == 1);
	CHECK(dialogs.messages[0] == kSavedAsReadNote);
	CHECK_FALSE(open.editor.actionQueue->canUndo());
}

TEST_CASE("liquids_are_drawn_in_the_colours_of_the_server", "[tfs_rust_items]") {
	const ItemsFixture files;
	GameSprite picture;
	picture.pattern_x = 4;
	picture.pattern_y = 2;
	const auto blood = Item::Create(kPool, 5);
	const auto check = [&](int x, int y, uint8_t slot) {
		const auto definition = g_item_definitions.get(kPool);
		const SpritePatterns drawn = PatternCalculator::Calculate(&picture, definition, blood.get(), nullptr, position(kPlace));
		CHECK(drawn.x == x);
		CHECK(drawn.y == y);
		CHECK(NvgUtils::GetPatternSlot(definition, false, uint16_t{5}).index == slot);
	};

	g_item_definitions.setDialect(MapDialect::TfsRust);
	check(2, 0, 2);
	g_item_definitions.clear();
	defineItem(kPool, ITEM_GROUP_SPLASH);
	CHECK(g_item_definitions.dialect() == MapDialect::Standard);
	check(1, 1, 5);
}

TEST_CASE("search_shows_readable_texts", "[tfs_rust_items]") {
	const ItemsFixture files;
	const auto found_text = [&](MapDialect dialect, std::string_view text) {
		Map map;
		map.convert(versionOf(dialect));
		files.load(map, mapWith(oneItem("", kSign, TextAttribute(kText, text)), kPlace, dialect));
		SearchQuery query;
		query.categories = SearchCategory::Writeable;
		query.progress_callback = [](float, std::string_view) {};
		const auto groups = SearchEngine::Execute(map, query);
		REQUIRE(groups.size() == 1);
		REQUIRE(groups[0].children.size() == 1);
		return groups[0].children[0].text;
	};
	CHECK(found_text(MapDialect::TfsRust, "caf\xE9") == "caf\xC3\xA9");
	CHECK(found_text(MapDialect::Standard, "caf\xC3\xA9") == "caf\xC3\xA9");
}

TEST_CASE("search_finds_keyhole_number", "[tfs_rust_items]") {
	const ItemsFixture files;
	const auto found = [&](const Fixture& fixture, SearchCategory category, MapDialect dialect = MapDialect::TfsRust) {
		Map map;
		map.convert(versionOf(dialect));
		files.load(map, mapWith(fixture, kPlace, dialect));
		SearchQuery query;
		query.categories = category;
		query.progress_callback = [](float, std::string_view) {};
		std::vector<std::string> numbers;
		for (const auto& group : SearchEngine::Execute(map, query)) {
			for (const auto& child : group.children) {
				numbers.push_back(child.server_numbers);
			}
		}
		return numbers;
	};
	using Texts = std::vector<std::string>;
	const Fixture door = oneItem("", kClosedDoor, U16Attribute(kKeyhole, 4501));
	CHECK(found(door, SearchCategory::ServerNumber) == Texts{"Keyhole 4501"});
	CHECK(found(door, SearchCategory::Everything) == Texts{"Keyhole 4501"});
	CHECK(found(door, SearchCategory::ActionID) == Texts{});
	CHECK(found(door, SearchCategory::Everything, MapDialect::Standard) == Texts{});
	CHECK(found(oneItem("", kBag, U16Attribute(kChestQuest, 94)), SearchCategory::ServerNumber) == Texts{"Chest quest 94"});
	CHECK(found(oneItem("", kBag), SearchCategory::ServerNumber) == Texts{});

	const Fixture key_in_bag = oneItem("", kBag, {}, {{kKey, U16Attribute(kKeyNumber, 4501)}});
	CHECK(found(key_in_bag, SearchCategory::ServerNumber) == Texts{"Key 4501"});
}

TEST_CASE("scripts_read_and_write_texts_as_utf8", "[tfs_rust_items]") {
	const ItemsFixture files;
	const auto item = Item::Create(kSign);
	sol::state lua;
	LuaAPI::registerItem(lua);
	lua["item"] = item.get();

	g_item_definitions.setDialect(MapDialect::TfsRust);
	item->setText("caf\xE9");
	lua.safe_script("seen = item.text; item.text = seen .. ' \xC3\xBC'; item.description = '\xC3\xA0'");
	CHECK(lua.get<std::string>("seen") == "caf\xC3\xA9");
	CHECK(item->getText() == "caf\xE9 \xFC");
	CHECK(item->getDescription() == "\xE0");
	const auto refused = lua.safe_script("item.text = '5 \xE2\x82\xAC'", sol::script_pass_on_error);
	CHECK_FALSE(refused.valid());
	CHECK(item->getText() == "caf\xE9 \xFC");

	// The scripts of other servers see the bytes of the file, as before.
	g_item_definitions.setDialect(MapDialect::Standard);
	lua.safe_script("item.text = item.text");
	CHECK(item->getText() == "caf\xE9 \xFC");
}

// Two copies would own one map of values. Items are copied with deepCopy.
static_assert(!std::is_copy_constructible_v<ItemAttributes> && !std::is_copy_assignable_v<ItemAttributes>);
