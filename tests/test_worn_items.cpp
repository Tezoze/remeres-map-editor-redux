#include "quest/worn_items.h"

#include "item_definitions/core/item_definition_types.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <cstdint>
#include <filesystem>
#include <format>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using namespace rme::quest;
using Catch::Matchers::ContainsSubstring;

namespace {

	const std::string BASE = R"(ItemCatalog(items: [
		Item(id: 10, name: "coin"),
		Item(id: 200, name: "necklace", slot_type: Necklace),
		Item(id: 201, name: "boots", slot_type: Feet),
		Item(id: 202, name: "sword", weapon_type: Sword),
		Item(id: 203, name: "shield", weapon_type: Shield),
		Item(id: 204, name: "bow", slot_type: "two-handed", weapon_type: Distance),
		Item(id: 205, name: "more boots", slot_type: Feet),
		Item(id: 206, name: "axe", weapon_type: Axe),
	]))";

	/// Of files that exist only here, in their order.
	ServerItems listOf(const std::vector<std::pair<std::string, std::string>>& files) {
		std::vector<fs::path> paths;
		std::map<fs::path, std::string> texts;
		for (const auto& [name, text] : files) {
			paths.emplace_back(name);
			texts[name] = text;
		}
		return ReadItemList(paths, [&](const fs::path& path) { return std::optional(texts.at(path)); });
	}

	WornKind kindOf(std::string_view fields) {
		const ServerItems list = listOf({{"items.ron", std::format("ItemCatalog(items: [Item(id: 300, name: \"thing\", {})])", fields)}});
		INFO(fields << ": " << list.error);
		REQUIRE(list.isKnown());
		return list.items.at(300);
	}

	std::string mistakeOfLast(const std::vector<uint32_t>& wears) {
		const ServerItems list = listOf({{"items.ron", BASE}});
		REQUIRE(list.isKnown());
		return WornMistake(wears, wears.size() - 1, list).value_or("");
	}

} // namespace

TEST_CASE("slots_as_on_the_server", "[quest]") {
	const std::vector<std::pair<std::string, uint32_t>> slots{
		{"slot_type: Head", SLOTP_HEAD},
		{"slot_type: Necklace", SLOTP_NECKLACE},
		{"slot_type: Backpack", SLOTP_BACKPACK},
		{"slot_type: Body", SLOTP_ARMOR},
		{"slot_type: Legs", SLOTP_LEGS},
		{"slot_type: Feet", SLOTP_FEET},
		{"slot_type: Ring", SLOTP_RING},
		{"slot_type: \"ammo\"", SLOTP_AMMO},
		{"slot_type: \"ammo\", weapon_type: Ammunition", SLOTP_AMMO},
		{"weapon_type: Ammunition", SLOTP_AMMO},
		{"weapon_type: Sword", SLOTP_HAND},
		{"weapon_type: Shield", SLOTP_HAND},
		{"weapon_type: Wand", SLOTP_HAND},
		// Without a weapon it is only held.
		{"slot_type: \"two-handed\"", 0},
		{"slot_type: \"hand\"", 0},
		{"slot_type: \"nonsense\"", 0},
		{"weapon_type: Nonsense", 0},
		{"weight: 5", 0},
	};
	for (const auto& [fields, expected] : slots) {
		INFO(fields);
		const WornKind kind = kindOf(fields);
		CHECK(kind.slots == expected);
		CHECK_FALSE(kind.both_hands);
		CHECK(kind.name == "thing");
	}
	for (const char* fields : {"slot_type: \"two-handed\", weapon_type: Distance", "slot_type: \" Two-Handed \", weapon_type: Axe"}) {
		INFO(fields);
		CHECK(kindOf(fields).slots == SLOTP_HAND);
		CHECK(kindOf(fields).both_hands);
	}
}

TEST_CASE("changes_of_a_version_count", "[quest]") {
	const ServerItems list = listOf(
		{{"items.ron", BASE},
		 {"item_changes.ron",
		  R"(ItemChanges(changed: [Change(id: 200, slot_type: Ring)], added: [Item(id: 300, name: "hat", slot_type: Head)]))"}}
	);
	INFO(list.error);
	REQUIRE(list.isKnown());
	CHECK(list.items.at(200).slots == SLOTP_RING);
	CHECK(list.items.at(300).slots == SLOTP_HEAD);
	CHECK(list.items.at(201).slots == SLOTP_FEET);
}

TEST_CASE("item_files_with_a_mistake", "[quest]") {
	const std::vector<fs::path> path{fs::path("data") / "items.ron"};
	const ServerItems missing = ReadItemList(path, [](const fs::path&) { return std::nullopt; });
	CHECK_FALSE(missing.isKnown());
	CHECK_THAT(missing.error, ContainsSubstring("items.ron"));

	const ServerItems broken = listOf({{"items.ron", BASE}, {"item_changes.ron", "ItemChanges(changed: ["}});
	CHECK_FALSE(broken.isKnown());
	CHECK_THAT(broken.error, ContainsSubstring("item_changes.ron"));

	const ServerItems empty = listOf({{"items.ron", "ItemCatalog(items: [])"}});
	CHECK_FALSE(empty.isKnown());
	CHECK(empty.error == "items.ron: there is no item in it");
}

TEST_CASE("mistakes_in_the_words_of_the_server", "[quest]") {
	CHECK(mistakeOfLast({9}) == "there is no item 9");
	CHECK(mistakeOfLast({10}) == "nobody can wear the item 10 (coin)");
	CHECK(mistakeOfLast({201, 205}) == "nobody can wear the item 205 (more boots) and the item 201 (boots) at once");
	CHECK(mistakeOfLast({204, 203}) == "nobody can wear the item 203 (shield) and the item 204 (bow) at once");
	CHECK(mistakeOfLast({203, 204}) == "nobody can wear the item 204 (bow) and the item 203 (shield) at once");
	CHECK(mistakeOfLast({202, 203, 206}) == "nobody can wear the item 206 (axe) and the item 202 (sword) at once");
	// One that stands there twice takes two hands.
	CHECK(mistakeOfLast({202, 202, 203}) == "nobody can wear the item 203 (shield) and the item 202 (sword) at once");

	for (const std::vector<uint32_t>& fine :
		 {std::vector<uint32_t>{202, 203}, {202, 203, 200}, {202, 203, 200, 201}, {204, 200}, {9, 10, 201}}) {
		CHECK(mistakeOfLast(fine).empty());
	}
	CHECK_FALSE(WornMistake(std::vector<uint32_t>{9}, 0, {}));
}

TEST_CASE("what_can_be_worn", "[quest]") {
	const ServerItems list = listOf({{"items.ron", BASE}});
	for (const uint32_t id : {201u, 202u, 203u, 204u}) {
		CHECK(CanBeWorn(id, list));
	}
	CHECK_FALSE(CanBeWorn(10, list));
	CHECK_FALSE(CanBeWorn(9, list));
	CHECK(CanBeWorn(10, {}));
}
