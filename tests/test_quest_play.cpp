#include "quest/quest_play.h"
#include "quest/quest_words.h"
#include "support/walked.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <format>
#include <map>
#include <optional>
#include <string>
#include <vector>

using namespace rme::quest;
using namespace rme::quest::samples;

namespace {

	using Steps = std::vector<uint32_t>;
	using Texts = std::vector<std::string>;
	using Numbers = std::map<uint32_t, int64_t>;

	std::string itemName(uint32_t item) {
		return std::format("item {}", item);
	}

	Steps possibleSteps(const QuestPlay& play) {
		Steps steps;
		for (const Move& move : play.possible()) {
			steps.push_back(move.step);
		}
		return steps;
	}

	/// The first way to do the step.
	void make(QuestPlay& play, uint32_t step) {
		const auto move = std::ranges::find(play.possible(), step, &Move::step);
		REQUIRE(move != play.possible().end());
		play.make(static_cast<size_t>(move - play.possible().begin()));
	}

	std::string missing(const QuestPlay& play, uint32_t step) {
		return MissingText(play.missingFor(step), itemName);
	}

	std::string dice(const std::string& var, int most = 20) {
		return std::format("{{ set = {{ var = \"{}\", value = {{ random = {{ 1, {} }} }} }} }},", var, most);
	}

	const std::string NOTHING_MISSING = "not possible now: it depends on the talk, on the player, or is already done";

	/// "a" sets 40 to 1. The chest for 14 stands behind a door that opens then.
	Sample guardedChest() {
		Sample sample = kevin(rule(words("a") + asks(40, "=", 0), sets(40, 1)) + rule(words("b") + asks(14, "=", 1), sets(40, 2)));
		sample.server.script("quests.lua", chestTable(chest(1014, 14, 5)));
		sample.places.marked = {{.action_id = 1014, .item = 9, .at = {10, 10, 7}}};
		sample.places.doors = {{.number = 40, .value = 1, .at = {11, 10, 7}}};
		return sample;
	}

} // namespace

TEST_CASE("plays_a_quest_to_its_end", "[play]") {
	const Walked walked(
		kevin(
			rule(words("a") + asks(40, "=", 0), sets(40, 1)) + rule(words("b") + asks(40, "=", 1), sets(40, 2))
			+ rule(words("c") + asks(40, "=", 2), sets(40, 3))
		),
		40
	);
	QuestPlay play(walked.book, walked.quest(40), {});
	for (uint32_t rule = 1; rule <= 3; ++rule) {
		CHECK(play.movesMade() == rule - 1);
		REQUIRE(possibleSteps(play) == Steps{walked.step(rule)});
		play.make(0);
	}
	CHECK(play.possible().empty());
	CHECK(play.isComplete());
	CHECK(play.state() == walked.walks.walks.at(0).moves.back().after);
	CHECK(play.timesDone(walked.step(1)) == 1);
}

TEST_CASE("you_choose_the_result", "[play]") {
	const Walked walked(
		kevin(
			rule(words("a") + asks(40, "=", 0), dice("amount", 3) + "{ setQuestValue = { id = 40, value = { session = \"amount\" } } },")
		),
		40
	);
	QuestPlay play(walked.book, walked.quest(40), {});
	REQUIRE(play.possible().size() == 3);
	CHECK(possibleSteps(play) == Steps(3, walked.step(1)));
	const auto two = std::ranges::find_if(play.possible(), [](const Move& move) { return move.after.numbers == Numbers{{40, 2}}; });
	REQUIRE(two != play.possible().end());
	play.make(static_cast<size_t>(two - play.possible().begin()));
	CHECK(play.state().numbers == Numbers{{40, 2}});
}

TEST_CASE("you_choose_the_side", "[play]") {
	const Walked walked(kevin(rule(words("a") + asks(40, "=", 0), sets(40, 1)) + rule(words("b") + asks(40, "=", 0), sets(40, 2))), 40);
	QuestPlay play(walked.book, walked.quest(40), {});
	CHECK(possibleSteps(play) == Steps{walked.step(1), walked.step(2)});
	make(play, walked.step(2));
	CHECK(play.possible().empty());
	const Missing other = play.missingFor(walked.step(1));
	CHECK(other.numbers == std::vector<Missing::Number>{{.test = {.number = 40, .compare = Compare::Equal, .value = 0}, .now = 2}});
	CHECK(missing(play, walked.step(1)) == "needs 40 = 0, now 2");
}

TEST_CASE("item_must_be_received_first", "[play]") {
	Sample sample = kevin(rule(words("present") + has(5), takes("5") + sets(40, 1)));
	sample.server.script("quests.lua", chestTable(chest(1014, 14, 5)));
	sample.places.marked = {{.action_id = 1014, .item = 9, .at = {10, 10, 7}}};
	sample.corrections.together = {{14, 40}};
	const Walked walked(sample, 40);
	QuestPlay play(walked.book, walked.quest(40), {});
	CHECK(possibleSteps(play) == Steps{walked.firstChest()});
	CHECK(missing(play, walked.step(1)) == "needs item 5");
	make(play, walked.firstChest());
	CHECK(StateLines(play.state(), play.given(), itemName) == Texts{"14 = 1", "has item 5"});
	CHECK(play.missingFor(walked.step(1)).empty());
	make(play, walked.step(1));
	CHECK(play.state().items.empty());
	CHECK(missing(play, walked.step(1)) == "needs item 5");
	// Opened already.
	CHECK(missing(play, walked.firstChest()) == NOTHING_MISSING);
}

TEST_CASE("door_with_two_conditions", "[play]") {
	Walked walked(guardedChest(), 40);
	// A door of the map asks for one value only.
	walked.book.steps[walked.firstChest()].door = StepDoor{
		.needs = {{.number = 40, .compare = Compare::GreaterEqual, .value = 1}, {.number = 41, .compare = Compare::LessEqual, .value = 3}},
		.on_map = std::nullopt
	};
	Given given;
	given.numbers[41] = 4;
	QuestPlay play(walked.book, walked.quest(40), given);
	CHECK(
		missing(play, walked.firstChest())
		== "the door in front of it is closed: 40 >= 1, now 0; the door in front of it is closed: 41 <= 3, now 4"
	);
	CHECK_FALSE(std::ranges::contains(play.possible(), walked.firstChest(), &Move::step));
}

TEST_CASE("door_guards_the_chest_while_playing", "[play]") {
	const Walked walked(guardedChest(), 40);
	QuestPlay play(walked.book, walked.quest(40), {});
	CHECK(possibleSteps(play) == Steps{walked.step(1)});
	CHECK(missing(play, walked.firstChest()) == "the door in front of it is closed: 40 = 1, now 0");
	make(play, walked.step(1));
	CHECK(possibleSteps(play) == Steps{walked.firstChest()});
}

TEST_CASE("talk_goes_on_while_playing", "[play]") {
	const Walked walked(riddler(), 212);
	QuestPlay play(walked.book, walked.quest(212), {});
	make(play, walked.step(1));
	make(play, walked.step(2));
	CHECK(possibleSteps(play) == Steps{walked.step(3), walked.step(4)});
	CHECK(play.possible()[0].goes_on);
	// The wrong answer leads back, and he asks no more.
	make(play, walked.step(4));
	CHECK(possibleSteps(play) == Steps{walked.step(2)});
	CHECK(missing(play, walked.step(3)) == NOTHING_MISSING);
	make(play, walked.step(2));
	make(play, walked.step(3));
	CHECK(play.state().numbers == Numbers{{212, 3}});
	CHECK(play.timesDone(walked.step(2)) == 2);
}

TEST_CASE("undo_goes_back", "[play]") {
	const Walked walked(riddler(), 212);
	QuestPlay play(walked.book, walked.quest(212), {});
	CHECK_FALSE(play.undo());
	make(play, walked.step(1));
	make(play, walked.step(2));
	const PlayState state = play.state();
	make(play, walked.step(3));
	CHECK(play.undo());
	CHECK(play.state() == state);
	CHECK(play.movesMade() == 2);
	CHECK(play.timesDone(walked.step(3)) == 0);
	// The talk is open again.
	CHECK(possibleSteps(play) == Steps{walked.step(3), walked.step(4)});
	CHECK(play.undo());
	CHECK(play.undo());
	CHECK_FALSE(play.undo());
	CHECK(possibleSteps(play) == Steps{walked.step(1)});
}

TEST_CASE("restart_is_like_new", "[play]") {
	const Walked walked(riddler(), 212);
	QuestPlay play(walked.book, walked.quest(212), {});
	make(play, walked.step(1));
	make(play, walked.step(2));
	play.restart();
	CHECK(play.state() == PlayState());
	CHECK(play.movesMade() == 0);
	CHECK(play.timesDone(walked.step(1)) == 0);
	CHECK(possibleSteps(play) == Steps{walked.step(1)});
	CHECK_FALSE(play.undo());
}

TEST_CASE("starts_with_what_was_given", "[play]") {
	const Walked walked(kevin(rule(words("a") + asks(40, "=", 0), sets(40, 1)) + rule(words("b") + asks(327, "=", 1), sets(40, 2))), 40);
	const std::vector<Given> starts = StartsOf(walked.walks);
	REQUIRE(starts.size() == 2);
	CHECK(starts[0] == Given());
	CHECK(starts[1].numbers == Numbers{{327, 1}});
	CHECK(possibleSteps(QuestPlay(walked.book, walked.quest(40), starts[0])) == Steps{walked.step(1)});
	const QuestPlay play(walked.book, walked.quest(40), starts[1]);
	CHECK(possibleSteps(play) == Steps{walked.step(1), walked.step(2)});
	CHECK(StateLines(play.state(), play.given(), itemName) == Texts{"327 = 1"});
}

TEST_CASE("says_what_is_missing", "[play]") {
	Sample sample = kevin(
		rule(words("a") + asks(232, "=", 0), sets(232, 1) + setsTopic(1)) + rule(words("b") + asks(232, "=", 6), sets(232, 7))
		+ rule(words("red") + topic(1), sets(232, 2))
	);
	sample.server.script("lever.lua", onUse("id(9)", whenNumber(232, 8, "player:setStorageValue(232, 9)")))
		.script("tune.lua", onUse("id(9)", "player:setStorageValue(232, x and 1 or 0)"));
	const Walked walked(sample, 232);
	QuestPlay play(walked.book, walked.quest(232), {});
	const auto scriptStep = [&](std::string_view name) {
		for (const uint32_t step : walked.quest(232).steps) {
			if (SourceOf(walked.book, step).name.ends_with(name)) {
				return step;
			}
		}
		FAIL(name);
		return 0U;
	};
	CHECK(missing(play, scriptStep("lever.lua")) == "needs 232 = 8, now not set");
	CHECK(missing(play, scriptStep("tune.lua")) == "a part of it cannot be read, see script");
	CHECK(missing(play, walked.step(3)) == NOTHING_MISSING);
	make(play, walked.step(1));
	CHECK(missing(play, walked.step(2)) == "needs 232 = 6, now 1");
}

TEST_CASE("long_game_does_not_run_dry", "[play]") {
	const std::string all = dice("amount") + dice("price") + dice("data") + dice("type") + dice("amount") + dice("price");
	const Walked walked(
		kevin(
			rule(
				words("count") + asks(40, "=", 0),
				"{ setQuestValue = { id = 41, value = { binary = { op = \"+\", lhs = { questValue = 41 }, rhs = 1 } } } },"
			)
			+ rule(words("dice") + asks(40, "=", 0), all + sets(40, 1))
		),
		40
	);
	QuestPlay play(walked.book, walked.quest(40), {});
	for (int i = 0; i < 25; ++i) {
		make(play, walked.step(1));
	}
	CHECK(std::ranges::contains(possibleSteps(play), walked.step(1)));
	CHECK_FALSE(play.isComplete());
	CHECK(play.state().numbers.at(41) == 25);
}

TEST_CASE("status_counts_steps", "[play]") {
	const Walked walked(
		kevin(
			rule(words("a") + asks(40, "=", 0), dice("amount", 3) + "{ setQuestValue = { id = 40, value = { session = \"amount\" } } },")
		),
		40
	);
	QuestPlay play(walked.book, walked.quest(40), {});
	CHECK(PlayStatus(play) == "0 steps done, 1 possible");
	play.make(0);
	CHECK(PlayStatus(play) == "1 step done. Nothing more is possible.");

	const std::string all = dice("amount") + dice("price") + dice("data") + dice("type") + dice("amount") + dice("price");
	const Walked endless(kevin(rule(words("a") + asks(40, "=", 0), all + sets(40, 1))), 40);
	CHECK(PlayStatus(QuestPlay(endless.book, endless.quest(40), {})) == "0 steps done, 1 possible. There may be more, the search stopped.");
}

TEST_CASE("choices_can_be_told_apart", "[play]") {
	const auto move = [](int64_t value, const std::string& word) {
		Move made;
		made.said = {word};
		made.numbers = {{.number = 40, .before = 0, .after = value}};
		return made;
	};
	const std::vector<Move> moves{move(1, "yes"), move(2, "yes"), move(1, "no")};
	const std::string arrow = "\xE2\x86\x92";
	CHECK(
		ResultChoices(std::vector{&moves[0], &moves[1], &moves[2]}, itemName)
		== Texts{"40: 0 " + arrow + " 1 (say: yes)", "40: 0 " + arrow + " 2", "40: 0 " + arrow + " 1 (say: no)"}
	);
}

TEST_CASE("plays_a_quest_file", "[play]") {
	const Walked walked(
		withFile(questFile(
			talkStep("Ask", "{ words = \"a\", needs = { a = 0 }, sets = { a = 1 } }")
			+ useStep("Dig", "needs = { a = 1 }, gives = { { id = 5 } }, sets = { a = 2 }", ", tool = 6")
			+ talkStep("Bring", "{ words = \"b\", needs = { a = 2 }, takes = { { id = 5 } }, sets = { a = 3 } }")
			+ talkStep("Errand", "{ words = \"c\", needs = { a = 3, b = 0 }, sets = { b = 1 } }")
		)),
		40
	);
	QuestPlay play(walked.book, walked.quest(40), {});
	CHECK(missing(play, walked.step("Dig")) == "needs 40 = 1, now 0");
	for (const char* name : {"Ask", "Dig", "Bring", "Errand"}) {
		REQUIRE(possibleSteps(play) == Steps{walked.step(name)});
		play.make(0);
	}
	CHECK(play.possible().empty());
	CHECK(play.state().numbers == Numbers{{40, 3}, {41, 1}});
	CHECK(play.state().items.empty());
	CHECK(play.undo());
	CHECK(play.undo());
	CHECK(play.state().items == Numbers{{5, 1}});
	CHECK(possibleSteps(play) == Steps{walked.step("Bring")});
}

TEST_CASE("unset_number_is_zero_at_a_place", "[play]") {
	const Walked walked(
		withFile(questFile(
			useStep("Use", "needs = { a = 0 }, sets = { a = 1 }")
			+ "{ name = \"Chest\", chest = { item = 5, at = { 3, 1, 7 } }, once = \"b\", gives = { { id = 7 } } },\n"
		)),
		40
	);
	QuestPlay play(walked.book, walked.quest(40), {});
	CHECK(possibleSteps(play) == Steps{walked.step("Use"), walked.step("Chest")});
	make(play, walked.step("Chest"));
	CHECK(play.state().numbers == Numbers{{41, 1}});
	// A chest opens once.
	CHECK(possibleSteps(play) == Steps{walked.step("Use")});
	CHECK(missing(play, walked.step("Chest")) == "needs 41 = 0, now 1");
}

TEST_CASE("first_step_at_a_place_wins", "[play]") {
	const auto possible = [](const Sample& sample) {
		const Walked walked(sample, 40);
		const QuestPlay play(walked.book, walked.quest(40), {});
		Texts titles;
		for (const uint32_t step : possibleSteps(play)) {
			titles.push_back(walked.book.steps[step].title);
		}
		return titles;
	};
	const std::string second = useStep("Second", "sets = { a = 2 }");
	CHECK(possible(withFile(questFile(useStep("First", "sets = { a = 1 }") + second))) == Texts{"First"});
	CHECK(possible(withFile(questFile(useStep("First", "needs = { a = 1 }, sets = { a = 3 }") + second))) == Texts{"Second"});
	CHECK(possible(withFile(questFile(useStep("First", "level = 500, sets = { a = 1 }") + second))) == Texts{"Second"});
	CHECK(possible(withFile(questFile(useStep("First", "sets = { a = 1 }", ", tool = 6") + second))) == Texts{"First", "Second"});
	Sample two_files;
	two_files.server.quest(
		"a.lua",
		"return { name = \"A\", numbers = { z = 80 }, steps = { " + useStep("Other", "sets = { z = 1 }") + " } }"
	);
	two_files.server.quest("b.lua", questFile(second));
	CHECK(possible(two_files).empty());
}

TEST_CASE("sail_can_be_done_again", "[play]") {
	const Walked walked(
		withFile(questFile(
			talkStep("Start", "{ words = \"a\", needs = { a = 0 }, sets = { a = 1 } }")
			+ talkStep("Sail", "{ words = \"sail\", needs = { a = 1 }, takes_money = 5, teleport = { 1, 1, 7 } }")
		)),
		40
	);
	QuestPlay play(walked.book, walked.quest(40), {});
	CHECK(possibleSteps(play) == Steps{walked.step("Start")});
	make(play, walked.step("Start"));
	make(play, walked.step("Sail"));
	make(play, walked.step("Sail"));
	CHECK(play.timesDone(walked.step("Sail")) == 2);
	CHECK(play.movesMade() == 3);
}

TEST_CASE("chest_of_a_file_behind_a_door", "[play]") {
	const Walked walked(
		withFile(questFile(
			talkStep("Start", "{ words = \"a\", needs = { a = 0 }, sets = { a = 1 } }")
			+ "{ name = \"Chest\", chest = { item = 5, at = { 3, 1, 7 } }, once = \"b\" }, { name = \"Door\", door = { item = 8, at = { 4, "
			  "1, 7 } }, needs = { a = 1 } },\n"
		)),
		40
	);
	QuestPlay play(walked.book, walked.quest(40), {});
	CHECK(possibleSteps(play) == Steps{walked.step("Start")});
	CHECK(missing(play, walked.step("Chest")) == "the door in front of it is closed: 40 = 1, now 0");
	make(play, walked.step("Start"));
	CHECK(possibleSteps(play) == Steps{walked.step("Chest"), walked.step("Door")});
}

TEST_CASE("counts_while_playing", "[play]") {
	const Walked walked(withFile(questFile(useStep("Dig", "adds = { a = 1, b = 5 }"))), 40);
	QuestPlay play(walked.book, walked.quest(40), {});
	for (int i = 0; i < 3; ++i) {
		REQUIRE(possibleSteps(play) == Steps{walked.step("Dig")});
		play.make(0);
	}
	CHECK(play.state().numbers == Numbers{{40, 3}, {41, 15}});
	CHECK(play.undo());
	CHECK(play.state().numbers == Numbers{{40, 2}, {41, 10}});
	QuestPlay full(walked.book, walked.quest(40), {.numbers = {{40, INT32_MAX}, {41, INT32_MAX - 2}}, .facts = {}});
	REQUIRE_FALSE(full.possible().empty());
	full.make(0);
	CHECK(full.state().numbers == Numbers{{41, INT32_MAX}});
}
