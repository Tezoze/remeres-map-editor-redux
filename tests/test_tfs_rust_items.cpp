#include "app/application.h"
#include "app/settings.h"
#include "editor/action_queue.h"
#include "editor/copybuffer.h"
#include "editor/editor.h"
#include "editor/operations/selection_operations.h"
#include "game/complexitem.h"
#include "io/iomap_otbm.h"
#include "item_definitions/core/item_definition_store.h"
#include "map/map.h"
#include "map/tile.h"
#include "map/tile_operations.h"
#include "ui/properties/property_applier.h"
#include "support/server_items.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>

#include <algorithm>
#include <memory>
#include <string>
#include <string_view>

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
