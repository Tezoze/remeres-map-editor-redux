#include "quest/quest_place_checks.h"
#include "support/quest_samples.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <format>
#include <map>
#include <string>
#include <tuple>
#include <vector>

using namespace rme::quest;
using namespace rme::quest::samples;

namespace {

	using Texts = std::vector<std::string>;

	/// Grass everywhere, except on these tiles.
	struct Land {
		std::map<std::tuple<int, int, int>, TileThings> tiles;

		Land& set(int x, int y, TileThings things) {
			tiles[{x, y, 7}] = std::move(things);
			return *this;
		}
		[[nodiscard]] TileThings at(const Position& position) const {
			const auto tile = tiles.find({position.x, position.y, position.z});
			return tile == tiles.end() ? TileThings{.ground = true, .blocked = false, .items = {100}} : tile->second;
		}
	};

	const TileThings NOTHING;
	const TileThings WALL{.ground = true, .blocked = true, .items = {100, 50}};
	/// Of useStep, at 1, 1, 7.
	const TileThings THING{.ground = true, .blocked = true, .items = {100, 9}};

	std::vector<Finding> check(const std::string& steps, const Land& land) {
		Sample sample;
		sample.server.npc("Kevin", "");
		sample.server.quest("q.lua", questFile(steps));
		return CheckPlaces(
			sample.book(),
			[&](const Position& at) { return land.at(at); },
			[](uint32_t item) { return std::format("item {}", item); }
		);
	}

	Texts textsOf(const std::vector<Finding>& findings) {
		Texts texts;
		for (const Finding& finding : findings) {
			REQUIRE(finding.kind == Finding::Kind::QuestFile);
			texts.push_back(finding.text);
		}
		return texts;
	}

} // namespace

TEST_CASE("thing_is_not_there", "[places]") {
	const std::vector<Finding> findings = check(useStep("Dig", "sets = { a = 1 }"), {});
	REQUIRE(textsOf(findings) == Texts{"there is no item 9 at 1, 1, 7 on this map"});
	CHECK(findings[0].quest == 40);
	REQUIRE(findings[0].places.size() == 1);
	const Finding::Place& place = findings[0].places[0];
	CHECK(place.what == "Dig");
	CHECK(place.at == Position(1, 1, 7));
	REQUIRE(place.source);
	CHECK(place.source->name == "quests/q.lua");
	CHECK(place.source->line == 2);
	CHECK(textsOf(check("{ name = \"Chest\", chest = { item = 5, at = { 3, 1, 7 } }, once = \"a\" },", {})).size() == 1);
	CHECK(textsOf(check("{ name = \"Door\", door = { item = 5, at = { 3, 1, 7 } }, needs = { a = 0 } },", {})).size() == 1);
}

TEST_CASE("no_ground", "[places]") {
	Land land;
	land.set(1, 1, THING).set(20, 5, NOTHING).set(21, 5, NOTHING).set(22, 5, NOTHING);
	CHECK(textsOf(check(walkStep("Walk", 20, "sets = { a = 1 }"), land)) == Texts{"there is no ground at 20, 5, 7 on this map"});
	const std::string use = useStep(
		"Use",
		"drops = { { id = 7, at = { 20, 5, 7 } } }, sets = { a = 1 }, teleport = { 21, 5, 7 }, otherwise = { teleport = { 22, 5, 7 } }"
	);
	CHECK(
		textsOf(check(use, land))
		== Texts{
			"there is no ground at 20, 5, 7 on this map",
			"there is no ground at 21, 5, 7 on this map",
			"there is no ground at 22, 5, 7 on this map",
		}
	);
	// Once for a step.
	const std::string twice = useStep(
		"Use",
		"drops = { { id = 7, at = { 20, 5, 7 } }, { id = 8, at = { 20, 5, 7 } } }, sets = { a = 1 }, teleport = { 20, 5, 7 }"
	);
	CHECK(textsOf(check(twice, land)).size() == 1);

	const std::vector<Finding> talk
		= check(talkStep("Sail", "{ words = \"a\", sets = { a = 1 } },\n{ words = \"b\", teleport = { 21, 5, 7 } }"), land);
	REQUIRE(textsOf(talk) == Texts{"there is no ground at 21, 5, 7 on this map"});
	CHECK(talk[0].places[0].what == "Sail");
	CHECK(talk[0].places[0].source->line == 3);
}

TEST_CASE("nobody_can_stand_there", "[places]") {
	Land walls;
	for (int x = 0; x <= 2; ++x) {
		for (int y = 0; y <= 2; ++y) {
			walls.set(x, y, x == 0 ? NOTHING : WALL);
		}
	}
	walls.set(1, 1, THING);
	const std::string use = useStep("Use", "sets = { a = 1 }");
	CHECK(textsOf(check(use, walls)) == Texts{"nobody can stand at 1, 1, 7 or next to it on this map"});
	Land one_free = walls;
	one_free.set(2, 2, {.ground = true, .blocked = false, .items = {100}});
	CHECK(check(use, one_free).empty());
	// On the thing itself, such as a hole.
	Land on_it = walls;
	on_it.set(1, 1, {.ground = true, .blocked = false, .items = {100, 9}});
	CHECK(check(use, on_it).empty());

	Land blocked;
	blocked.set(20, 5, WALL);
	CHECK(textsOf(check(walkStep("Walk", 20, "sets = { a = 1 }"), blocked)) == Texts{"nobody can stand at 20, 5, 7 on this map"});
}

TEST_CASE("right_place_gives_nothing", "[places]") {
	Land land;
	land.set(1, 1, THING);
	CHECK(check(
			  useStep("Use", "drops = { { id = 7, at = { 2, 2, 7 } } }, sets = { a = 1 }, teleport = { 20, 5, 7 }")
				  + walkStep("Walk", 20, "sets = { b = 1 }")
				  + talkStep("Talk", "{ words = \"a\", sets = { a = 2 }, teleport = { 20, 5, 7 } }")
				  + "{ name = \"Script\", script = \"q.lua\", sets = { c = 1 } },",
			  land
	)
			  .empty());
}
