#include "game/spawn_entry.h"

#include <catch2/catch_test_macros.hpp>

#include <vector>

namespace {
	constexpr auto kNpc = SpawnEntry::Kind::Npc;
	constexpr auto kRaw = SpawnEntry::Kind::Raw;
} // namespace

TEST_CASE("label_counts_equal_creatures", "[spawn_label]") {
	CHECK(SpawnLabel(std::vector<SpawnEntry>{{.name = "Valkyrie"}, {.name = "Valkyrie"}}) == "Valkyrie x2");
	CHECK(SpawnLabel(std::vector<SpawnEntry>{{.name = "Rat"}, {.name = "Rat"}, {.name = "Rat"}, {.name = "Wolf"}}) == "Rat x3, Wolf");
	CHECK(SpawnLabel({}) == "");
}

TEST_CASE("label_keeps_the_order_of_first_appearance", "[spawn_label]") {
	CHECK(SpawnLabel(std::vector<SpawnEntry>{{.name = "Wolf"}, {.name = "Rat"}, {.name = "Wolf"}, {.name = "Bat"}}) == "Wolf x2, Rat, Bat");
}

TEST_CASE("label_does_not_mix_a_monster_with_an_npc", "[spawn_label]") {
	CHECK(SpawnLabel(std::vector<SpawnEntry>{{.name = "Cobra"}, {.kind = kNpc, .name = "Cobra"}}) == "Cobra, Cobra");
}

TEST_CASE("text_parts_are_no_creatures", "[spawn_label]") {
	const std::vector<SpawnEntry> only_text{{.kind = kRaw, .raw_xml = "<!-- note -->"}};
	CHECK(SpawnLabel(only_text) == "");
	CHECK(FirstCreature(only_text) == nullptr);

	const std::vector<SpawnEntry> mixed{{.kind = kRaw, .raw_xml = "<!-- note -->"}, {.name = "Rat"}, {.name = "Wolf"}};
	CHECK(SpawnLabel(mixed) == "Rat, Wolf");
	CHECK(FirstCreature(mixed) == &mixed[1]);
}
