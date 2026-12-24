#include "app/application.h"
#include "app/settings.h"
#include "game/complexitem.h"
#include "game/item.h"
#include "game/server_numbers.h"
#include "game/spawn.h"
#include "item_definitions/core/item_definition_store.h"
#include "map/map.h"
#include "map/tile.h"
#include "quest/map_quest_places.h"

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <string>
#include <utility>
#include <vector>

Application& wxGetApp() {
	static Application* application = nullptr;
	return *application;
}

void Application::Unload() {}

using rme::quest::FindQuestPlaces;
using rme::quest::LookAtTile;
using rme::quest::QuestPlaces;
using rme::quest::TileThings;
using rme::quest::Touches;

namespace {

	constexpr uint16_t kGrass = 100;
	constexpr uint16_t kChest = 200;
	constexpr uint16_t kDoor = 300;
	constexpr uint16_t kWall = 400;

	void addItem(uint16_t id, ItemGroup_t group, bool blocks = false) {
		ResolvedItemDefinitionRow row;
		row.server_id = id;
		row.client_id = id;
		row.group = group;
		row.type = group == ITEM_GROUP_CONTAINER ? ITEM_TYPE_CONTAINER : ITEM_TYPE_NONE;
		row.flags = blocks ? flagMask(ItemFlag::Unpassable) : 0;
		g_item_definitions.append(std::move(row));
	}

	struct SmallMap {
		struct Items {
			Items() {
				g_settings.setDefaults();
				g_item_definitions.clear();
				addItem(kGrass, ITEM_GROUP_GROUND);
				addItem(kChest, ITEM_GROUP_CONTAINER);
				addItem(kDoor, ITEM_GROUP_NONE);
				addItem(kWall, ITEM_GROUP_NONE, true);
			}
			~Items() {
				g_item_definitions.clear();
			}
			Items(const Items&) = delete;
			Items& operator=(const Items&) = delete;
		};

		Items items;
		Map map;

		Item& put(uint16_t id, const Position& at) {
			Tile* tile = map.getOrCreateTile(at);
			tile->addItem(Item::Create(id));
			return *tile->items.back();
		}

		void spawn(const Position& centre, std::vector<SpawnEntry> entries) {
			Tile* tile = map.getOrCreateTile(centre);
			tile->spawn = std::make_unique<Spawn>(3);
			tile->spawn->setEntries(std::move(entries));
			map.addSpawn(tile);
		}
	};

	SpawnEntry npc(const std::string& name, int dx, int dy, int dz) {
		return {.kind = SpawnEntry::Kind::Npc, .name = name, .dx = dx, .dy = dy, .dz = dz};
	}

} // namespace

TEST_CASE("npc_at_two_places", "[places]") {
	SmallMap small;
	small.spawn(Position(100, 100, 7), {{.name = "Rat"}, npc("Kevin", 2, -1, 0)});
	small.spawn(Position(200, 100, 7), {npc("Kevin", 0, 0, -1), {.kind = SpawnEntry::Kind::Raw}});
	const QuestPlaces places = FindQuestPlaces(small.map);
	REQUIRE(places.npcs.size() == 2);
	CHECK(places.npcs[0].name == "Kevin");
	CHECK(places.npcs[0].at == Position(102, 99, 7));
	CHECK(places.npcs[1].name == "Kevin");
	CHECK(places.npcs[1].at == Position(200, 100, 6));
}

TEST_CASE("finds_doors", "[places]") {
	SmallMap small;
	const auto quest = [&](Item& item, int number) { item.setAttribute(*InfoOf(ServerNumber::QuestNumber).key, number); };
	Item& open = small.put(kDoor, Position(10, 10, 7));
	quest(open, 227);
	open.setAttribute(*InfoOf(ServerNumber::QuestValue).key, 3);
	quest(small.put(kDoor, Position(11, 10, 7)), 228);
	small.put(kDoor, Position(12, 10, 7));
	const QuestPlaces places = FindQuestPlaces(small.map);
	REQUIRE(places.doors.size() == 2);
	CHECK(places.doors[0].number == 227);
	CHECK(places.doors[0].value == 3);
	CHECK(places.doors[0].at == Position(10, 10, 7));
	CHECK(places.doors[1].number == 228);
	CHECK(places.doors[1].value == 0);
}

TEST_CASE("finds_marked_items", "[places]") {
	SmallMap small;
	small.put(kGrass, Position(5, 5, 7));
	small.map.getTile(Position(5, 5, 7))->ground = Item::Create(kGrass);
	small.map.getTile(Position(5, 5, 7))->ground->setActionID(3031);
	small.put(kChest, Position(6, 5, 7)).setActionID(1014);
	small.put(kChest, Position(7, 5, 7));
	const QuestPlaces places = FindQuestPlaces(small.map);
	REQUIRE(places.marked.size() == 2);
	CHECK(places.marked[0].action_id == 3031);
	CHECK(places.marked[0].item == kGrass);
	CHECK(places.marked[1].action_id == 1014);
	CHECK(places.marked[1].item == kChest);
	CHECK(places.marked[1].at == Position(6, 5, 7));
}

TEST_CASE("touches", "[places]") {
	const Position middle(10, 10, 7);
	for (int dx = -1; dx <= 1; ++dx) {
		for (int dy = -1; dy <= 1; ++dy) {
			CHECK(Touches(middle, Position(10 + dx, 10 + dy, 7)) == (dx != 0 || dy != 0));
		}
	}
	CHECK_FALSE(Touches(middle, Position(12, 10, 7)));
	CHECK_FALSE(Touches(middle, Position(10, 8, 7)));
	CHECK_FALSE(Touches(middle, Position(11, 10, 6)));
}

TEST_CASE("looks_at_one_tile", "[places]") {
	using Items = std::vector<uint32_t>;
	SmallMap small;
	const Position at(5, 5, 7);
	auto* chest = small.put(kChest, at).asContainer();
	REQUIRE(chest);
	chest->getVector().push_back(Item::Create(kDoor));
	const TileThings no_ground = LookAtTile(small.map, at);
	CHECK_FALSE(no_ground.ground);
	CHECK_FALSE(no_ground.blocked);
	// What is in a chest does not count.
	CHECK(no_ground.items == Items{kChest});

	small.map.getTile(at)->ground = Item::Create(kGrass);
	small.put(kWall, at);
	const TileThings wall = LookAtTile(small.map, at);
	CHECK(wall.ground);
	CHECK(wall.blocked);
	CHECK(wall.items == Items{kGrass, kChest, kWall});

	for (const Position& empty : {Position(50, 50, 7), Position(-1, 5, 7), Position(5, 5, 16)}) {
		const TileThings nothing = LookAtTile(small.map, empty);
		CHECK_FALSE(nothing.ground);
		CHECK_FALSE(nothing.blocked);
		CHECK(nothing.items.empty());
	}
}
