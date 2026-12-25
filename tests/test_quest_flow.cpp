#include "quest/quest_flow.h"
#include "support/walked.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <format>
#include <map>
#include <string>
#include <vector>

using namespace rme::quest;
using namespace rme::quest::samples;

namespace {

	const std::string ARROW = "\xE2\x86\x92";

	std::vector<FlowRow> flowOf(const Walked& walked, uint32_t number) {
		return BuildFlow(walked.book, walked.quest(number), walked.walks, [](uint32_t item) { return std::format("item {}", item); });
	}

	std::vector<std::string> linesOf(const FlowLane& lane) {
		std::vector<std::string> lines;
		for (const FlowBox& box : lane.boxes) {
			lines.push_back(box.line);
		}
		return lines;
	}

	std::vector<std::string> labelsOf(const FlowRow& row) {
		std::vector<std::string> labels;
		for (const FlowLane& lane : row.lanes) {
			labels.push_back(lane.label);
		}
		return labels;
	}

	/// One row for each list, one lane for each number of boxes in it.
	std::vector<FlowRow> rowsOf(const std::vector<std::vector<size_t>>& rows) {
		std::vector<FlowRow> flow;
		for (const std::vector<size_t>& lanes : rows) {
			FlowRow& row = flow.emplace_back();
			for (const size_t boxes : lanes) {
				row.lanes.push_back({.label = row.lanes.empty() ? "" : "or", .boxes = std::vector<FlowBox>(boxes)});
			}
		}
		return flow;
	}

	constexpr FlowSizes SIZES{
		.box_width = 100,
		.box_height = 40,
		.gap = 10,
		.row_gap = 30,
		.title_height = 20,
		.label_height = 15,
		.margin = 0,
	};

	using Lines = std::vector<std::string>;

} // namespace

TEST_CASE("boxes_stand_in_the_order_of_the_walk", "[flow]") {
	const Walked walked(
		kevin(rule(words("b") + asks(40, "=", 1), sets(40, 2)) + rule(words("a") + asks(40, "=", 0), sets(40, 1) + gives("5"))),
		40
	);
	const std::vector<FlowRow> flow = flowOf(walked, 40);
	REQUIRE(flow.size() == 1);
	CHECK(flow[0].name == "Number 40");
	REQUIRE(flow[0].lanes.size() == 1);
	const FlowLane& lane = flow[0].lanes[0];
	CHECK(lane.label.empty());
	CHECK(lane.ordered);
	CHECK(linesOf(lane) == Lines{"say: hi, a", "say: hi, b"});
	CHECK(lane.boxes[0].step == walked.step(2));
	CHECK(lane.boxes[0].title == "Kevin");
	CHECK(lane.boxes[1].effect == std::format("40: 1 {} 2", ARROW));
}

TEST_CASE("repeats_become_one_box", "[flow]") {
	const Walked walked(
		kevin(rule(
			words("bones") + asks(234, "<", 20),
			"{ setQuestValue = { id = 234, value = { binary = { op = \"+\", lhs = { questValue = 234 }, rhs = 1 } } } }"
		)),
		234
	);
	const std::vector<FlowRow> flow = flowOf(walked, 234);
	REQUIRE(flow.at(0).lanes.at(0).boxes.size() == 1);
	CHECK(flow[0].lanes[0].boxes[0].times == 20);
	CHECK(flow[0].lanes[0].boxes[0].effect == std::format("234: 0 {} 20", ARROW));
}

TEST_CASE("rows_stand_in_the_order_of_their_first_move", "[flow]") {
	Sample sample = kevin(
		rule(words("a") + asks(50, "=", 0), sets(50, 1)) + rule(words("b") + asks(50, "=", 1) + asks(40, "=", 0), sets(40, 1))
		+ rule(words("c") + asks(40, "=", 1) + asks(50, "=", 9), sets(30, 1))
	);
	const Walked walked(sample, 40);
	const std::vector<FlowRow> flow = flowOf(walked, 40);
	REQUIRE(flow.size() == 3);
	CHECK(flow[0].name == "Number 50");
	CHECK(flow[1].name == "Number 40");
	// Nobody gets there.
	CHECK(flow[2].name == "Number 30");
	CHECK(walked.quest(40).rows[flow[0].row.value()].numbers.front() == 50);
}

TEST_CASE("branch_gets_its_own_lane", "[flow]") {
	const Walked walked(
		kevin(
			rule(words("start") + asks(9, "=", 0), sets(9, 1)) + rule(words("yes") + asks(9, "=", 1), sets(9, 2))
			+ rule(words("no") + asks(9, "=", 1), sets(9, 3)) + rule(words("good") + asks(9, "=", 2), sets(9, 4))
			+ rule(words("bad") + asks(9, "=", 3), sets(9, 5))
		),
		9
	);
	const std::vector<FlowRow> flow = flowOf(walked, 9);
	REQUIRE(flow.at(0).lanes.size() == 2);
	CHECK(labelsOf(flow[0]) == Lines{"", "or"});
	CHECK(linesOf(flow[0].lanes[0]) == Lines{"say: hi, start", "say: hi, yes", "say: hi, good"});
	// What both have in common is shown once.
	CHECK(linesOf(flow[0].lanes[1]) == Lines{"say: hi, no", "say: hi, bad"});
}

TEST_CASE("other_result_of_a_chance_is_shown", "[flow]") {
	const Walked walked(
		kevin(
			rule(words("smell") + asks(41, "=", 0), "{ setQuestValue = { id = 41, value = { random = { 1, 2 } } } }")
			+ rule(words("one") + asks(41, "=", 1), sets(41, 9)) + rule(words("two") + asks(41, "=", 2), sets(41, 9))
		),
		41
	);
	const std::vector<FlowRow> flow = flowOf(walked, 41);
	REQUIRE(flow.at(0).lanes.size() == 2);
	CHECK(flow[0].lanes[0].boxes.at(0).effect == std::format("41: 0 {} 1", ARROW));
	CHECK(flow[0].lanes[1].boxes.at(0).effect == std::format("41: 0 {} 2", ARROW));
}

TEST_CASE("needs_first_is_named", "[flow]") {
	Sample sample;
	const auto greets = [](int value) { return rule(GREETING + words("hi$") + asks(278, "=", value), ""); };
	sample.server.npc(
		"Kevin",
		greets(2) + greets(3) + rule(words("a") + asks(278, "=", 2), sets(40, 1)) + rule(words("a") + asks(278, "=", 3), sets(40, 2))
	);
	sample.server.npc("Umar", HELLO + rule(words("pass"), sets(278, 2)));
	sample.corrections.apart = {{40}, {278}};
	const Walked walked(sample, 40);
	const std::vector<FlowRow> flow = flowOf(walked, 40);
	CHECK(labelsOf(flow.at(0)) == Lines{"needs first: 278 = 2, from Umar", "needs first: 278 = 3"});
}

TEST_CASE("branch_with_the_same_needs_says_or", "[flow]") {
	const std::string opened = asks(327, "=", 1);
	Sample sample = kevin(
		rule(words("yes") + opened + asks(9, "=", 0), sets(9, 2)) + rule(words("no") + opened + asks(9, "=", 0), sets(9, 3))
		+ rule(words("good") + asks(9, "=", 2), sets(9, 4)) + rule(words("bad") + asks(9, "=", 3), sets(9, 5))
	);
	const std::vector<FlowRow> flow = flowOf(Walked(sample, 9), 9);
	CHECK(labelsOf(flow.at(0)) == Lines{"needs first: 327 = 1", "or"});
}

TEST_CASE("possible_at_once_stands_beside", "[flow]") {
	Walked walked(
		kevin(
			rule(words("a") + asks(41, "=", 0), sets(41, 1) + sets(40, 1)) + rule(words("b") + asks(42, "=", 0), sets(42, 1) + sets(40, 1))
			+ rule(words("c") + asks(41, "=", 1) + asks(42, "=", 1), sets(40, 5))
		),
		40
	);
	walked.book.quests.front().rows = {{.numbers = {40, 41, 42}, .steps = walked.quest(40).steps, .name = "All"}};
	const std::vector<FlowRow> flow = flowOf(walked, 40);
	REQUIRE(flow.size() == 1);
	const std::vector<FlowBox>& boxes = flow[0].lanes.at(0).boxes;
	REQUIRE(boxes.size() == 3);
	CHECK_FALSE(boxes[0].beside);
	CHECK(boxes[1].beside);
	CHECK_FALSE(boxes[2].beside);
}

TEST_CASE("unreached_is_last", "[flow]") {
	Walked walked(
		kevin(rule(words("uniform") + asks(232, "=", 6), sets(232, 7) + gives("5")) + rule(words("a") + asks(232, "=", 0), sets(232, 1))),
		232
	);
	std::vector<FlowRow> flow = flowOf(walked, 232);
	REQUIRE(flow.at(0).lanes.size() == 2);
	CHECK(labelsOf(flow[0]) == Lines{"", "not reached"});
	CHECK(flow[0].lanes[0].boxes.at(0).reached);
	CHECK_FALSE(flow[0].lanes[1].ordered);
	const FlowBox& box = flow[0].lanes[1].boxes.at(0);
	CHECK_FALSE(box.reached);
	CHECK(box.step == walked.step(1));
	CHECK(box.line.empty());
	CHECK(box.effect == "sets 232 to 7, gives item 5");

	// It stays so when the search stopped: 232 never gets there.
	walked.walks.complete = false;
	flow = flowOf(walked, 232);
	CHECK(labelsOf(flow[0]) == Lines{"", "not reached"});
}

TEST_CASE("stopped_search_has_its_own_lane", "[flow]") {
	Walked walked(sentAwayTooEarly(), 232);
	CHECK(labelsOf(flowOf(walked, 232).at(0)) == Lines{"", "not reached"});
	walked.walks.complete = false;
	CHECK(labelsOf(flowOf(walked, 232).at(0)) == Lines{"", "search stopped", "not reached"});
}

TEST_CASE("step_left_to_a_script_says_so", "[flow]") {
	Sample sample;
	sample.server.script("storm.lua", "local storm = 1");
	sample.server.quest(
		"q.lua",
		questFile(
			useStep("Dig", "needs = { a = 0 }, sets = { a = 1 }")
			+ "{ name = \"A storm\", script = \"scripts/storm.lua\", needs = { a = 1 } },\n"
		)
	);
	const Walked walked(sample, 40);
	CHECK(walked.walks.not_reached.empty());
	const std::vector<FlowRow> flow = flowOf(walked, 40);
	CHECK(labelsOf(flow.at(0)) == Lines{"", "done by a script"});
	const FlowBox& box = flow[0].lanes[1].boxes.at(0);
	CHECK(box.title == "A storm");
	CHECK(box.reached);
	CHECK_FALSE(box.certain);
}

TEST_CASE("row_is_named_by_the_mission_with_most_texts", "[flow]") {
	Sample sample;
	sample.server.quest(
		"q.lua",
		questFile(
			useStep("Dig", "needs = { a = 0 }, sets = { a = 1 }"),
			"log = { starts = { a = 1 }, missions = { { name = \"Access\", number = \"a\", texts = { [2] = \"x\" } }, "
			"{ name = \"Missions\", number = \"a\", texts = { [1] = \"x\", [2] = \"y\" } }, "
			"{ name = \"More\", number = \"a\", texts = { [1] = \"x\", [2] = \"y\" } } } }"
		)
	);
	CHECK(flowOf(Walked(sample, 40), 40).at(0).name == "Missions");
}

namespace {

	/// "Later" stands before "Sooner" in the log, and behind it for a player.
	const std::string TWO_MISSIONS
		= "log = { starts = { a = 1 }, missions = { { name = \"Later\", number = \"a\", texts = { [3] = \"x\", [4] = \"x\" } }, "
		  "{ name = \"Sooner\", number = \"a\", texts = { [1] = \"x\", [2] = \"x\" } }, "
		  "{ name = \"Never\", number = \"a\", texts = { [8] = \"x\" } } } }";

	const std::string MISSION_STEPS = useStep("Door", "needs = { b = 0 }, sets = { b = 1 }")
		+ useStep("One", "needs = { b = 1, a = 0 }, sets = { a = 1 }") + useStep("Two", "needs = { b = 1, a = 1 }, sets = { a = 2 }")
		+ useStep("Three", "needs = { b = 1, a = 2 }, sets = { a = 3 }");

	Walked withMissions(const std::string& steps) {
		return {withFile(questFile(steps, TWO_MISSIONS)), 40};
	}

	Lines namesOf(const std::vector<FlowRow>& flow) {
		Lines names;
		for (const FlowRow& row : flow) {
			names.push_back(row.name);
		}
		return names;
	}

	Lines titlesOf(const FlowLane& lane) {
		Lines titles;
		for (const FlowBox& box : lane.boxes) {
			titles.push_back(box.title);
		}
		return titles;
	}

} // namespace

TEST_CASE("missions_come_first", "[flow]") {
	const std::vector<FlowRow> flow = flowOf(withMissions(MISSION_STEPS), 40);
	// The door is the first thing a player does.
	CHECK(namesOf(flow) == Lines{"Sooner", "Later", "Other steps"});
	CHECK(titlesOf(flow.at(0).lanes.at(0)) == Lines{"One", "Two"});
	CHECK(flow[0].lanes[0].ordered);
	for (const FlowRow& row : flow) {
		CHECK_FALSE(row.row);
		CHECK(row.folds == (row.name == "Other steps"));
		CHECK_FALSE(row.folded);
	}
}

TEST_CASE("unreached_mission_is_last", "[flow]") {
	const std::vector<FlowRow> flow = flowOf(withMissions(useStep("Far", "needs = { a = 7 }, sets = { a = 8 }") + MISSION_STEPS), 40);
	CHECK(namesOf(flow) == Lines{"Sooner", "Later", "Never", "Other steps"});
	CHECK(labelsOf(flow.at(2)) == Lines{"not reached"});
}

TEST_CASE("loose_steps_share_a_group", "[flow]") {
	const std::vector<FlowRow> flow = flowOf(
		withMissions(
			MISSION_STEPS + walkStep("Page", 1, "needs = { c = 0 }, sets = { c = 1 }")
			+ walkStep("Lost", 2, "needs = { b = 7 }, sets = { b = 8 }")
		),
		40
	);
	REQUIRE(namesOf(flow) == Lines{"Sooner", "Later", "Other steps"});
	CHECK(labelsOf(flow[2]) == Lines{"", "not reached"});
	CHECK(titlesOf(flow[2].lanes[0]) == Lines{"Door", "Page"});
	CHECK_FALSE(flow[2].lanes[0].ordered);
	CHECK(TitleOf(flow[2]) == "Other steps (3, 1 not reached)");
	CHECK(TitleOf(flow[0]) == "Sooner");
}

TEST_CASE("loose_steps_of_two_ways_need_no_or", "[flow]") {
	const std::vector<FlowRow> flow = flowOf(
		withMissions(
			MISSION_STEPS + walkStep("Left", 1, "needs = { c = 0 }, sets = { c = 1 }")
			+ walkStep("Right", 2, "needs = { c = 0 }, sets = { c = 2 }")
		),
		40
	);
	CHECK(labelsOf(flow.at(2)) == Lines{""});
	CHECK(titlesOf(flow[2].lanes[0]) == Lines{"Door", "Left", "Right"});
}

TEST_CASE("possible_beside_the_walk_has_a_group", "[flow]") {
	const std::vector<FlowRow> flow = flowOf(
		withMissions(
			MISSION_STEPS + walkStep("Gate", 1, "needs = { a = { min = 2 } }, teleport = { 2, 2, 7 }")
			+ walkStep("Back", 2, "needs = { a = 3 }, sets = { a = 2 }")
		),
		40
	);
	REQUIRE(namesOf(flow) == Lines{"Sooner", "Later", "Other steps", "Also possible"});
	CHECK(labelsOf(flow[3]) == Lines{""});
	CHECK(titlesOf(flow[3].lanes[0]) == Lines{"Gate"});
	CHECK(flow[3].folds);
	CHECK(TitleOf(flow[3]) == "Also possible (1)");
	// It sets the number of a mission.
	CHECK(labelsOf(flow[0]) == Lines{"", "also possible"});
	CHECK(titlesOf(flow[0].lanes[1]) == Lines{"Back"});
}

TEST_CASE("group_says_what_is_possible", "[flow]") {
	const Walked walked = withMissions(MISSION_STEPS);
	std::vector<FlowRow> flow = flowOf(walked, 40);
	QuestPlay play(walked.book, walked.quest(40), {});
	MarkFlow(flow, play);
	CHECK(TitleOf(flow.at(2)) == "Other steps (1, 1 possible)");
	play.make(0);
	MarkFlow(flow, play);
	CHECK(TitleOf(flow.at(2)) == "Other steps (1)");
}

TEST_CASE("folded_row_has_only_a_title", "[flow]") {
	std::vector<FlowRow> rows = rowsOf({{2}, {3}, {1}});
	rows[1].folded = true;
	const FlowPicture picture = LayOutFlow(rows, 500, SIZES);
	REQUIRE(picture.boxes.size() == 3);
	CHECK(picture.boxes[2].row == 2);
	CHECK(picture.row_tops == std::vector<float>{0, 90, 140});
	CHECK(TitleAt(picture, 0, SIZES) == 0);
	CHECK(TitleAt(picture, 20, SIZES) == std::nullopt);
	CHECK(TitleAt(picture, 95, SIZES) == 1);
	CHECK(TitleAt(picture, 115, SIZES) == std::nullopt);
	CHECK(TitleAt(picture, 140, SIZES) == 2);
	CHECK(TitleAt({}, 0, SIZES) == std::nullopt);
}

TEST_CASE("computed_step_is_shown", "[flow]") {
	Sample sample = kevin(rule(words("a") + asks(40, "=", 0), sets(40, 1)));
	sample.server.script("tune.lua", onUse("id(9)", "player:setStorageValue(40, x and 1 or 0)"));
	const std::vector<FlowRow> flow = flowOf(Walked(sample, 40), 40);
	CHECK(labelsOf(flow.at(0)) == Lines{"", "see script"});
	const FlowBox& box = flow[0].lanes[1].boxes.at(0);
	CHECK_FALSE(box.certain);
	CHECK(box.reached);
}

TEST_CASE("rows_wrap", "[flow]") {
	const FlowPicture wide = LayOutFlow(rowsOf({{5}}), 1000, SIZES);
	const FlowPicture narrow = LayOutFlow(rowsOf({{5}}), 350, SIZES);
	REQUIRE(narrow.boxes.size() == 5);
	// Three, then two.
	CHECK(narrow.boxes[2].y == narrow.boxes[0].y);
	CHECK(narrow.boxes[2].x == 220);
	CHECK(narrow.boxes[3].x == narrow.boxes[0].x);
	CHECK(narrow.boxes[3].y == narrow.boxes[0].y + 50);
	CHECK(narrow.height == wide.height + 50);
	// Exactly wide enough.
	CHECK(LayOutFlow(rowsOf({{5}}), 540, SIZES).height == wide.height);
	CHECK(LayOutFlow(rowsOf({{5}}), 539, SIZES).height == wide.height + 50);
}

TEST_CASE("one_box_wider_than_the_window", "[flow]") {
	for (const float width : {60.0F, 0.0F, -5.0F}) {
		const FlowPicture picture = LayOutFlow(rowsOf({{3}}), width, SIZES);
		REQUIRE(picture.boxes.size() == 3);
		CHECK(picture.boxes[1].x == picture.boxes[0].x);
		CHECK(picture.boxes[2].y > picture.boxes[1].y);
	}
}

TEST_CASE("labels_and_rows_have_room", "[flow]") {
	FlowSizes sizes = SIZES;
	sizes.margin = 8;
	const FlowPicture picture = LayOutFlow(rowsOf({{1, 1}, {1}}), 500, sizes);
	CHECK(picture.row_tops == std::vector<float>{8, 163});
	CHECK(picture.boxes[0].x == 8);
	CHECK(picture.boxes[0].y == 28);
	// The gap, then the label "or".
	CHECK(picture.boxes[1].y == 28 + 40 + 10 + 15);
	CHECK(picture.boxes[2].row == 1);
	CHECK(picture.boxes[2].y == 183);
	CHECK(picture.height == 183 + 40 + 8);
	CHECK(LayOutFlow({}, 500, sizes).height == 16);
}

TEST_CASE("finds_the_box_under_the_pointer", "[flow]") {
	const FlowPicture picture = LayOutFlow(rowsOf({{2}, {1, 1}}), 500, SIZES);
	const FlowArea& last = picture.boxes.back();
	REQUIRE(BoxAt(picture, last.x + 1, last.y + 1) == &last);
	CHECK(last.row == 1);
	CHECK(last.lane == 1);
	CHECK(BoxAt(picture, picture.boxes[0].x + 100, picture.boxes[0].y) == nullptr);
	CHECK(BoxAt(picture, picture.boxes[1].x, picture.boxes[1].y) == &picture.boxes[1]);
	CHECK(BoxAt(picture, 50, 5) == nullptr);
}

TEST_CASE("boxes_have_pictures", "[flow]") {
	Sample sample = kevin(rule(words("a") + asks(14, "=", 1), sets(40, 1)));
	sample.server.script("quests.lua", chestTable(chest(1014, 14, 77) + chest(1015, 15, 88)));
	sample.server.script("tool.lua", onUse("id(3304)", whenNumber(40, 1, "player:setStorageValue(40, 2)")));
	sample.places.marked = {{.action_id = 1014, .item = 5, .at = {10, 10, 7}}};
	const Walked walked(sample, 40);
	std::vector<QuestPicture> pictures;
	for (const FlowRow& row : flowOf(walked, 40)) {
		for (const FlowLane& lane : row.lanes) {
			for (const FlowBox& box : lane.boxes) {
				pictures.push_back(box.picture);
			}
		}
	}
	CHECK(pictures == std::vector<QuestPicture>{{.npc = {}, .item = 5}, {.npc = "Kevin", .item = 0}, {.npc = {}, .item = 3304}});

	// A chest that is not on the map is shown by what is in it.
	const std::vector<FlowRow> single = SingleChests(walked.book, [](uint32_t item) { return std::format("item {}", item); });
	REQUIRE(single.size() == 1);
	CHECK(single[0].name == "Single chests");
	REQUIRE(single[0].lanes.size() == 1);
	CHECK_FALSE(single[0].lanes[0].ordered);
	REQUIRE(single[0].lanes[0].boxes.size() == 1);
	const FlowBox& box = single[0].lanes[0].boxes[0];
	CHECK(box.picture == QuestPicture{.npc = {}, .item = 88});
	CHECK(box.reached);
	CHECK(box.effect == "sets 15 to 1, gives item 88");
	CHECK(SingleChests({}, {}).empty());
}

TEST_CASE("finds_the_row_under_the_pointer", "[flow]") {
	const FlowPicture picture = LayOutFlow(rowsOf({{2}, {1}}), 500, SIZES);
	CHECK(RowAt(picture, 0) == 0);
	CHECK(RowAt(picture, picture.row_tops[1] - 1) == 0);
	CHECK(RowAt(picture, picture.row_tops[1]) == 1);
	CHECK(RowAt(picture, picture.height + 1) == std::nullopt);
	CHECK(RowAt(picture, -1) == std::nullopt);
	CHECK(RowAt({}, 0) == std::nullopt);
}

TEST_CASE("arrow_keys_move_between_boxes", "[flow]") {
	// Three boxes, then two; below them a row of one.
	const FlowPicture picture = LayOutFlow(rowsOf({{5}, {1}}), 350, SIZES);
	CHECK(NextBox(picture, 0, Direction::Right) == 1);
	CHECK(NextBox(picture, 2, Direction::Right) == 3);
	CHECK(NextBox(picture, 5, Direction::Right) == 5);
	CHECK(NextBox(picture, 3, Direction::Left) == 2);
	CHECK(NextBox(picture, 0, Direction::Left) == 0);
	CHECK(NextBox(picture, 1, Direction::Down) == 4);
	// Nothing stands below the third: the nearest one.
	CHECK(NextBox(picture, 2, Direction::Down) == 4);
	CHECK(NextBox(picture, 4, Direction::Down) == 5);
	CHECK(NextBox(picture, 5, Direction::Down) == 5);
	CHECK(NextBox(picture, 4, Direction::Up) == 1);
	CHECK(NextBox(picture, 5, Direction::Up) == 3);
	CHECK(NextBox(picture, 0, Direction::Up) == 0);
}

TEST_CASE("also_possible_has_its_own_lane", "[flow]") {
	const Walked walked(riddler(), 212);
	const std::vector<FlowRow> flow = flowOf(walked, 212);
	REQUIRE(labelsOf(flow.at(0)) == Lines{"", "also possible"});
	const FlowLane& lane = flow[0].lanes[1];
	CHECK_FALSE(lane.ordered);
	REQUIRE(lane.boxes.size() == 1);
	CHECK(lane.boxes[0].step == walked.step(4));
	CHECK(lane.boxes[0].reached);
	CHECK(lane.boxes[0].line == "go on: blue");
	CHECK(lane.boxes[0].effect == std::format("212: 2 {} 1", ARROW));
}

TEST_CASE("boxes_are_marked", "[flow]") {
	const Walked walked(riddler(), 212);
	std::vector<FlowRow> flow = flowOf(walked, 212);
	// The same step stands in a second lane, too.
	flow[0].lanes.push_back(flow[0].lanes[0]);
	CHECK(flow[0].lanes[0].boxes[0].mark == PlayMark::None);
	QuestPlay play(walked.book, walked.quest(212), {});
	play.make(0);
	play.make(0);
	play.make(1);
	MarkFlow(flow, play);
	const auto marks = [&](uint32_t step) {
		std::vector<std::pair<PlayMark, uint32_t>> found;
		for (const FlowLane& lane : flow[0].lanes) {
			for (const FlowBox& box : lane.boxes) {
				if (box.step == step) {
					found.emplace_back(box.mark, box.done);
				}
			}
		}
		return found;
	};
	using Marks = std::vector<std::pair<PlayMark, uint32_t>>;
	CHECK(marks(walked.step(1)) == Marks(2, {PlayMark::Done, 1}));
	CHECK(marks(walked.step(2)) == Marks(2, {PlayMark::Possible, 1}));
	CHECK(marks(walked.step(3)) == Marks(2, {PlayMark::Waiting, 0}));
	play.make(0);
	play.make(0);
	MarkFlow(flow, play);
	CHECK(marks(walked.step(2)) == Marks(2, {PlayMark::Done, 2}));
}

TEST_CASE("picture_of_a_place", "[flow]") {
	const Walked walked(
		withFile(questFile(
			talkStep("Talk", "{ words = \"a\", sets = { a = 1 } }") + useStep("Use", "sets = { a = 2 }, gives = { { id = 70 } }")
			+ "{ name = \"Chest\", chest = { item = 11, at = { 3, 1, 7 } }, once = \"b\" }, { name = \"Door\", door = { item = 12, at = { "
			  "9, 1, 7 } }, needs = { a = 1 } },\n"
			+ walkStep("Walk", 5, "sets = { a = 3 }, gives = { { id = 71 } }")
		)),
		40
	);
	std::map<std::string, QuestPicture> pictures;
	for (const FlowRow& row : flowOf(walked, 40)) {
		for (const FlowLane& lane : row.lanes) {
			for (const FlowBox& box : lane.boxes) {
				pictures[box.title] = box.picture;
			}
		}
	}
	CHECK(pictures.at("Talk") == QuestPicture{.npc = "Kevin", .item = 0});
	CHECK(pictures.at("Use") == QuestPicture{.npc = {}, .item = 9});
	CHECK(pictures.at("Chest") == QuestPicture{.npc = {}, .item = 11});
	CHECK(pictures.at("Door") == QuestPicture{.npc = {}, .item = 12});
	CHECK(pictures.at("Walk") == QuestPicture{.npc = {}, .item = 71});
}
