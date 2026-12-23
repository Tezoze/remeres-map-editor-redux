#include "map_diff/map_xml_meaning.h"
#include "map_diff/otbm_meaning.h"
#include "support/otbm_builder.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <ostream>
#include <span>
#include <string>
#include <utility>
#include <vector>

using namespace rme::map_diff;
using namespace rme::test;

namespace {
	constexpr MapPosition kField{32100, 32200, 7};
	constexpr MapPosition kHouse{32101, 32200, 7};

	std::vector<Difference> Compare(const Bytes& before, const Bytes& after) {
		const auto differences = CompareOtbm(before, after);
		INFO((differences ? std::string() : differences.error()));
		REQUIRE(differences);
		return *differences;
	}

	std::vector<Difference> CompareSpawns(std::string_view before, std::string_view after) {
		const auto differences = CompareSpawnXml(before, after);
		INFO((differences ? std::string() : differences.error()));
		REQUIRE(differences);
		return *differences;
	}

	std::vector<Difference> CompareHouses(std::string_view before, std::string_view after) {
		const auto differences = CompareHouseXml(before, after);
		INFO((differences ? std::string() : differences.error()));
		REQUIRE(differences);
		return *differences;
	}

	void CheckOne(
		const std::vector<Difference>& differences,
		DiffKind kind,
		std::string_view where,
		std::string_view before,
		std::string_view after
	) {
		REQUIRE(differences.size() == 1);
		CHECK(differences[0].kind == kind);
		CHECK(differences[0].where == where);
		CHECK(differences[0].before == before);
		CHECK(differences[0].after == after);
	}

	size_t Count(const std::vector<Difference>& differences, DiffKind kind) {
		return static_cast<size_t>(std::ranges::count(differences, kind, &Difference::kind));
	}

	Bytes OneTile(const auto& fill) {
		OtbmBuilder builder;
		builder.tile(kField).inlineItem(100);
		fill(builder);
		return builder.bytes();
	}

	Bytes ItemWith(uint16_t id, const Bytes& attributes, const std::vector<ContainedItem>& children = {}) {
		return OneTile([&](OtbmBuilder& builder) { builder.item(id, attributes, children); });
	}

	// The map node of a small map with an area, a tile holding items, a town and a waypoint.
	OtbmNode SmallTree() {
		return OtbmBuilder()
			.description("a map")
			.houseFile("h.xml")
			.tile(kField, 32, 7)
			.inlineItem(100)
			.item(1628, Attributes({U16Attribute(24, 3301), TextAttribute(6, "x"), U8Attribute(99, 1)}))
			.item(2546, {}, {{3031}})
			.town(1, "Thais", kField)
			.waypoint("depot", kField)
			.tree();
	}

	OtbmNode& MapNode(OtbmNode& root) {
		return root.children[0];
	}

	OtbmNode& AreaNode(OtbmNode& root) {
		return MapNode(root).children[0];
	}

	OtbmNode& TileNode(OtbmNode& root) {
		return AreaNode(root).children[0];
	}

	OtbmNode& ItemNode(OtbmNode& root) {
		return TileNode(root).children[1];
	}

	constexpr std::string_view kSpawns = R"(<?xml version="1.0"?>
<spawns>
	<spawn centerx="100" centery="200" centerz="7" radius="50">
		<monster name="Valkyrie" x="0" y="0" z="7" spawntime="600" />
		<monster name="Valkyrie" x="0" y="0" z="7" spawntime="600" />
		<npc name="thanita" x="1" y="0" z="7" spawntime="60" note="x" />
	</spawn>
	<spawn centerx="300" centery="200" centerz="7" radius="0" note="x">
		<monster name="Rat" x="0" y="0" z="7" spawntime="60" />
	</spawn>
</spawns>
)";

	constexpr std::string_view kHouses = R"(<?xml version="1.0"?>
<houses>
	<house name="Spiritkeep" houseid="1" entryx="32265" entryy="32316" entryz="7" rent="19210" townid="1" size="687" />
	<house name="Snake Tower" houseid="2" entryx="32436" entryy="32359" entryz="7" rent="29720" townid="1" size="1250" note="x" />
</houses>
)";

	std::string Replaced(std::string_view text, std::string_view old_part, std::string_view new_part) {
		std::string result(text);
		const size_t place = result.find(old_part);
		REQUIRE(place != std::string::npos);
		return result.replace(place, old_part.size(), new_part);
	}
} // namespace

namespace rme::map_diff {
	std::ostream& operator<<(std::ostream& stream, DiffKind kind) {
		return stream << "DiffKind " << static_cast<int>(kind);
	}
} // namespace rme::map_diff

TEST_CASE("flag_change") {
	const Bytes before = OtbmBuilder().tile(kField, 32).inlineItem(100).bytes();
	const Bytes after = OtbmBuilder().tile(kField, 0).inlineItem(100).bytes();
	CheckOne(Compare(before, after), DiffKind::Flags, "32100,32200,7", "32", "(none)");
}

TEST_CASE("lost_door_value") {
	const Bytes before = ItemWith(1628, Attributes({U16Attribute(4, 1000), U16Attribute(24, 3301)}));
	const Bytes after = ItemWith(1628, U16Attribute(4, 1000));
	CheckOne(Compare(before, after), DiffKind::Attribute, "32100,32200,7, item 1628, keyhole number (24)", "3301", "(none)");
}

TEST_CASE("count_absent_is_not_zero") {
	CheckOne(
		Compare(ItemWith(2874, {}), ItemWith(2874, U8Attribute(15, 0))),
		DiffKind::Attribute,
		"32100,32200,7, item 2874, count (15)",
		"(none)",
		"0"
	);
}

TEST_CASE("lost_contents") {
	const Bytes before = ItemWith(2546, {}, {{3031, U8Attribute(15, 10)}, {2853}});
	const Bytes after = ItemWith(2546, {}, {{2853}});
	CheckOne(Compare(before, after), DiffKind::Contents, "32100,32200,7, item 2546", "item 3031 with count (15) 10", "(none)");
}

TEST_CASE("changes_deep_inside_a_container") {
	const auto chest
		= [](const Bytes& key, std::vector<ContainedItem> bag) { return ItemWith(2546, {}, {{2853, {}, std::move(bag)}, {2970, key}}); };
	const Bytes before = chest(U16Attribute(23, 3301), {{3031}, {3035}});
	CheckOne(
		Compare(before, chest({}, {{3031}, {3035}})),
		DiffKind::Attribute,
		"32100,32200,7, item 2546, item 2970, key number (23)",
		"3301",
		"(none)"
	);
	CheckOne(
		Compare(before, chest(U16Attribute(23, 3301), {{3035}, {3031}})),
		DiffKind::Order,
		"32100,32200,7, item 2546, item 2853",
		"3031, 3035",
		"3035, 3031"
	);
	CheckOne(
		Compare(before, chest(U16Attribute(23, 3301), {{3031}})),
		DiffKind::Contents,
		"32100,32200,7, item 2546, item 2853",
		"item 3035",
		"(none)"
	);
}

TEST_CASE("order_only") {
	const Bytes before = OneTile([](OtbmBuilder& builder) { builder.item(2156).item(441); });
	const Bytes after = OneTile([](OtbmBuilder& builder) { builder.item(441).item(2156); });
	CheckOne(Compare(before, after), DiffKind::Order, "32100,32200,7", "100, 2156, 441", "100, 441, 2156");
}

TEST_CASE("order_and_a_lost_value") {
	const Bytes before = OneTile([](OtbmBuilder& builder) { builder.item(1628, U16Attribute(24, 5)).item(441).item(442); });
	const Bytes after = OneTile([](OtbmBuilder& builder) { builder.item(441).item(442).item(1628); });
	const auto differences = Compare(before, after);
	CHECK(differences.size() == 2);
	CHECK(Count(differences, DiffKind::Order) == 1);
	CHECK(Count(differences, DiffKind::Attribute) == 1);
}

TEST_CASE("equal_items_do_not_hide_a_change") {
	const auto tile = [](const std::vector<Bytes>& items) {
		return OneTile([&](OtbmBuilder& builder) {
			for (const Bytes& attributes : items) {
				builder.item(1628, attributes);
			}
		});
	};
	const Bytes value = U16Attribute(24, 5);
	const Bytes before = tile({value, {}});

	SECTION("the first of two equal items lost its value") {
		const auto differences = Compare(before, tile({{}, {}}));
		REQUIRE(differences.size() == 1);
		CHECK(differences[0].kind == DiffKind::Attribute);
	}
	SECTION("one of two equal items is gone") {
		const auto differences = Compare(tile({{}, {}}), tile({{}}));
		REQUIRE(differences.size() == 1);
		CHECK(differences[0].kind == DiffKind::Item);
	}
	SECTION("the values changed places") {
		CheckOne(
			Compare(before, tile({{}, value})),
			DiffKind::Order,
			"32100,32200,7",
			"item 100, item 1628 with keyhole number (24) 5, item 1628",
			"item 100, item 1628, item 1628 with keyhole number (24) 5"
		);
	}
}

TEST_CASE("lost_and_changed_items") {
	const Bytes empty = OneTile([](OtbmBuilder&) {});
	CheckOne(
		Compare(ItemWith(1628, U16Attribute(24, 5)), empty),
		DiffKind::Item,
		"32100,32200,7",
		"item 1628 with keyhole number (24) 5",
		"(none)"
	);
	CheckOne(Compare(empty, ItemWith(2546, {}, {{3031}, {3035}})), DiffKind::Item, "32100,32200,7", "(none)", "item 2546 holding 2 items");

	const auto differences = Compare(ItemWith(2156, {}), ItemWith(441, {}));
	CHECK(differences.size() == 2);
	CHECK(Count(differences, DiffKind::Item) == 2);
}

TEST_CASE("item_values_are_shown") {
	const auto change = [](const Bytes& before, const Bytes& after) {
		const auto differences = Compare(ItemWith(1628, before), ItemWith(1628, after));
		REQUIRE(differences.size() == 1);
		CHECK(differences[0].kind == DiffKind::Attribute);
		return std::pair(differences[0].before, differences[0].after);
	};
	CHECK(
		change(TextAttribute(6, "a\xE3\n\"b\""), TextAttribute(6, ""))
		== std::pair<std::string, std::string>(R"("a\xE3\x0A\x22b\x22")", R"("")")
	);
	CHECK(
		change(PositionAttribute(8, {1, 2, 3}), PositionAttribute(8, {0, 0, 0})) == std::pair<std::string, std::string>("1,2,3", "0,0,0")
	);
	CHECK(change({99, 1, 0xFF}, {99, 1}) == std::pair<std::string, std::string>("01 FF", "01"));
	// A value that stands twice is not the same as once.
	CHECK(
		change(Attributes({U16Attribute(4, 7), U16Attribute(4, 7)}), U16Attribute(4, 7)) == std::pair<std::string, std::string>("7, 7", "7")
	);
}

TEST_CASE("house_id_change") {
	const auto house = [](std::optional<uint32_t> id) { return OtbmBuilder().tile(kHouse, 0, id).inlineItem(100).bytes(); };
	CheckOne(Compare(house(7), house(8)), DiffKind::HouseId, "32101,32200,7", "7", "8");
	CheckOne(Compare(house(0), house(std::nullopt)), DiffKind::HouseId, "32101,32200,7", "0", "(none)");
}

TEST_CASE("lost_tile") {
	const Bytes one = OtbmBuilder().tile(kField).inlineItem(100).bytes();
	const Bytes two = OtbmBuilder().tile(kField).inlineItem(100).tile(kHouse, 32, 7).inlineItem(100).item(441).bytes();
	CheckOne(Compare(two, one), DiffKind::Tile, "32101,32200,7", "house 7, flags 32, items 100, 441", "(none)");
	CheckOne(Compare(one, two), DiffKind::Tile, "32101,32200,7", "(none)", "house 7, flags 32, items 100, 441");
}

TEST_CASE("header_house_file") {
	const auto map = [](std::string_view houses) { return OtbmBuilder().description("d").spawnFile("s.xml").houseFile(houses).bytes(); };
	CheckOne(Compare(map("a-house.xml"), map("a-houses.xml")), DiffKind::Header, "house file", R"("a-house.xml")", R"("a-houses.xml")");
}

TEST_CASE("every_header_field_counts") {
	const Bytes before = OtbmBuilder().description("d").spawnFile("s.xml").bytes();
	CheckOne(
		Compare(before, OtbmBuilder().size(1024, 2048).description("d").spawnFile("s.xml").bytes()),
		DiffKind::Header,
		"height",
		"1024",
		"2048"
	);
	CheckOne(
		Compare(before, OtbmBuilder().description("e").spawnFile("s.xml").bytes()),
		DiffKind::Header,
		"description",
		R"("d")",
		R"("e")"
	);
	CheckOne(Compare(before, OtbmBuilder().description("d").bytes()), DiffKind::Header, "spawn file", R"("s.xml")", "(none)");

	const std::vector<std::pair<size_t, std::string>> numbers{{0, "version"}, {4, "width"}, {8, "items major"}, {12, "items minor"}};
	for (const auto& [place, name] : numbers) {
		OtbmNode root = OtbmBuilder().tree();
		const Bytes unchanged = OtbmFile(root);
		++root.properties[place];
		const auto differences = Compare(unchanged, OtbmFile(root));
		REQUIRE(differences.size() == 1);
		CHECK(differences[0].kind == DiffKind::Header);
		CHECK(differences[0].where == name);
	}

	Bytes with_name = before;
	std::ranges::copy(std::string_view("OTBM"), with_name.begin());
	CheckOne(Compare(before, with_name), DiffKind::Header, "file mark", R"("\x00\x00\x00\x00")", R"("OTBM")");
}

TEST_CASE("towns_and_waypoints") {
	const auto map = [] { return OtbmBuilder().town(1, "Thais", kField).town(2, "Ab'Dendriel", kHouse); };
	CheckOne(
		Compare(map().bytes(), OtbmBuilder().town(1, "Thais", kField).town(2, "Ab'Dendriel", kField).bytes()),
		DiffKind::Town,
		"town 2",
		R"("Ab'Dendriel" at 32101,32200,7)",
		R"("Ab'Dendriel" at 32100,32200,7)"
	);
	CheckOne(
		Compare(map().bytes(), OtbmBuilder().town(1, "Thais", kField).bytes()),
		DiffKind::Town,
		"town 2",
		R"("Ab'Dendriel" at 32101,32200,7)",
		"(none)"
	);
	CheckOne(
		Compare(map().bytes(), OtbmBuilder().town(2, "Ab'Dendriel", kHouse).town(1, "Thais", kField).bytes()),
		DiffKind::Town,
		"order of the towns",
		"1, 2",
		"2, 1"
	);
	CheckOne(
		Compare(map().waypoint("depot", kField).bytes(), map().waypoint("depot", kHouse).bytes()),
		DiffKind::Waypoint,
		R"(waypoint "depot")",
		"32100,32200,7",
		"32101,32200,7"
	);
	CheckOne(
		Compare(map().waypoint("depot", kField).bytes(), map().bytes()),
		DiffKind::Waypoint,
		R"(waypoint "depot")",
		"32100,32200,7",
		"(none)"
	);
}

TEST_CASE("order_of_towns_and_waypoints_with_one_added_or_lost") {
	const Bytes before
		= OtbmBuilder().town(1, "a", kField).town(2, "b", kField).waypoint("x", kField).waypoint("y", kField).waypoint("z", kField).bytes();
	const Bytes after
		= OtbmBuilder().town(2, "b", kField).town(3, "c", kField).town(1, "a", kField).waypoint("z", kField).waypoint("x", kField).bytes();
	const auto differences = Compare(before, after);
	REQUIRE(differences.size() == 4);
	CheckOne({differences[0]}, DiffKind::Town, "order of the towns", "1, 2", "2, 1");
	CheckOne({differences[1]}, DiffKind::Town, "town 3", "(none)", R"("c" at 32100,32200,7)");
	CheckOne({differences[2]}, DiffKind::Waypoint, "order of the waypoints", R"("x", "z")", R"("z", "x")");
	CheckOne({differences[3]}, DiffKind::Waypoint, R"(waypoint "y")", "32100,32200,7", "(none)");

	// One added in the middle does not change the order of the others.
	const Bytes middle = OtbmBuilder().town(1, "a", kField).town(3, "c", kField).town(2, "b", kField).bytes();
	CHECK(Compare(OtbmBuilder().town(1, "a", kField).town(2, "b", kField).bytes(), middle).size() == 1);
}

TEST_CASE("regrouped_areas") {
	const Bytes before = OtbmBuilder().tile(kField, 8).inlineItem(100).tile(kHouse).inlineItem(101).tile({32100, 32200, 8}).bytes();
	const Bytes after = OtbmBuilder()
							.area({32101, 32199, 7})
							.tile(kHouse)
							.inlineItem(101)
							.area({0, 0, 0})
							.tile({32100, 32200, 8})
							.area({32000, 32000, 7})
							.tile(kField, 8)
							.inlineItem(100)
							.bytes();
	CHECK(before != after);
	CHECK(Compare(before, after).empty());
}

TEST_CASE("inline_or_node") {
	const Bytes before = OtbmBuilder().tile(kField).inlineItem(100).inlineItem(441).bytes();
	const Bytes after = OtbmBuilder().tile(kField).item(100).item(441).bytes();
	CHECK(before != after);
	CHECK(Compare(before, after).empty());
}

TEST_CASE("first_description") {
	const Bytes before = OtbmBuilder().description("Saved with one editor").description("My map").bytes();
	const Bytes after = OtbmBuilder().description("Saved with another editor").description("My map").bytes();
	CHECK(Compare(before, after).empty());
	CHECK(Compare(before, OtbmBuilder().description("My map").bytes()).empty());
	CheckOne(
		Compare(before, OtbmBuilder().description("Saved with one editor").bytes()),
		DiffKind::Header,
		"description",
		R"("My map")",
		R"("Saved with one editor")"
	);
}

TEST_CASE("order_of_attributes") {
	const Bytes before = ItemWith(1628, Attributes({U16Attribute(4, 1000), TextAttribute(6, "x"), U16Attribute(27, 20)}));
	const Bytes after = ItemWith(1628, Attributes({U16Attribute(27, 20), TextAttribute(6, "x"), U16Attribute(4, 1000)}));
	CHECK(before != after);
	CHECK(Compare(before, after).empty());
}

TEST_CASE("escaped_bytes") {
	const auto map = [](uint32_t flags) {
		return OtbmBuilder()
			.size(0xFDFD, 0xFFFE)
			.area({0xFDFE, 0xFEFF, 7})
			.tile({0xFEFB, 0xFFFE, 7}, flags, 0xFFFEFDFC)
			.inlineItem(0xFEFD)
			.item(0xFFFE, Attributes({U16Attribute(4, 0xFDFF), TextAttribute(6, "\xFD\xFE\xFF")}), {{0xFDFD, U8Attribute(15, 0xFF)}})
			.town(0xFDFEFF, "\xFE", {0xFFFF, 0xFEFE, 7})
			.bytes();
	};
	CHECK(Compare(map(0xFF), map(0xFF)).empty());
	CheckOne(Compare(map(0xFF), map(0xFE)), DiffKind::Flags, "65275,65534,7", "255", "254");

	const Bytes empty = OtbmBuilder().size(0xFDFD, 0xFFFE).town(0xFDFEFF, "\xFE", {0xFFFF, 0xFEFE, 7}).bytes();
	CheckOne(Compare(map(0xFF), empty), DiffKind::Tile, "65275,65534,7", "house 4294901244, flags 255, items 65277, 65534", "(none)");
}

TEST_CASE("strict_reader_refuses") {
	const Bytes good = OtbmFile(SmallTree());
	REQUIRE(Compare(good, good).empty());

	std::vector<std::pair<std::string, Bytes>> refused;
	const auto damaged = [&](std::string message, const auto& change) {
		OtbmNode root = SmallTree();
		change(root);
		refused.emplace_back(std::move(message), OtbmFile(root));
	};
	const OtbmNode zone{19, {}, {}};

	damaged("unknown map attribute 24", [](OtbmNode& root) { MapNode(root).properties.push_back(24); });
	damaged("unknown tile attribute 19", [](OtbmNode& root) { TileNode(root).properties.push_back(19); });
	damaged("unknown node 19 in the file", [&](OtbmNode& root) { root.children.push_back(zone); });
	damaged("unknown node 19 in the map", [&](OtbmNode& root) { MapNode(root).children.push_back(zone); });
	damaged("unknown node 19 in a tile area", [&](OtbmNode& root) { AreaNode(root).children.push_back(zone); });
	damaged("unknown node 19 in a tile", [&](OtbmNode& root) { TileNode(root).children.push_back(zone); });
	damaged("unknown node 5 in an item", [](OtbmNode& root) { ItemNode(root).children.push_back({5, {0, 0}, {}}); });
	damaged("unknown node 16 in the towns", [](OtbmNode& root) { MapNode(root).children[1].children[0].type = 16; });
	damaged("unknown node 13 in the waypoints", [](OtbmNode& root) { MapNode(root).children[2].children[0].type = 13; });
	damaged("unknown node 6 in a town", [](OtbmNode& root) { MapNode(root).children[1].children[0].children.push_back({6, {1, 0}, {}}); });
	damaged("unknown node 6 in a waypoint", [](OtbmNode& root) {
		MapNode(root).children[2].children[0].children.push_back({6, {1, 0}, {}});
	});
	damaged("a second tile at 32100,32200,7", [](OtbmNode& root) { AreaNode(root).children.push_back(TileNode(root)); });
	damaged("a second tile at 32100,32200,7", [](OtbmNode& root) { MapNode(root).children.push_back(AreaNode(root)); });
	damaged("a value is cut off", [](OtbmNode& root) { ItemNode(root).properties.push_back(4); });
	damaged("a value is cut off", [](OtbmNode& root) { ItemNode(root).properties.pop_back(); });
	damaged("a value is cut off", [](OtbmNode& root) { root.properties.pop_back(); });
	damaged("more values than expected", [](OtbmNode& root) { AreaNode(root).properties.push_back(0); });
	damaged("a tile outside the map", [](OtbmNode& root) {
		AreaNode(root).properties[0] = AreaNode(root).properties[1] = 0xFF;
		TileNode(root).properties[0] = 1;
	});
	damaged("the map is missing", [](OtbmNode& root) { root.children.clear(); });
	damaged("a second map", [](OtbmNode& root) { root.children.push_back(MapNode(root)); });
	damaged("items are nested too deep", [](OtbmNode& root) {
		OtbmNode chain{6, {1, 0}, {}};
		for (int depth = 0; depth < 2000; ++depth) {
			OtbmNode outer{6, {1, 0}, {}};
			outer.children.push_back(std::move(chain));
			chain = std::move(outer);
		}
		TileNode(root).children.push_back(std::move(chain));
	});

	// Properties after a child: in the root, the map, an area, a tile and an item.
	const auto insertAfterChild = [&](std::string_view closing) {
		Bytes bytes = good;
		const auto place = std::ranges::search(bytes, closing, {}, {}, [](char character) { return static_cast<uint8_t>(character); });
		REQUIRE(!place.empty());
		bytes.insert(place.end(), 1);
		refused.emplace_back("a value after a child node", std::move(bytes));
	};
	insertAfterChild("\xD7\x0B\xFF"); // item 3031 inside item 2546 ends
	insertAfterChild("\xD7\x0B\xFF\xFF"); // item 2546 on the tile ends
	insertAfterChild("\xD7\x0B\xFF\xFF\xFF"); // the tile ends
	insertAfterChild("\xD7\x0B\xFF\xFF\xFF\xFF"); // the area ends
	Bytes after_map = good;
	after_map.insert(after_map.end() - 1, 1);
	refused.emplace_back("a value after a child node", after_map);

	Bytes trailing = good;
	trailing.push_back(0);
	refused.emplace_back("the file goes on after its end", trailing);
	refused.emplace_back("the file ends too early", Bytes(good.begin(), good.end() - 1));
	Bytes gzip = good;
	gzip[0] = 0x1F;
	refused.emplace_back("not an uncompressed OTBM file", gzip);
	refused.emplace_back("not an uncompressed OTBM file", Bytes{});

	for (const auto& [message, bytes] : refused) {
		CAPTURE(message);
		const auto first = CompareOtbm(bytes, good);
		REQUIRE_FALSE(first);
		CHECK(first.error().starts_with("the first map, byte "));
		CHECK(first.error().ends_with(message));
		const auto second = CompareOtbm(good, bytes);
		REQUIRE_FALSE(second);
		CHECK(second.error().starts_with("the second map, byte "));
	}
}

TEST_CASE("error_names_the_offset") {
	const Bytes good = OtbmFile(SmallTree());
	OtbmNode root = SmallTree();
	TileNode(root).properties.push_back(19);
	const Bytes bad = OtbmFile(root);
	const auto place = std::ranges::mismatch(good, bad).in2 - bad.begin();
	CHECK(CompareOtbm(good, bad).error() == "the second map, byte " + std::to_string(place) + ": unknown tile attribute 19");
}

TEST_CASE("no_truncated_file_is_accepted") {
	const Bytes good = OtbmFile(SmallTree());
	for (size_t length = 0; length < good.size(); ++length) {
		CAPTURE(length);
		CHECK_FALSE(CompareOtbm(good, std::span(good).first(length)));
	}
}

TEST_CASE("no_changed_or_lost_byte_goes_unnoticed") {
	const Bytes good = OtbmFile(SmallTree());
	const auto unnoticed = [&](const Bytes& bytes) {
		const auto differences = CompareOtbm(good, bytes);
		return differences && differences->empty();
	};
	for (size_t place = 0; place < good.size(); ++place) {
		for (int change = 1; change < 256; ++change) {
			Bytes changed = good;
			changed[place] = static_cast<uint8_t>(changed[place] + change);
			if (unnoticed(changed)) {
				FAIL_CHECK("byte " << place << " changed to " << static_cast<int>(changed[place]));
			}
		}
		Bytes shorter = good;
		shorter.erase(shorter.begin() + static_cast<std::ptrdiff_t>(place));
		if (unnoticed(shorter)) {
			FAIL_CHECK("byte " << place << " removed");
		}
	}
}

TEST_CASE("spawn_radius") {
	CheckOne(
		CompareSpawns(kSpawns, Replaced(kSpawns, R"(radius="50")", R"(radius="30")")),
		DiffKind::Spawn,
		"spawn 100,200,7, radius",
		R"("50")",
		R"("30")"
	);
	CheckOne(
		CompareSpawns(kSpawns, Replaced(kSpawns, R"( radius="0")", "")),
		DiffKind::Spawn,
		"spawn 300,200,7, radius",
		R"("0")",
		"(none)"
	);
}

TEST_CASE("spawn_direction_added") {
	const std::string after = Replaced(kSpawns, R"(spawntime="60" note)", R"(spawntime="60" direction="2" note)");
	CheckOne(CompareSpawns(kSpawns, after), DiffKind::SpawnEntry, "spawn 100,200,7, npc thanita, direction", "(none)", R"("2")");
}

TEST_CASE("lost_creature_and_lost_spawn") {
	const std::string_view valkyrie = R"(<monster name="Valkyrie" x="0" y="0" z="7" spawntime="600" />)";
	CheckOne(
		CompareSpawns(kSpawns, Replaced(kSpawns, valkyrie, "")),
		DiffKind::SpawnEntry,
		"spawn 100,200,7",
		R"(<monster name="Valkyrie" spawntime="600" x="0" y="0" z="7"/>)",
		"(none)"
	);

	const std::string_view first = kSpawns.substr(kSpawns.find("<spawn c"), kSpawns.find("</spawn>") + 8 - kSpawns.find("<spawn c"));
	const auto lost = CompareSpawns(kSpawns, Replaced(kSpawns, first, ""));
	REQUIRE(lost.size() == 1);
	CHECK(lost[0].kind == DiffKind::Spawn);
	CHECK(lost[0].where == "spawn 100,200,7");
	CHECK(lost[0].after == "(none)");
	// Two spawns with one centre are two spawns.
	CHECK(CompareSpawns(kSpawns, Replaced(kSpawns, first, std::string(first) + std::string(first))).size() == 1);
}

TEST_CASE("order_of_creatures_counts") {
	const std::string swapped = Replaced(
		Replaced(
			kSpawns,
			R"(<monster name="Valkyrie")",
			R"(<npc name="thanita" x="1" y="0" z="7" spawntime="60" note="x" /><monster name="Valkyrie")"
		),
		R"(<npc name="thanita" x="1" y="0" z="7" spawntime="60" note="x" />
	</spawn>)",
		"</spawn>"
	);
	CheckOne(
		CompareSpawns(kSpawns, swapped),
		DiffKind::SpawnEntry,
		"spawn 100,200,7, order",
		"monster Valkyrie, monster Valkyrie, npc thanita",
		"npc thanita, monster Valkyrie, monster Valkyrie"
	);
}

TEST_CASE("nested_monsters_and_comments_are_compared") {
	const std::string group
		= Replaced(kSpawns, "</spawn>", R"(<monsters x="0" y="0"><monster name="Elf" chance="50" /></monsters><!-- keep --></spawn>)");
	CheckOne(
		CompareSpawns(group, Replaced(group, R"(chance="50")", R"(chance="60")")),
		DiffKind::SpawnEntry,
		"spawn 100,200,7, monsters, monster Elf, chance",
		R"("50")",
		R"("60")"
	);
	const auto lost_comment = CompareSpawns(group, Replaced(group, "<!-- keep -->", ""));
	REQUIRE(lost_comment.size() == 1);
	CHECK(lost_comment[0].kind == DiffKind::SpawnEntry);
	CHECK(CompareHouses(Replaced(kHouses, "</houses>", "<!-- keep --></houses>"), kHouses).size() == 1);
	CHECK(CompareHouses("<!-- keep -->" + std::string("<houses/>"), "<houses/>").size() == 1);
	CHECK(CompareHouses("<houses>text</houses>", "<houses/>").size() == 1);
}

TEST_CASE("house_size") {
	CheckOne(
		CompareHouses(kHouses, Replaced(kHouses, R"(size="687")", R"(size="288")")),
		DiffKind::House,
		"house 1, size",
		R"("687")",
		R"("288")"
	);
}

TEST_CASE("unknown_xml_attribute") {
	CheckOne(CompareHouses(kHouses, Replaced(kHouses, R"( note="x")", "")), DiffKind::House, "house 2, note", R"("x")", "(none)");
	CheckOne(
		CompareSpawns(kSpawns, Replaced(kSpawns, R"(radius="0" note="x")", R"(radius="0")")),
		DiffKind::Spawn,
		"spawn 300,200,7, note",
		R"("x")",
		"(none)"
	);
	CheckOne(
		CompareSpawns(kSpawns, Replaced(kSpawns, R"(spawntime="60" note="x")", R"(spawntime="60")")),
		DiffKind::SpawnEntry,
		"spawn 100,200,7, npc thanita, note",
		R"("x")",
		"(none)"
	);
	CheckOne(
		CompareSpawns(Replaced(kSpawns, "<spawns>", R"(<spawns note="x">)"), kSpawns),
		DiffKind::Spawn,
		"spawns, note",
		R"("x")",
		"(none)"
	);
}

TEST_CASE("xml_layout_does_not_count") {
	const std::string houses
		= R"(<?xml version="1.0"?><houses><house houseid="2" name="Snake Tower" entryx="32436" entryy="32359" entryz="7" rent="29720"
		townid="1" note="x" size="1250"></house>
		<house name="Spiritkeep" houseid="1" entryx="32265" entryy="32316" entryz="7" rent="19210" townid="1" size="687"/></houses>)";
	CHECK(CompareHouses(kHouses, houses).empty());
	CHECK(CompareSpawns(kSpawns, kSpawns).empty());
}

TEST_CASE("unreadable_xml_is_refused") {
	const auto refused = [](const auto& result, std::string_view start) {
		REQUIRE_FALSE(result);
		CHECK(result.error().starts_with(start));
	};
	refused(CompareSpawnXml(kSpawns, "<spawns><spawn></spawns>"), "the second file, byte ");
	refused(CompareSpawnXml("", kSpawns), "the first file, byte ");
	refused(CompareSpawnXml(kSpawns, kHouses), "the second file, byte ");
	refused(CompareHouseXml(kHouses, "<houses/><houses/>"), "the second file, byte ");
	refused(CompareHouseXml(kHouses, "<houses/>text"), "the second file, byte ");
	refused(CompareHouseXml(kHouses, std::string(kHouses) + '\0' + "<"), "the second file, byte ");
	refused(CompareHouseXml(kHouses.substr(0, kHouses.size() / 2), kHouses), "the first file, byte ");
}

TEST_CASE("xml_the_server_refuses") {
	const std::vector<std::pair<std::string, std::string>> refused{
		{R"(<houses note="a<b"/>)", "byte 15: < inside a value"},
		{R"(<houses note='a"<b'/>)", "byte 16: < inside a value"},
		{R"(<houses note="a & b"/>)", "byte 16: & without a known name or number"},
		{R"(<houses note="&nbsp;"/>)", "byte 14: & without a known name or number"},
		{R"(<houses note="&amp"/>)", "byte 14: & without a known name or number"},
		{R"(<houses note="&#0;"/>)", "byte 14: & without a known name or number"},
		{R"(<houses note="&#x0;"/>)", "byte 14: & without a known name or number"},
		{R"(<houses note="&#;"/>)", "byte 14: & without a known name or number"},
		{R"(<houses note="&#4294967296;"/>)", "byte 14: & without a known name or number"},
		{R"(<houses>a & b</houses>)", "byte 10: & without a known name or number"},
		{R"(<?xml version="1.0"?>text<houses/>)", "byte 21: text outside of the root element"},
		{R"(<houses/> text <!-- keep -->)", "byte 10: text outside of the root element"},
		{R"(<![CDATA[text]]><houses/>)", "byte 0: text outside of the root element"},
		{R"(<!DOCTYPE houses><houses/>)", "byte 0: a document type"},
	};
	for (const auto& [text, message] : refused) {
		CAPTURE(text);
		const auto result = CompareHouseXml(text, text);
		REQUIRE_FALSE(result);
		CHECK(result.error() == "the first file, " + message);
	}
}

TEST_CASE("xml_the_server_accepts") {
	const std::string text = "\xEF\xBB\xBF"
							 R"(<?xml version="1.0"?>
<!-- a < b & c -->
<?note a & b?>
<houses note="&lt;&gt;&amp;&quot;&apos;&#65;&#x42; > '">&amp; > "<![CDATA[a < b & c]]><house note='/>"'></house></houses>
<!-- end -->
)";
	CHECK(CompareHouses(text, text).empty());
}

TEST_CASE("deeply_nested_xml_is_refused") {
	const auto nested = [](size_t levels) {
		std::string text = "<houses>";
		for (size_t level = 1; level < levels; ++level) {
			text += "<a>";
		}
		for (size_t level = 1; level < levels; ++level) {
			text += "</a>";
		}
		return text + "</houses>";
	};
	CHECK(CompareHouses(nested(1000), nested(1000)).empty());
	for (const size_t levels : {1001, 200000}) {
		const auto result = CompareHouseXml(nested(levels), kHouses);
		REQUIRE_FALSE(result);
		CHECK(result.error() == "the first file, byte 3005: elements are nested too deep");
	}
}
