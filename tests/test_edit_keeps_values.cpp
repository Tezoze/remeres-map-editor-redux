#include "app/application.h"
#include "app/settings.h"
#include "brushes/brush.h"
#include "brushes/door/door_brush.h"
#include "brushes/flag/flag_brush.h"
#include "brushes/house/house_brush.h"
#include "brushes/managers/brush_manager.h"
#include "brushes/raw/raw_brush.h"
#include "editor/action_queue.h"
#include "editor/copybuffer.h"
#include "editor/editor.h"
#include "editor/operations/clean_operations.h"
#include "editor/operations/draw_operations.h"
#include "editor/operations/selection_operations.h"
#include "editor/operations/unreachable_cleaner.h"
#include "game/complexitem.h"
#include "game/house.h"
#include "map/map.h"
#include "map/map_statistics.h"
#include "map/operations/map_processor.h"
#include "map/tile.h"
#include "map/tile_operations.h"
#include "ui/replace_tool/replacement_engine.h"
#include "ui/tile_properties/panel_editor.h"
#include "support/dialog_answers.h"
#include "support/server_items.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

Application& wxGetApp() {
	static Application* application = nullptr;
	return *application;
}

void Application::Unload() {}

using namespace rme::test;
using Catch::Matchers::ContainsSubstring;

namespace {

	constexpr uint16_t kEarth = 6000;
	constexpr uint16_t kEarthVariant = 6001;
	constexpr uint16_t kSand = 6002;
	constexpr uint16_t kEarthBorder = 6010; // twelve ids, one for each edge
	constexpr uint16_t kStoneHorizontal = 6030;
	constexpr uint16_t kStoneVertical = 6031;
	constexpr uint16_t kStonePole = 6032;
	constexpr uint16_t kStoneDoor = 6033;
	constexpr uint16_t kStoneDoorOpen = 6034;
	constexpr uint16_t kBrickHorizontal = 6040;
	constexpr uint16_t kBrickVertical = 6041;
	constexpr uint16_t kBrickPole = 6042;
	constexpr uint16_t kTable = 6050;
	constexpr uint16_t kCarpet = 6051;
	constexpr uint16_t kFlower = 6052;

	constexpr std::string_view kBorderXml = R"(<border id="60">
		<borderitem edge="n" item="6010"/><borderitem edge="s" item="6011"/><borderitem edge="e" item="6012"/>
		<borderitem edge="w" item="6013"/><borderitem edge="cnw" item="6014"/><borderitem edge="cne" item="6015"/>
		<borderitem edge="csw" item="6016"/><borderitem edge="cse" item="6017"/><borderitem edge="dnw" item="6018"/>
		<borderitem edge="dne" item="6019"/><borderitem edge="dsw" item="6020"/><borderitem edge="dse" item="6021"/>
	</border>)";

	constexpr std::string_view kBrushes = R"(<brushes>
		<brush name="earth" type="ground" lookid="6000" z-order="20">
			<item id="6000" chance="1"/><item id="6001" chance="1"/>
			<border align="outer" id="60"/><border align="inner" to="none" id="60"/>
		</brush>
		<brush name="sand" type="ground" lookid="6002" z-order="10"><item id="6002" chance="1"/></brush>
		<brush name="stone" type="wall" lookid="6030">
			<wall type="horizontal">
				<item id="6030" chance="1"/>
				<door id="6033" type="normal" open="false"/><door id="6034" type="normal" open="true"/>
			</wall>
			<wall type="vertical"><item id="6031" chance="1"/></wall>
			<wall type="pole"><item id="6032" chance="1"/></wall>
		</brush>
		<brush name="brick" type="wall" lookid="6040">
			<wall type="horizontal"><item id="6040" chance="1"/></wall>
			<wall type="vertical"><item id="6041" chance="1"/></wall>
			<wall type="pole"><item id="6042" chance="1"/></wall>
		</brush>
		<brush name="desk" type="table" lookid="6050">
			<table align="north"><item id="6050" chance="1"/></table><table align="alone"><item id="6050" chance="1"/></table>
		</brush>
		<brush name="rug" type="carpet" lookid="6051"><carpet align="center" id="6051"/></brush>
		<brush name="flowers" type="doodad" lookid="6052"><item id="6052" chance="1"/></brush>
	</brushes>)";

	/// Brushes on top of the server items, and one editor.
	struct EditFixture {
		ItemsFixture items;
		struct Brushes {
			Brushes() {
				for (const uint16_t id : {kEarth, kEarthVariant, kSand}) {
					defineItem(id, ITEM_GROUP_GROUND);
				}
				for (uint16_t id = kEarthBorder; id < kEarthBorder + 12; ++id) {
					defineItem(id, ITEM_GROUP_NONE);
				}
				for (const uint16_t id :
					 {kStoneHorizontal, kStoneVertical, kStonePole, kBrickHorizontal, kBrickVertical, kBrickPole, kTable, kCarpet}) {
					defineItem(id, ITEM_GROUP_NONE);
				}
				for (const uint16_t id : {kStoneDoor, kStoneDoorOpen}) {
					defineItem(id, ITEM_GROUP_DOOR, ITEM_TYPE_DOOR);
				}
				defineItem(kFlower, ITEM_GROUP_NONE, ITEM_TYPE_NONE, flagMask(ItemFlag::Moveable));

				std::vector<std::string> warnings;
				pugi::xml_document border;
				REQUIRE(border.load_buffer(kBorderXml.data(), kBorderXml.size()));
				REQUIRE(g_brushes.unserializeBorder(border.document_element(), warnings));
				pugi::xml_document brushes;
				REQUIRE(brushes.load_buffer(kBrushes.data(), kBrushes.size()));
				for (const pugi::xml_node node : brushes.document_element().children("brush")) {
					REQUIRE(g_brushes.unserializeBrush(node, warnings));
				}
				g_brushes.init();
				INFO((warnings.empty() ? "" : warnings.front()));
				REQUIRE(warnings.empty());
			}
			~Brushes() {
				g_brush_manager.Clear();
			}
		} brushes;
		CopyBuffer copybuffer;
		Editor editor;
		Map& map = editor.map;

		explicit EditFixture(MapDialect dialect = MapDialect::TfsRust) : editor(copybuffer, versionOf(dialect)) {
			g_settings.setInteger(Config::USE_AUTOMAGIC, 1);
		}

		/// A tile with these items; the first may be a ground.
		Tile* put(int x, int y, const std::vector<uint16_t>& ids) {
			Tile* tile = map.getOrCreateTile(Position(x, y, 7));
			for (const uint16_t id : ids) {
				tile->addItem(Item::Create(id));
			}
			TileOperations::update(tile);
			return tile;
		}

		void surround(uint16_t ground) {
			for (int x = 99; x <= 101; ++x) {
				for (int y = 99; y <= 101; ++y) {
					if (x != 100 || y != 100) {
						put(x, y, {ground});
					}
				}
			}
		}

		void draw(Brush* brush, bool dodraw = true) {
			REQUIRE(brush);
			g_brush_manager.SelectBrushInternal(brush);
			PositionVector to_draw{Position(100, 100, 7)};
			PositionVector to_border;
			for (int x = 99; x <= 101; ++x) {
				for (int y = 99; y <= 101; ++y) {
					to_border.push_back(Position(x, y, 7));
				}
			}
			DrawOperations::draw(editor, to_draw, to_border, false, dodraw);
		}

		/// The way the map window paints with brushes that make no borders.
		void paint(Brush* brush, bool dodraw = true) {
			REQUIRE(brush);
			g_brush_manager.SelectBrushInternal(brush);
			DrawOperations::draw(editor, PositionVector{Position(100, 100, 7)}, false, dodraw);
		}

		void select(Tile* tile) {
			editor.selection.start();
			editor.selection.add(tile);
			editor.selection.finish();
		}
	};

	std::vector<uint16_t> idsOn(const Tile* tile) {
		std::vector<uint16_t> ids;
		if (tile && tile->ground) {
			ids.push_back(tile->ground->getID());
		}
		if (tile) {
			for (const auto& item : tile->items) {
				ids.push_back(item->getID());
			}
		}
		return ids;
	}

	Item* find(const Tile* tile, uint16_t id) {
		for (const auto& item : tile->items) {
			if (item->getID() == id) {
				return item.get();
			}
		}
		return nullptr;
	}

	Tile* middle(EditFixture& f) {
		return f.map.getTile(100, 100, 7);
	}

	Brush* refreshBrush() {
		Brush* brush = g_brushes.getBrush("Refresh brush (0x20)");
		REQUIRE(brush);
		return brush;
	}

	/// An item the server has and the client does not know, with an action id.
	std::unique_ptr<Item> savedAsRead(EditFixture& f) {
		Map map;
		map.convert(versionOf(MapDialect::TfsRust));
		f.items.load(map, mapWith({"", [](OtbmBuilder& builder) {
									   builder.inlineItem(kGrass).item(kNotInTheList, U16Attribute(kActionId, 3), fifteenCoins());
								   }}));
		return map.getTile(position(kPlace))->items.at(0)->deepCopy();
	}

} // namespace

TEST_CASE("wall_reshape_keeps_numbered_door", "[edit_keeps_values]") {
	const auto dialect = GENERATE(MapDialect::TfsRust, MapDialect::Standard);
	EditFixture f(dialect);
	f.put(100, 99, {kBrickVertical});
	f.put(100, 101, {kBrickVertical});
	Tile* tile = f.put(100, 100, {kStoneDoor});
	Item* door = tile->items.at(0).get();
	SECTION("house number") {
		door->asDoor()->setDoorID(9);
	}
	SECTION("level or keyhole, which only the server reads") {
		door->setRawTail(U16Attribute(kDoorLevel, 25));
	}
	SECTION("action id") {
		door->setActionID(4000);
	}
	TileOperations::wallize(tile, &f.map);
	REQUIRE(tile->items.size() == 1);
	REQUIRE(tile->items.at(0).get() == door);
	CHECK(door->getID() == kStoneDoor);
}

TEST_CASE("wall_reshape_still_replaces_plain_wall", "[edit_keeps_values]") {
	EditFixture f;
	Tile* wall = f.put(100, 100, {kStoneHorizontal});
	TileOperations::wallize(wall, &f.map);
	CHECK(idsOn(wall) == std::vector{kStonePole});

	Tile* door = f.put(105, 100, {kStoneDoor});
	// The editor writes "no action id" as 0.
	door->items.at(0)->setActionID(0);
	TileOperations::wallize(door, &f.map);
	CHECK(idsOn(door) == std::vector{kStonePole});
}

TEST_CASE("wall_brush_keeps_doors_with_values", "[edit_keeps_values]") {
	EditFixture f;
	Tile* tile = f.put(100, 100, {kStoneDoor, kStoneHorizontal});
	tile->items.at(0)->asDoor()->setDoorID(9);
	SECTION("draw over it") {
		f.draw(g_brushes.getBrush("stone"));
	}
	SECTION("erase with it") {
		f.draw(g_brushes.getBrush("stone"), false);
	}
	SECTION("erase with the door tool") {
		tile->items.pop_back();
		f.draw(g_brush_manager.normal_door_brush, false);
	}
	REQUIRE(idsOn(middle(f)) == std::vector{kStoneDoor});
	CHECK(middle(f)->items.at(0)->asDoor()->getDoorID() == 9);
}

TEST_CASE("switching_a_door_keeps_its_number", "[edit_keeps_values]") {
	EditFixture f;
	Tile* tile = f.put(100, 100, {kStoneDoor});
	tile->items.at(0)->asDoor()->setDoorID(9);
	DoorBrush::switchDoor(tile->items.at(0).get());
	CHECK(idsOn(tile) == std::vector{kStoneDoorOpen});
	CHECK(tile->items.at(0)->deepCopy()->asDoor()->getDoorID() == 9);
}

TEST_CASE("borders_stay_on_unknown_ground", "[edit_keeps_values]") {
	const auto dialect = GENERATE(MapDialect::TfsRust, MapDialect::Standard);
	EditFixture f(dialect);
	f.surround(kSand);
	Tile* tile = nullptr;
	SECTION("on the tile") {
		tile = f.put(100, 100, {kGrass, kEarthBorder});
	}
	SECTION("beside it") {
		tile = f.put(100, 100, {kSand, kEarthBorder});
		const auto place = GENERATE(std::pair(99, 99), std::pair(101, 100), std::pair(100, 101));
		f.put(place.first, place.second, {kGrass});
	}
	const auto before = idsOn(tile);
	TileOperations::borderize(tile, &f.map);
	CHECK((idsOn(tile) == before) == (dialect == MapDialect::TfsRust));
}

TEST_CASE("borders_to_nothing_still_work", "[edit_keeps_values]") {
	const bool tile_without_ground = GENERATE(false, true);
	const auto bordered = [&](MapDialect dialect) {
		EditFixture f(dialect);
		Tile* tile = f.put(100, 100, {kEarth});
		f.put(100, 101, {kEarth});
		if (tile_without_ground) {
			f.put(100, 99, {kSign});
		}
		TileOperations::borderize(tile, &f.map);
		return idsOn(tile);
	};
	const auto on_server_map = bordered(MapDialect::TfsRust);
	CHECK(on_server_map.size() > 1);
	CHECK(on_server_map == bordered(MapDialect::Standard));
}

TEST_CASE("borders_with_values_are_neither_lost_nor_doubled", "[edit_keeps_values]") {
	EditFixture f;
	f.surround(kEarth);
	Tile* tile = f.put(100, 100, {kSand});
	TileOperations::borderize(tile, &f.map);
	const auto drawn = idsOn(tile);
	REQUIRE(drawn.size() > 1);
	tile->items.at(0)->setActionID(77);

	TileOperations::borderize(tile, &f.map);
	CHECK(idsOn(tile).size() == drawn.size());
	CHECK(find(tile, drawn.at(1))->getActionID() == 77);
	TileOperations::cleanBorders(tile);
	CHECK(idsOn(tile) == std::vector{kSand, drawn.at(1)});
}

TEST_CASE("eraser_keeps_borders_beside_unknown_ground", "[edit_keeps_values]") {
	EditFixture f;
	f.surround(kGrass);
	f.put(100, 100, {kSand, kEarthBorder, kFlower});
	const bool leave_unique = GENERATE(true, false);
	g_settings.setInteger(Config::ERASER_LEAVE_UNIQUE, leave_unique);
	f.draw(g_brush_manager.eraser);
	CHECK(idsOn(middle(f)) == std::vector{kSand, kEarthBorder});
	f.editor.actionQueue->undo();
	CHECK(idsOn(middle(f)) == std::vector{kSand, kEarthBorder, kFlower});
}

TEST_CASE("ground_brush_keeps_borders_beside_unknown_ground", "[edit_keeps_values]") {
	EditFixture f;
	f.surround(kGrass);
	f.put(100, 100, {kSand, kEarthBorder});
	f.put(99, 100, {kEarthBorder + 1});
	f.draw(g_brushes.getBrush("sand"));
	CHECK(idsOn(middle(f)) == std::vector{kSand, kEarthBorder});
	CHECK(find(f.map.getTile(99, 100, 7), kEarthBorder + 1));
}

TEST_CASE("erasing_leaves_what_carries_values", "[edit_keeps_values]") {
	EditFixture f;
	Tile* tile = f.put(100, 100, {kGrass, kChest, kFlower, kSign, kFlower});
	// Nothing the editor itself understands, so isComplex() says no.
	tile->items.at(0)->setRawTail(U16Attribute(kChestQuest, 253));
	tile->items.at(1)->setActionID(5);
	tile->ground->setActionID(6);
	RAWBrush raw_flower(kFlower);
	RAWBrush raw_ground(kGrass);

	SECTION("eraser") {
		f.draw(g_brush_manager.eraser);
		CHECK(idsOn(middle(f)) == std::vector{kGrass, kChest, kFlower});
		CHECK(middle(f)->items.at(0)->getRawTail().size() == 3);
	}
	SECTION("eraser, whole tile") {
		f.draw(g_brush_manager.eraser, false);
		CHECK(idsOn(middle(f)) == std::vector{kGrass, kChest, kFlower});
	}
	SECTION("the user switched the protection off") {
		g_settings.setInteger(Config::ERASER_LEAVE_UNIQUE, 0);
		f.draw(g_brush_manager.eraser, false);
		CHECK(idsOn(middle(f)).empty());
	}
	SECTION("doodad brush") {
		g_brushes.getBrush("flowers")->undraw(&f.map, tile);
		CHECK(idsOn(tile) == std::vector{kGrass, kChest, kFlower, kSign});
		CHECK(tile->items.at(1)->getActionID() == 5);
	}
	SECTION("single item") {
		raw_flower.undraw(&f.map, tile);
		raw_ground.undraw(&f.map, tile);
		CHECK(idsOn(tile) == std::vector{kGrass, kChest, kFlower, kSign});
	}
}

TEST_CASE("furniture_with_values_stays", "[edit_keeps_values]") {
	EditFixture f;
	const auto [name, id] = GENERATE(std::pair("desk", kTable), std::pair("rug", kCarpet));
	const bool dodraw = GENERATE(true, false);
	const bool numbered = GENERATE(true, false);
	Tile* tile = f.put(100, 100, {kGrass, id});
	if (numbered) {
		tile->items.at(0)->setActionID(5);
	}
	f.draw(g_brushes.getBrush(name), dodraw);
	if (!dodraw && !numbered) {
		CHECK(idsOn(middle(f)) == std::vector{kGrass});
		return;
	}
	REQUIRE(idsOn(middle(f)) == std::vector{kGrass, id});
	CHECK(middle(f)->items.at(0)->getActionID() == (numbered ? 5 : 0));
}

TEST_CASE("new_ground_takes_over_the_values", "[edit_keeps_values]") {
	EditFixture f;
	Tile* tile = f.put(100, 100, {kEarth});
	tile->ground->setActionID(6);
	tile->ground->setAttribute("custom", 12);
	RAWBrush raw(kSand);

	SECTION("ground brush") {
		f.draw(g_brushes.getBrush("sand"));
		CHECK(middle(f)->ground->getID() == kSand);
	}
	SECTION("single item") {
		raw.draw(&f.map, tile, nullptr);
		CHECK(middle(f)->ground->getID() == kSand);
	}
	SECTION("randomize the selection") {
		f.select(tile);
		SelectionOperations::randomizeSelection(f.editor);
	}
	SECTION("randomize the map") {
		MapProcessor::randomizeMap(f.editor, false);
	}
	CHECK(middle(f)->ground->getActionID() == 6);
	CHECK(middle(f)->ground->getIntegerAttribute("custom") != nullptr);
}

TEST_CASE("ground_whose_values_do_not_fit_another_stays", "[edit_keeps_values]") {
	EditFixture f;
	Tile* tile = f.put(100, 100, {kHoleToElsewhere});
	tile->ground->asTeleport()->setDestination(Position(253, 254, 7));
	f.draw(g_brushes.getBrush("sand"));
	REQUIRE(middle(f)->ground->getID() == kHoleToElsewhere);
	CHECK(middle(f)->ground->asTeleport()->getDestination() == Position(253, 254, 7));

	RAWBrush(kSand).draw(&f.map, middle(f), nullptr);
	CHECK(middle(f)->ground->getID() == kHoleToElsewhere);

	// Without a destination it is a ground like any other.
	middle(f)->ground = Item::Create(kHoleToElsewhere);
	f.draw(g_brushes.getBrush("sand"));
	CHECK(middle(f)->ground->getID() == kSand);
}

TEST_CASE("changing_the_type_keeps_values_or_does_nothing", "[edit_keeps_values]") {
	EditFixture f;
	Tile* tile = f.put(100, 100, {kGrass});
	const auto add = [&](std::unique_ptr<Item> item) {
		tile->items.push_back(std::move(item));
		return tile->items.back().get();
	};
	const auto refused = [&](Item* item, uint16_t to) {
		const uint16_t before = item->getID();
		return TileOperations::transformItem(item, to, tile) == nullptr && tile->items.back().get() == item && item->getID() == before
			&& !item->changeType(to) && item->getID() == before;
	};

	SECTION("a number goes along") {
		Item* sign = add(Item::Create(kSign));
		sign->setActionID(5);
		Item* changed = TileOperations::transformItem(sign, kChest, tile);
		REQUIRE(changed);
		CHECK(changed->getID() == kChest);
		CHECK(changed->getActionID() == 5);
	}
	SECTION("contents need a container") {
		Item* bag = add(Item::Create(kBag));
		REQUIRE(bag->changeType(kSign));
		REQUIRE(bag->changeType(kBag));
		bag->asContainer()->getVector().push_back(Item::Create(kCoin));
		CHECK(refused(bag, kSign));
	}
	SECTION("a destination needs a teleport") {
		Item* teleport = add(Item::Create(kForcefield));
		teleport->asTeleport()->setDestination(Position(1, 2, 3));
		CHECK(refused(teleport, kSign));
	}
	SECTION("a house number needs a door") {
		Item* door = add(Item::Create(kClosedDoor));
		door->asDoor()->setDoorID(9);
		CHECK(refused(door, kSign));
		CHECK(TileOperations::transformItem(door, kStoneDoor, tile)->asDoor()->getDoorID() == 9);
	}
	SECTION("an item that is saved with its original bytes") {
		Item* unknown = add(savedAsRead(f));
		REQUIRE(unknown->carriesValues());
		CHECK(refused(unknown, kSign));
	}
	SECTION("unless those bytes hold nothing but the old id") {
		Item* unknown = add(Item::Create(kNotInTheList));
		REQUIRE(TileOperations::transformItem(unknown, kSign, tile));
		Map saved;
		saved.convert(versionOf(MapDialect::TfsRust));
		f.items.load(saved, f.items.save(f.map));
		CHECK(idsOn(saved.getTile(position(kPlace))) == std::vector{kGrass, kSign});
	}
}

TEST_CASE("replacing_items_keeps_values", "[edit_keeps_values]") {
	EditFixture f;
	Tile* tile = f.put(100, 100, {kGrass, kBag, kBag, kSign, kSign});
	tile->items.at(0)->asContainer()->getVector().push_back(Item::Create(kCoin));
	tile->items.at(2)->setActionID(5);
	const auto replace = [&](uint16_t from, uint16_t to) {
		ReplacementRule rule{.fromId = from, .targets = {{.id = to, .probability = kChanceMax}}};
		rule.remove = to == 0;
		return ReplacementEngine().ExecuteReplacement(&f.editor, {rule}, ReplaceScope::AllMap);
	};

	SECTION("replace") {
		CHECK(replace(kBag, kChest) == 1);
		CHECK(idsOn(middle(f)) == std::vector{kGrass, kBag, kChest, kSign, kSign});
		CHECK(middle(f)->items.at(0)->asContainer()->getItemCount() == 1);
		CHECK(replace(kSign, kChest) == 0);
		CHECK(middle(f)->items.at(2)->getActionID() == 5);
	}
	SECTION("add a ground as well") {
		tile->ground->setActionID(6);
		const auto add = [&](uint16_t ground) {
			const ReplacementRule rule{.fromId = kBag, .targets = {{.id = ground, .probability = kChanceMax}}, .action = RuleAction::Add};
			return ReplacementEngine().ExecuteReplacement(&f.editor, {rule}, ReplaceScope::AllMap);
		};
		CHECK(add(kSand) == 0);
		CHECK(middle(f)->ground->getID() == kSand);
		CHECK(middle(f)->ground->getActionID() == 6);

		middle(f)->ground = savedAsRead(f);
		CHECK(add(kEarth) == 2);
		CHECK(middle(f)->ground->getID() == kNotInTheList);
	}
	SECTION("remove") {
		CHECK(replace(kSign, 0) == 1);
		CHECK(idsOn(middle(f)) == std::vector{kGrass, kBag, kBag, kSign});
		CHECK(middle(f)->items.at(2)->getActionID() == 5);
	}
	SECTION("remove by id") {
		EditorOperations::RemoveItemCondition condition(kSign);
		CHECK(RemoveItemOnMap(f.map, condition, false) == 1);
		CHECK(condition.kept == 1);
		CHECK(idsOn(middle(f)) == std::vector{kGrass, kBag, kBag, kSign});
	}
}

TEST_CASE("house_brush_keeps_values", "[edit_keeps_values]") {
	EditFixture f;
	auto house = std::make_unique<House>(f.map);
	house->setID(7);
	REQUIRE(f.map.houses.addHouse(std::move(house)));
	g_brush_manager.house_brush->setHouse(f.map.houses.getHouse(7));
	Tile* tile = f.put(100, 100, {kGrass, kFlower, kFlower, kStoneDoor});
	tile->items.at(0)->setActionID(5);
	tile->items.at(2)->asDoor()->setDoorID(9);

	SECTION("not a house tile") {
		f.draw(g_brush_manager.house_brush, false);
		CHECK(find(middle(f), kStoneDoor)->asDoor()->getDoorID() == 9);
	}
	SECTION("the same house painted again") {
		g_settings.setInteger(Config::HOUSE_BRUSH_REMOVE_ITEMS, 1);
		tile->setHouse(f.map.houses.getHouse(7));
		f.draw(g_brush_manager.house_brush);
		CHECK(idsOn(middle(f)) == std::vector{kGrass, kFlower, kStoneDoor});
		CHECK(find(middle(f), kFlower)->getActionID() == 5);
		CHECK(find(middle(f), kStoneDoor)->asDoor()->getDoorID() == 9);
	}
}

TEST_CASE("merge_keeps_all_flags", "[edit_keeps_values]") {
	EditFixture f;
	Tile* source = f.put(100, 100, {kSign});
	Tile* target = f.put(101, 100, {kGrass});
	source->setMapFlags(40);
	target->setMapFlags(1);
	TileOperations::merge(target, source, &f.map);
	CHECK(target->getMapFlags() == 41);
}

TEST_CASE("merge_keeps_values_of_the_ground", "[edit_keeps_values]") {
	EditFixture f;
	Tile* source = f.put(100, 100, {kEarth});
	Tile* target = f.put(101, 100, {kSand});
	source->ground->select();
	target->ground->setActionID(6);

	SECTION("plain ground") {
		TileOperations::merge(target, source, &f.map);
		CHECK(target->ground->getActionID() == 6);
		CHECK(target->ground->getID() == kEarth);
		CHECK(target->ground->isSelected());
	}
	SECTION("ground with values of its own") {
		source->ground->setActionID(7);
		TileOperations::merge(target, source, &f.map);
		CHECK(target->ground->getActionID() == 7);
	}
	SECTION("values that fit no other ground") {
		target->ground = savedAsRead(f);
		TileOperations::merge(target, source, &f.map);
		CHECK(target->ground->getID() == kNotInTheList);
		CHECK_FALSE(target->ground->isSelected());
	}
}

TEST_CASE("refresh_without_ground_survives_copy_and_move", "[edit_keeps_values]") {
	const auto dialect = GENERATE(MapDialect::TfsRust, MapDialect::Standard);
	const int expected = dialect == MapDialect::TfsRust ? 32 : 0;
	EditFixture f(dialect);
	g_settings.setInteger(Config::USE_AUTOMAGIC, 0);
	Tile* tile = f.put(100, 100, {kSign});
	tile->setMapFlags(32);
	f.select(tile);
	const Position target(110, 100, 7);
	const auto flagsAt = [&](const Position& place) {
		const Tile* at = f.map.getTile(place);
		return at ? at->getMapFlags() : 0;
	};

	SECTION("copy") {
		f.copybuffer.copy(f.editor, 7);
		f.copybuffer.paste(f.editor, target);
		CHECK(flagsAt(Position(100, 100, 7)) == 32);
	}
	SECTION("cut") {
		f.copybuffer.cut(f.editor, 7);
		CHECK(flagsAt(Position(100, 100, 7)) == 32 - expected);
		f.copybuffer.paste(f.editor, target);
	}
	SECTION("move") {
		SelectionOperations::moveSelection(f.editor, Position(-10, 0, 0));
		CHECK(flagsAt(Position(100, 100, 7)) == 32 - expected);
	}
	CHECK(flagsAt(target) == expected);
}

TEST_CASE("refresh_brush_keeps_other_flags", "[edit_keeps_values]") {
	EditFixture f(GENERATE(MapDialect::TfsRust, MapDialect::Standard));
	constexpr uint32_t kOthers = 1 | 4 | 8 | 16 | 0x100; // the last one is unknown to the editor
	Tile* tile = f.put(100, 100, {kGrass, kSign});
	tile->setMapFlags(kOthers);
	tile->items.at(0)->setActionID(5);

	f.paint(refreshBrush());
	CHECK(middle(f)->getMapFlags() == (kOthers | 32));
	f.paint(refreshBrush(), false);
	CHECK(middle(f)->getMapFlags() == kOthers);
	CHECK(idsOn(middle(f)) == std::vector{kGrass, kSign});
	CHECK(middle(f)->items.at(0)->getActionID() == 5);
}

TEST_CASE("refresh_brush_paints_items_without_ground", "[edit_keeps_values]") {
	EditFixture f(GENERATE(MapDialect::TfsRust, MapDialect::Standard));
	SECTION("items") {
		f.put(100, 100, {kSign});
		CHECK(refreshBrush()->canDraw(&f.map, Position(100, 100, 7)));
		f.paint(refreshBrush());
		CHECK(middle(f)->getMapFlags() == 32);
		CHECK(idsOn(middle(f)) == std::vector{kSign});
	}
	SECTION("the other zones still need a ground") {
		f.put(100, 100, {kSign});
		CHECK_FALSE(g_brush_manager.pz_brush->canDraw(&f.map, Position(100, 100, 7)));
		f.paint(g_brush_manager.pz_brush);
		CHECK(middle(f)->getMapFlags() == 0);
	}
	SECTION("nothing to put back") {
		f.put(100, 100, {});
		CHECK_FALSE(refreshBrush()->canDraw(&f.map, Position(100, 100, 7)));
		f.paint(refreshBrush());
		CHECK(middle(f)->getMapFlags() == 0);
	}
}

TEST_CASE("refresh_brush_undo", "[edit_keeps_values]") {
	EditFixture f;
	const bool dodraw = GENERATE(true, false);
	const uint32_t before = dodraw ? 1 : 33;
	const uint32_t after = dodraw ? 33 : 1;
	f.put(100, 100, {kGrass, kSign})->setMapFlags(before);
	f.paint(refreshBrush(), dodraw);
	CHECK(middle(f)->getMapFlags() == after);
	f.editor.actionQueue->undo();
	CHECK(middle(f)->getMapFlags() == before);
	f.editor.actionQueue->redo();
	CHECK(middle(f)->getMapFlags() == after);
}

TEST_CASE("statistics_count_tiles_per_flag", "[edit_keeps_values]") {
	EditFixture f;
	f.put(100, 100, {kGrass})->setMapFlags(1 | 32);
	f.put(101, 100, {kSign})->setMapFlags(32);
	f.put(102, 100, {})->setMapFlags(32); // saved because of its flag
	f.put(103, 100, {kGrass})->setMapFlags(4 | 8 | 16);
	f.put(104, 100, {kGrass})->setMapFlags(8);
	f.put(105, 100, {kGrass});
	const MapStatistics stats = MapStatisticsCollector::Collect(&f.map);
	CHECK(stats.protection_zone_tile_count == 1);
	CHECK(stats.no_pvp_tile_count == 1);
	CHECK(stats.no_logout_tile_count == 2);
	CHECK(stats.pvp_zone_tile_count == 1);
	CHECK(stats.refresh_tile_count == 3);
}

TEST_CASE("panel_ignores_other_map", "[edit_keeps_values]") {
	EditFixture f;
	Editor other(f.copybuffer, versionOf(MapDialect::TfsRust));
	CHECK(EditorOfPanel(&f.editor, &f.map) == &f.editor);
	CHECK(EditorOfPanel(&other, &f.map) == nullptr);
	CHECK(EditorOfPanel(nullptr, &f.map) == nullptr);
}

// The panels need a screen, so this reads their code instead of running them.
TEST_CASE("every_panel_asks_for_its_own_editor", "[edit_keeps_values]") {
	constexpr std::string_view kCurrent = "GetCurrentEditor()";
	constexpr std::string_view kAsked = "EditorOfPanel(g_gui.";
	size_t found = 0;
	for (const auto& entry : std::filesystem::directory_iterator(std::filesystem::path(RME_SOURCE_DIR) / "source/ui/tile_properties")) {
		std::ifstream file(entry.path(), std::ios::binary);
		const std::string code{std::istreambuf_iterator<char>(file), {}};
		for (size_t at = code.find(kCurrent); at != std::string::npos; at = code.find(kCurrent, at + 1)) {
			INFO(entry.path().filename().string() << ", line " << 1 + std::count(code.begin(), code.begin() + at, '\n'));
			CHECK(std::string_view(code).substr(0, at).ends_with(kAsked));
			++found;
		}
	}
	CHECK(found > 0);
}

TEST_CASE("cleaning_unreachable_tiles_keeps_spawns", "[edit_keeps_values]") {
	EditFixture f;
	Tile* with_spawn = f.put(100, 100, {kSign});
	with_spawn->spawn = std::make_unique<Spawn>(3);
	f.put(120, 100, {kSign})->items.at(0)->setActionID(5);
	f.put(140, 100, {kSign});

	DialogAnswers dialogs(wxID_YES);
	const auto result = EditorOperations::UnreachableCleaner::Clean(f.editor, {.create_backup = false});
	CHECK(result.unreachable_tiles_found == 3);
	CHECK(result.tiles_with_spawn_kept == 1);
	CHECK(result.tiles_removed == 2);
	REQUIRE(f.map.getTile(100, 100, 7));
	CHECK(f.map.getTile(100, 100, 7)->spawn);
	CHECK(f.map.getTile(140, 100, 7) == nullptr);
	REQUIRE_FALSE(dialogs.messages.empty());
	CHECK_THAT(
		dialogs.messages[0],
		ContainsSubstring("1 tile(s) stay because they hold a spawn") && ContainsSubstring("1 of them hold items that carry values")
	);
}
