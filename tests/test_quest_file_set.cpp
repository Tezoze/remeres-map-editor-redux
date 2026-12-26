#include "quest/quest_file_set.h"
#include "support/quest_samples.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <algorithm>
#include <format>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

using namespace rme::quest;
using namespace rme::quest::samples;
using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::EndsWith;

namespace {

	const std::string ANY_RULE = rule(GREETING, "{ say = \"Hello.\" }");

	/// A server where Kevin can talk.
	Server withKevin() {
		Server server;
		server.npc("Kevin", ANY_RULE);
		return server;
	}

	std::string quest(const std::string& fields) {
		return "return {\nname = \"The Key\",\n" + fields + "\n}";
	}
	const std::string NUMBERS = "numbers = { a = 50, b = 51 }, uses = { c = 60 },\n";

	/// A quest whose one step stands in line 4.
	std::string withStep(const std::string& step) {
		return quest(NUMBERS + "steps = { { name = \"One\", " + step + " } }");
	}
	std::string withAnswer(const std::string& answer) {
		return withStep("npc = \"kevin\", answers = { { words = \"x\", " + answer + " } }");
	}

	/// The only problem of a server whose only quest is `text`.
	std::string problemOf(Server server, const std::string& text) {
		server.quest("key.lua", text);
		const QuestFileSet set = server.questFiles();
		CHECK(set.quests.empty());
		REQUIRE_FALSE(set.problems.empty());
		CHECK_THAT(set.problems[0].error.message, EndsWith("This quest is left out."));
		return set.problems[0].error.message;
	}

	/// The notes of a server whose only quest is `text`.
	std::vector<QuestFileNote> notesOf(Server server, const std::string& text) {
		server.quest("key.lua", text);
		const QuestFileSet set = server.questFiles();
		for (const FileProblem& problem : set.problems) {
			UNSCOPED_INFO(problem.error.message);
		}
		REQUIRE(set.quests.size() == 1);
		return set.notes;
	}

} // namespace

TEST_CASE("mistake_leaves_out_one_quest", "[quest]") {
	Server server = withKevin();
	server.quest("a.lua", "return {\nname = \"A\",\nsteps = {\n}").quest("b.lua", withAnswer("sets = { a = 1 }"));
	const QuestFileSet set = server.questFiles();
	REQUIRE(set.quests.size() == 1);
	CHECK(set.quests[0].name == "The Key");
	CHECK(set.quests[0].file == 1);
	REQUIRE(set.files.size() == 2);
	CHECK(set.files[1].relative == "quests/b.lua");
	REQUIRE(set.problems.size() == 1);
	CHECK(set.problems[0].file == 0);
	CHECK(set.problems[0].error.line == 1);
	CHECK_THAT(set.problems[0].error.message, EndsWith("This quest is left out."));
}

TEST_CASE("file_that_cannot_be_opened_is_left_out", "[quest]") {
	ServerFiles files;
	files.quests.push_back({.path = "a.lua", .relative = "quests/a.lua", .layer = 0});
	const ReadFile nothing = [](const std::filesystem::path&) { return std::nullopt; };
	const QuestFileSet set = ReadQuestFiles(files, nothing, {}, {}, {});
	REQUIRE(set.problems.size() == 1);
	CHECK_THAT(set.problems[0].error.message, ContainsSubstring("cannot be read"));
}

TEST_CASE("reading_quests_stops_on_request", "[quest]") {
	const Server server = withKevin().quest("a.lua", withAnswer("sets = { a = 1 }"));
	std::stop_source stop;
	stop.request_stop();
	CHECK(ReadQuestFiles(server.files(), server.reader(), server.npcs(), {}, stop.get_token()).quests.empty());
}

TEST_CASE("quest_compared_with_itself", "[quest]") {
	const std::vector<std::pair<std::string, std::string>> wrong{
		{quest("numbers = { a = 5, b = 5 }, steps = {}"), "are the same number, 5"},
		{quest("numbers = { a = 5 }, uses = { a = 6 }, steps = {}"), "is in \"numbers\" and in \"uses\""},
		{withAnswer("sets = { c = 1 }"), "step \"One\": \"c\" is only in \"uses\" and cannot be set"},
		{withStep("script = \"x.lua\", sets = { c = 1 }"), "is only in \"uses\""},
		{withStep("npc = \"Bob\", answers = {}"), "there is no NPC \"Bob\" in this version"},
		{withAnswer("after = \"q\""), "never asks \"q\""},
		{withAnswer("asks = \"q\", ends = true"), "\"asks\" does not go with"},
		{withAnswer("asks = \"q\", teleport = { 1, 1, 7 }"), "\"asks\" does not go with"},
		{withStep("npc = \"Kevin\", answers = { { words = \"\xC3\xA4x\" } }"), "must start with a letter"},
		{withStep("npc = \"Kevin\", answers = { { words = \"x\xE2\x82\xAC\" } }"), "no player can type"},
		{withAnswer("says = \"%X\""), "\"%X\" would not be said"},
		{withAnswer("says = \"" + std::string(256, 'x') + "\""), "at most 255 are said"},
		{withAnswer("says = \"%N" + std::string(226, 'x') + "\""), "can have 256 characters"},
		{withAnswer("has = { { id = 7 } }, takes = { { id = 7 } }"), "the item 7 is kept and taken"},
		{withAnswer("wears = { { id = 7 }, { id = 8 }, { id = 7 } }"), "the item 7 is worn twice"},
		{withStep("use = { on = 5, at = { 1, 1, 7 } }, wears = { { id = 7 }, { id = 7 } }"), "the item 7 is worn twice"},
		{withAnswer("wears = { { id = 7 } }, takes = { { id = 7 } }"), "the item 7 is kept and taken, it would count twice"},
		{withStep("use = { on = 5, at = { 1, 1, 7 } }, wears = { { id = 7 } }, takes = { { id = 7 } }"),
		 "the item 7 is kept and taken, it would count twice"},
		{withAnswer("has = { { id = 3031 } }, takes_money = 5"), "is kept and taken"},
		{withAnswer("takes = { { id = 3031 } }, takes_money = 5"), "coins next to \"takes_money\""},
		{withAnswer("takes = { { id = 7, key = 1 }, { id = 7 } }"), "with and without \"key\" or \"fluid\""},
		{withAnswer("takes = { { id = 7, text = \"x\" } }"), "are only for items that are given"},
		{withAnswer("has = { { id = 7, inside = { { id = 8 } } } }"), "are only for items that are given"},
		{withStep("chest = { item = 1, at = { 1, 1, 7 } }, once = \"c\""), "is only in \"uses\""},
		{withStep("chest = { item = 1, at = { 1, 1, 7 } }, once = \"a\", sets = { a = 2 }"), "is in \"once\" and in \"sets\""},
		{withStep("walk = { at = { 1, 1, 7 } }, teleport = { 1, 1, 7 }"), "leads onto a walk step"},
		{withStep("walk = { at = { 1, 1, 7 } }, otherwise = { teleport = { 1, 1, 7 } }"), "leads onto a walk step"},
		{withStep("walk = { at = { 1, 1, 7 } } }, { name = \"Two\", walk = { at = { 2, 1, 7 } }, teleport = { 1, 1, 7 }"),
		 "step \"Two\": the teleport to 1, 1, 7 leads onto a walk step"},
		{withStep("door = { item = 5, at = { 1, 1, 7 } } }, { name = \"Two\", use = { on = 5, at = { 1, 1, 7 } }"),
		 "is already used in another way, in the step \"One\""},
	};
	for (const auto& [text, part] : wrong) {
		INFO(text);
		CHECK_THAT(problemOf(withKevin(), text), ContainsSubstring(part));
	}
}

TEST_CASE("worn_items_are_compared_with_the_item_list", "[quest]") {
	const std::string items = R"(ItemCatalog(items: [
		Item(id: 5, name: "lever"),
		Item(id: 10, name: "coin"),
		Item(id: 200, name: "necklace", slot_type: Necklace),
		Item(id: 201, name: "boots", slot_type: Feet),
		Item(id: 203, name: "shield", weapon_type: Shield),
		Item(id: 204, name: "bow", slot_type: "two-handed", weapon_type: Distance),
		Item(id: 205, name: "more boots", slot_type: Feet),
	]))";
	const std::string use = "use = { on = 5, at = { 1, 1, 7 } }, ";
	const std::vector<std::pair<std::string, std::vector<std::string>>> wrong{
		{"wears = { { id = 9 } }", {"there is no item 9"}},
		{"wears = { { id = 10 } }", {"nobody can wear the item 10 (coin)"}},
		{"wears = { { id = 201 }, { id = 205 } }", {"nobody can wear the item 205 (more boots) and the item 201 (boots) at once"}},
		{"wears = { { id = 204 }, { id = 203 } }", {"nobody can wear the item 203 (shield) and the item 204 (bow) at once"}},
		// Only the first of the two says what else is wrong with it.
		{"wears = { { id = 10 }, { id = 10 } }", {"nobody can wear the item 10 (coin)", "the item 10 is worn twice"}},
		{"wears = { { id = 9 } }, takes = { { id = 9 } }", {"the item 9 is kept and taken, it would count twice", "there is no item 9"}},
		{"wears = { { id = 200 }, { id = 200 } }, takes = { { id = 200 } }",
		 {"the item 200 is kept and taken, it would count twice",
		  "the item 200 is kept and taken, it would count twice",
		  "the item 200 is worn twice"}},
	};
	for (const auto& [fields, expected] : wrong) {
		for (const std::string& text : {withAnswer(fields), withStep(use + fields)}) {
			INFO(text);
			const QuestFileSet set = withKevin().items(items).quest("key.lua", text).questFiles();
			CHECK(set.quests.empty());
			std::vector<std::string> messages;
			for (const FileProblem& problem : set.problems) {
				CHECK(problem.error.line == 4);
				messages.push_back(problem.error.message);
			}
			std::vector<std::string> full;
			for (const std::string& message : expected) {
				full.push_back(std::format("step \"One\": {}{}", message, LEFT_OUT));
			}
			CHECK(messages == full);
		}
	}
	const std::string fine = "wears = { { id = 200 }, { id = 201 }, { id = 203 } }";
	CHECK(withKevin().items(items).quest("key.lua", withAnswer(fine)).questFiles().problems.empty());
}

TEST_CASE("unknown_item_list_claims_nothing", "[quest]") {
	for (const char* fields : {"wears = { { id = 9 } }", "wears = { { id = 201 }, { id = 205 } }"}) {
		INFO(fields);
		CHECK(withKevin().quest("key.lua", withAnswer(fields)).questFiles().problems.empty());
	}
}

TEST_CASE("right_quests_have_no_mistakes", "[quest]") {
	const std::vector<std::string> right{
		withAnswer("asks = \"q\" }, { words = \"yes$\", after = \"q\""),
		withAnswer("says = \"%N, it is %T\""),
		withAnswer("says = \"%N" + std::string(225, 'x') + "\""),
		// Another key of the same kind.
		withAnswer("has = { { id = 7, key = 1 } }, takes = { { id = 7, key = 2 } }"),
		withAnswer("has = { { id = 7, count = 2 } }, wears = { { id = 7 } }"),
		withAnswer("has = { { id = 7, fluid = \"water\" } }, takes = { { id = 7, fluid = \"wine\" } }"),
		withStep("door = { item = 5, at = { 1, 1, 7 } } }, { name = \"Two\", door = { item = 5, at = { 1, 1, 7 } }"),
		withStep("door = { item = 5, at = { 1, 1, 7 } } }, { name = \"Two\", use = { on = 5, at = { 1, 1, 7 }, tool = 9 }"),
		withStep("door = { item = 5, at = { 1, 1, 7 } } }, { name = \"Two\", use = { on = 5, at = { 1, 2, 7 } }"),
	};
	for (const std::string& text : right) {
		INFO(text);
		CHECK(notesOf(withKevin(), text).empty());
	}
}

TEST_CASE("quest_compared_with_those_before", "[quest]") {
	const auto together = [](const std::string& first, const std::string& second) {
		return withKevin().quest("a.lua", first).quest("b.lua", second).questFiles();
	};
	const std::string first
		= quest("numbers = { a = 70 }, steps = { { name = \"C\", chest = { item = 5, at = { 1, 1, 7 } }, once = \"a\" } }");
	const auto problem = [&](const std::string& second) {
		const QuestFileSet set = together(first, second);
		CHECK(set.quests.size() == 1);
		REQUIRE(set.problems.size() == 1);
		CHECK(set.problems[0].file == 1);
		return set.problems[0].error.message;
	};
	CHECK_THAT(problem(quest("numbers = { x = 70 }, steps = {}")), ContainsSubstring("the number 70 already belongs to \"The Key\""));
	CHECK_THAT(
		problem(withStep("use = { on = 5, at = { 1, 1, 7 } }")),
		ContainsSubstring("the item 5 at 1, 1, 7 already belongs to \"The Key\"")
	);
	CHECK(together(first, withStep("use = { on = 6, at = { 1, 1, 7 } }")).quests.size() == 2);
	// Two files may use the same thing, only a chest or a door is owned.
	const std::string use = withStep("use = { on = 5, at = { 1, 1, 7 } }");
	CHECK(together(use, quest("steps = { { name = \"U\", use = { on = 5, at = { 1, 1, 7 } } } }")).quests.size() == 2);
	// One that is left out has nothing.
	CHECK(together("return {}", quest("numbers = { x = 50 }, steps = {}")).quests.size() == 1);
}

TEST_CASE("npc_without_a_talk", "[quest]") {
	Server server;
	server.npcFile("Kevin.lua", "local npc = NpcType(\"Kevin\")\nnpc:register()\n");
	CHECK_THAT(problemOf(server, withAnswer("level = 1")), ContainsSubstring("has no talk that a quest could join"));
	Server repeats;
	repeats.npc("Kevin", rule(GREETING, "{ repeatPrevious = true }"));
	CHECK_THAT(problemOf(repeats, withAnswer("level = 1")), ContainsSubstring("the first rule of kevin is repeatPrevious"));
}

TEST_CASE("npc_that_cannot_be_read_stops_no_quest", "[quest]") {
	const std::string text = withAnswer("sets = { a = 1 }");
	Server broken;
	broken.npcFile("Kevin.lua", "local npc = NpcType(\"Kevin\"");
	const std::vector<QuestFileNote> not_found = notesOf(broken, text);
	REQUIRE(not_found.size() == 1);
	CHECK_THAT(not_found[0].text, ContainsSubstring("\"kevin\" was not found, but not every NPC file can be read"));
	CHECK(not_found[0].line == 4);
	CHECK(not_found[0].step.empty());
	// The server refuses a quest whose NPC does not exist.
	CHECK_FALSE(not_found[0].unread);

	Server made;
	made.npcFile("Kevin.lua", "local npc = NpcType(\"Kevin\")\nnpc:dialogue(makeTalk())\n");
	const std::vector<QuestFileNote> not_read = notesOf(made, text);
	REQUIRE(not_read.size() == 1);
	CHECK(not_read[0].text == "kevin has more answers in a script that cannot be read, they are not shown");
	CHECK(not_read[0].line == 4);
	CHECK(not_read[0].step.empty());
	CHECK(not_read[0].unread);

	Server empty;
	empty.npc("Kevin", "");
	CHECK(notesOf(empty, text).empty());
}

TEST_CASE("npc_is_noted_once", "[quest]") {
	const std::string steps = "steps = {\n{ name = \"One\", npc = \"kevin\", answers = { { words = \"x\" } } },\n"
							  "{ name = \"Two\", npc = \"kevin\", answers = { { words = \"y\" } } },\n"
							  "{ name = \"Three\", npc = \"Kevin\", answers = { { words = \"z\" } } } }";
	for (const std::string npc : {"local npc = NpcType(\"Kevin\")\nnpc:dialogue(makeTalk())\n", "local npc = NpcType(\"Kevin\""}) {
		INFO(npc);
		Server server;
		server.npcFile("Kevin.lua", npc);
		const std::vector<QuestFileNote> notes = notesOf(server, quest(steps));
		REQUIRE(notes.size() == 1);
		CHECK(notes[0].line == 4);
	}
}

TEST_CASE("notes_do_not_stop_a_quest", "[quest]") {
	const auto log = [](const std::string& answer, const std::string& mission) {
		return quest(
			NUMBERS + "steps = { { name = \"One\", npc = \"Kevin\", answers = { { words = \"x\", " + answer
			+ " } } } }, log = { starts = { a = 1 }, missions = { " + mission + " } }"
		);
	};
	const std::string mission = "{ name = \"M\", number = \"a\", texts = { [1] = \"t\", [3] = \"t\" } }";
	struct Case {
		std::string text;
		std::string step;
		std::string part;
	};
	const std::vector<Case> cases{
		{withAnswer("asks = \"q\""), "One", "nobody can answer the question \"q\""},
		{log("sets = { a = 2 }", mission), "One", "the log has no text for \"a\" = 2, in the mission \"M\""},
		{withStep("use = { on = 5, at = { 1, 1, 7 } }, gives_money = 1"), "One", "can repeat this step"},
		{withStep("use = { on = 5, at = { 1, 1, 7 } }, gives_experience = 1"), "One", "can repeat this step"},
		{withStep("use = { on = 5, at = { 1, 1, 7 } }, needs = { a = 1 }, sets = { a = 1 }, gives_money = 1"),
		 "One",
		 "can repeat this step"},
		{withStep("script = \"scripts/actions/no.lua\""), "One", "there is no script scripts/actions/no.lua"},
		{withStep("script = \"npc/scripts/nobody.lua\""), "One", "there is no script npc/scripts/nobody.lua"},
		{withAnswer("says = \"5 \xE2\x82\xAC\""), "One", "the client cannot show \"\xE2\x82\xAC\""},
		{log("sets = { a = 1 }", "{ name = \"\xE2\x82\xAC\", number = \"a\", texts = { [1] = \"t\" } }"), "", "the client cannot show"},
	};
	for (const auto& [text, step, part] : cases) {
		INFO(text);
		const std::vector<QuestFileNote> notes = notesOf(withKevin(), text);
		REQUIRE(notes.size() == 1);
		CHECK(notes[0].file == 0);
		CHECK(notes[0].line == 4);
		CHECK(notes[0].step == step);
		CHECK_FALSE(notes[0].unread);
		CHECK_THAT(notes[0].text, ContainsSubstring(part));
	}
	Server scripted = withKevin();
	scripted.script("actions/rake.lua", "");
	const std::vector<std::string> fine{
		log("sets = { a = 1 }", mission),
		log("sets = { a = 4 }", mission),
		withStep("use = { on = 5, at = { 1, 1, 7 } }, needs = { a = 0 }, sets = { a = 1 }, gives_money = 1"),
		withStep("use = { on = 5, at = { 1, 1, 7 } }, takes_money = 1, gives_money = 1"),
		withStep("chest = { item = 5, at = { 1, 1, 7 } }, once = \"a\", gives_money = 1"),
		withStep("script = \"scripts/actions/rake.lua\""),
		withStep("script = \"npc/scripts/Kevin.lua\""),
	};
	for (const std::string& text : fine) {
		INFO(text);
		CHECK(notesOf(scripted, text).empty());
	}
}

TEST_CASE("mistakes_of_counting", "[quest]") {
	struct Case {
		std::string text;
		std::string part;
	};
	const std::string chest = "chest = { item = 5, at = { 1, 1, 7 } }, once = \"a\", ";
	const std::vector<Case> cases{
		{withAnswer("adds = { c = 1 }"), "step \"One\": \"c\" is only in \"uses\" and cannot be set"},
		{withAnswer("sets = { a = 1 }, adds = { a = 1 }"), "step \"One\": \"a\" is in \"sets\" and in \"adds\""},
		{withStep(chest + "adds = { a = 1 }"), "step \"One\": \"a\" is in \"once\" and in \"adds\""},
	};
	for (const auto& [text, part] : cases) {
		INFO(text);
		const QuestFileSet set = withKevin().quest("key.lua", text).questFiles();
		REQUIRE(set.problems.size() == 1);
		CHECK_THAT(set.problems[0].error.message, ContainsSubstring(part));
		CHECK(set.problems[0].error.field == "adds");
		CHECK(set.problems[0].error.line == 4);
	}
	for (const std::string& fine : {withAnswer("sets = { b = 1 }, adds = { a = 1 }"), withStep(chest + "adds = { b = 1 }")}) {
		INFO(fine);
		CHECK(withKevin().quest("key.lua", fine).questFiles().problems.empty());
	}
}

TEST_CASE("counting_for_ever", "[quest]") {
	const auto counts = [](const std::string& text) {
		INFO(text);
		const std::vector<QuestFileNote> notes = notesOf(withKevin(), text);
		if (notes.empty()) {
			return false;
		}
		REQUIRE(notes.size() == 1);
		CHECK(notes[0].text == "nothing stops this from counting");
		CHECK(notes[0].field == "adds");
		CHECK(notes[0].line == 4);
		CHECK(notes[0].step == "One");
		return true;
	};
	const std::string use = "use = { on = 5, at = { 1, 1, 7 } }, ";
	for (const auto& step :
		 {+[](const std::string& fields) { return withAnswer(fields); },
		  +[](const std::string& fields) { return withStep("use = { on = 5, at = { 1, 1, 7 } }, " + fields); }}) {
		CHECK(counts(step("adds = { a = 1 }")));
		CHECK(counts(step("needs = { a = { min = 1 } }, adds = { a = 1 }")));
		CHECK(counts(step("needs = { a = { max = 2147483647 } }, adds = { a = 1 }")));
		CHECK(counts(step("needs = { b = { max = 5 } }, adds = { a = 1 }")));
		CHECK(counts(step("needs = { b = 1 }, sets = { b = 1 }, adds = { a = 1 }")));
		CHECK_FALSE(counts(step("needs = { a = { max = 5 } }, adds = { a = 1 }")));
		CHECK_FALSE(counts(step("needs = { a = 3 }, adds = { a = 1 }")));
		CHECK_FALSE(counts(step("needs = { b = 0 }, sets = { b = 1 }, adds = { a = 1 }")));
		CHECK_FALSE(counts(step("takes = { { id = 7 } }, adds = { a = 1 }")));
		CHECK_FALSE(counts(step("takes_money = 1, adds = { a = 1 }")));
	}
	CHECK_FALSE(counts(withStep("chest = { item = 5, at = { 1, 1, 7 } }, once = \"a\", adds = { b = 1 }")));
	// Money again and again until the counter is full.
	CHECK_FALSE(counts(withStep(use + "needs = { a = { max = 5 } }, gives_money = 1, adds = { a = 1 }")));

	const auto asked_by = [](const std::string& askers) {
		return withStep(
			"npc = \"Kevin\", answers = { " + askers + " { words = \"yes\", after = \"q\", sets = { b = 1 }, adds = { a = 1 } } }"
		);
	};
	const std::string ends = "{ words = \"x\", needs = { b = 0 }, asks = \"q\" },";
	const std::string goes_on = "{ words = \"y\", asks = \"q\" },";
	CHECK_FALSE(counts(asked_by(ends)));
	CHECK(counts(asked_by(goes_on)));
	CHECK(counts(asked_by(ends + goes_on)));
}

TEST_CASE("repeated_steps_with_outfit_or_counter", "[quest]") {
	const std::string use = "use = { on = 5, at = { 1, 1, 7 } }, ";
	CHECK(notesOf(withKevin(), withStep(use + "gives_outfit = { looks = { 1 } }")).empty());
	const std::vector<QuestFileNote> both = notesOf(withKevin(), withStep(use + "gives_money = 1, adds = { a = 1 }"));
	REQUIRE(both.size() == 2);
	CHECK(both[0].text == "players can repeat this step and get its things every time");
	CHECK(both[1].text == "nothing stops this from counting");
}

TEST_CASE("log_says_nothing_about_counted_values", "[quest]") {
	const std::string text = quest(
		NUMBERS
		+ "steps = { { name = \"One\", npc = \"Kevin\", answers = { { words = \"x\", needs = { a = { max = 3 } }, adds = { a = 1 } } } } "
		  "},\n"
		  "log = { starts = { a = 1 }, missions = { { name = \"M\", number = \"a\", texts = { [1] = \"t\", [4] = \"u\" } } } }"
	);
	CHECK(notesOf(withKevin(), text).empty());
}

TEST_CASE("outfits_are_compared_with_the_list", "[quest]") {
	const std::string xml = "<outfits><outfit type=\"1\" looktype=\"289\" name=\"Hunter\" /><outfit type=\"0\" looktype=\"288\" "
							"name=\"Hunter\" /></outfits>";
	const auto with_looks = [](const std::string& looks) {
		return std::vector{
			withAnswer("\ngives_outfit = { looks = { " + looks + " } }"),
			withStep("use = { on = 5, at = { 1, 1, 7 } },\ngives_outfit = { looks = { " + looks + " } }")
		};
	};
	for (const std::string& text : with_looks("999")) {
		INFO(text);
		const QuestFileSet set = withKevin().outfits(xml).quest("key.lua", text).questFiles();
		REQUIRE(set.problems.size() == 1);
		CHECK_THAT(set.problems[0].error.message, ContainsSubstring("step \"One\": there is no outfit 999"));
		CHECK(set.problems[0].error.line == 5);
		CHECK(set.problems[0].error.field == "gives_outfit");
		CHECK(withKevin().quest("key.lua", text).questFiles().problems.empty());
	}
	for (const std::string& text : with_looks("289")) {
		INFO(text);
		const std::vector<QuestFileNote> notes = notesOf(withKevin().outfits(xml), text);
		REQUIRE(notes.size() == 1);
		CHECK(notes[0].text == "only one sex gets the outfit 289 (Hunter), the other one is 288");
		CHECK(notes[0].line == 5);
		CHECK(notes[0].field == "gives_outfit");
	}
	for (const std::string& text : with_looks("289, 288")) {
		CHECK(notesOf(withKevin().outfits(xml), text).empty());
	}
}
