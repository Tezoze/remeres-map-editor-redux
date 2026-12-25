#include "quest/quest_words.h"
#include "quest/script_log_words.h"
#include "support/quest_samples.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>
#include <vector>

using namespace rme::quest;
using namespace rme::quest::samples;

namespace {

	using Texts = std::vector<std::string>;
	using Text = ScriptMission::Text;

	constexpr const char* FULL = R"(
Game.createQuest("The Hunt", {
	storageId = 70,
	storageValue = 1,
	missions = {
		{ name = "Rats", storageId = 71, startValue = 5, endValue = 9, description = "Kill them." },
		{ name = "Wolves", storageId = 71, startValue = 5, description = { [5] = "Find one.", [7] = "Go back." } },
		{ name = "Bears", storageId = 71, startValue = 5, endValue = 9, ignoreEndValue = true,
		  description = function(player) return "Hello" end, isCompleted = function(player) return true end },
	},
}):register()
)";

	ScriptLogSet read(const std::string& text) {
		Server server;
		server.scriptLog("a.lua", text);
		return ReadScriptLogs(server.files(), server.reader(), {});
	}
	std::vector<ScriptLog> logsIn(const std::string& text) {
		const ScriptLogSet set = read(text);
		CHECK(set.problems.empty());
		return set.logs;
	}
	ScriptLog logIn(const std::string& text) {
		const std::vector<ScriptLog> logs = logsIn(text);
		REQUIRE(logs.size() == 1);
		return logs[0];
	}
	/// A log with one mission of these fields.
	ScriptLog withMission(const std::string& fields) {
		return logIn("Game.createQuest('Q', { missions = { { name = 'M', " + fields + " } } }):register()");
	}
	Texts described(ScriptLog log) {
		QuestBook book;
		book.script_logs.files = {{.path = "a", .relative = "scripts/quests/a.lua", .layer = 860}};
		book.script_logs.logs = {std::move(log)};
		return DescribeScriptLog(book, 0).lines;
	}
	bool isMissing(const LogNumber& number) {
		return !number.value && !number.computed;
	}
	bool isComputed(const LogNumber& number) {
		return !number.value && number.computed;
	}

} // namespace

TEST_CASE("reads_a_log", "[logs]") {
	const ScriptLog log = logIn(FULL);
	CHECK(log.name == "The Hunt");
	CHECK(log.where.place.line == 2);
	CHECK(log.number.value == 70);
	CHECK(log.from.value == 1);
	CHECK_FALSE(log.decides_itself);
	CHECK_FALSE(log.has_more);
	REQUIRE(log.missions.size() == 3);

	const ScriptMission& rats = log.missions[0];
	CHECK(rats.name == "Rats");
	CHECK(rats.number.value == 71);
	CHECK(rats.from.value == 5);
	CHECK(rats.to.value == 9);
	CHECK_FALSE(rats.completed_beyond);
	CHECK_FALSE(rats.decides_itself);
	CHECK(rats.text == Text::Written);
	CHECK(rats.fixed == "Kill them.");

	const ScriptMission& wolves = log.missions[1];
	CHECK(isMissing(wolves.to));
	CHECK(wolves.text == Text::Written);
	CHECK(wolves.texts == std::map<int64_t, std::string>{{5, "Find one."}, {7, "Go back."}});

	const ScriptMission& bears = log.missions[2];
	CHECK(bears.completed_beyond);
	CHECK(bears.decides_itself);
	CHECK(bears.text == Text::Computed);
}

TEST_CASE("follows_a_local_table", "[logs]") {
	const std::string table = "local missions = { { name = 'M', storageId = 5, description = 'x' } }\n";
	const ScriptLog log = logIn(table + "Game.createQuest('Q', { missions = missions }):register()");
	REQUIRE(log.missions.size() == 1);
	CHECK(log.missions[0].name == "M");
	CHECK_FALSE(log.has_more);

	const ScriptLog more = logIn(
		table + "for _, task in ipairs(Hunt.tasks) do\n missions[#missions + 1] = { name = task.name }\nend\n"
		+ "Game.createQuest('Q', { missions = missions }):register()"
	);
	REQUIRE(more.missions.size() == 1);
	CHECK(more.has_more);

	const ScriptLog whole = logIn("local quest = { storageId = 7, missions = {} }\nGame.createQuest('Q', quest):register()");
	CHECK(whole.number.value == 7);
	CHECK_FALSE(whole.has_more);
}

TEST_CASE("code_is_named_not_guessed", "[logs]") {
	const ScriptLog log = logIn(R"(
Game.createQuest(("%s!"):format(NAME), {
	storageId = Hunt.STATE,
	storageValue = Hunt.FIRST,
	missions = {
		{ name = ("Mission %d"):format(1), storageId = Hunt.STATE, endValue = Hunt.DONE, description = { [Hunt.A] = "a", [2] = "b" } },
		{ name = "No number", description = "x" },
		Hunt.mission(),
	},
}):register()
)");
	CHECK_FALSE(log.name);
	CHECK(isComputed(log.number));
	CHECK(isComputed(log.from));
	CHECK(log.has_more);
	REQUIRE(log.missions.size() == 2);
	CHECK_FALSE(log.missions[0].name);
	CHECK(isComputed(log.missions[0].number));
	CHECK(isMissing(log.missions[0].from));
	CHECK(isComputed(log.missions[0].to));
	CHECK(log.missions[0].text == Text::Computed);
	CHECK(log.missions[0].texts == std::map<int64_t, std::string>{{2, "b"}});
	CHECK(isMissing(log.missions[1].number));

	const ScriptLog made = logIn("Game.createQuest('Q', Hunt.quest()):register()");
	CHECK(made.name == "Q");
	CHECK(isComputed(made.number));
	CHECK(made.has_more);
	CHECK(logIn("Game.createQuest()").has_more);
	CHECK(withMission("ignoreEndValue = Hunt.OPEN").missions.at(0).decides_itself);
}

TEST_CASE("sees_missions_added_later", "[logs]") {
	const std::string made = "local q = Game.createQuest('Q', { missions = {} })\n";
	CHECK(logIn(made + "q.missions[2] = {}\nq:register()").has_more);
	CHECK_FALSE(logIn(made + "q:register()").has_more);
	CHECK(logIn("Hunt.quest = Game.createQuest('Q', { missions = {} })").has_more);
	CHECK(logIn("return Game.createQuest('Q', { missions = {} })").has_more);
	// The table itself, after it was handed over.
	CHECK(logIn("local quest = { missions = {} }\nGame.createQuest('Q', quest):register()\nquest.missions[1] = {}").has_more);
	CHECK(logIn("local quest = { missions = {} }\nif X then quest = Y end\nGame.createQuest('Q', quest):register()").has_more);
}

TEST_CASE("only_plain_uses_of_the_result_are_harmless", "[logs]") {
	const auto changes = [](const std::string& text) {
		INFO(text);
		const ScriptLog log = logIn(text);
		CHECK(log.has_more);
		CHECK(isComputed(log.number));
	};
	const std::string call = "Game.createQuest('Q', { storageId = 5, missions = {} })";
	changes("local q = Hunt.old or " + call + "\nq.missions[1] = {}");
	changes("local q, n = " + call + ", 1\nq.missions[1] = {}");
	changes(call + ":add():register()");
	changes(call + ".missions[1] = {}");
	changes("Hunt.add(" + call + ")");
	// Another file can change what is not local.
	changes("hunt = " + call);
	const auto stays = [](const std::string& text) {
		INFO(text);
		const ScriptLog log = logIn(text);
		CHECK_FALSE(log.has_more);
		CHECK(log.number.value == 5);
	};
	stays(call);
	stays(call + ":register()");
	stays("local q <const> = " + call + "\nq:register()");
	stays("if X then\n" + call + ":register()\nend");
	stays("local function make()\nlocal q = " + call + "\nq:register()\nend\nmake()");
}

TEST_CASE("start_that_code_changes_is_not_known", "[logs]") {
	const auto start_of = [](const std::string& text) { return described(logIn(text)).at(1); };
	const std::string unknown = "a script decides when it is in the log";
	CHECK(start_of("local q = Game.createQuest('Q', { missions = {} })\nq.storageId = Hunt.STATE\nq:register()") == unknown);
	const std::string table = "local quest = { storageId = 1, missions = {} }\n";
	const std::string made = "Game.createQuest('Q', quest):register()";
	CHECK(start_of(table + "quest.storageId = Hunt.STATE\n" + made) == unknown);
	CHECK(start_of(table + "Hunt.fill(quest)\n" + made) == unknown);
	// Only its missions change.
	const ScriptLog log = logIn(table + "quest.missions[1] = {}\n" + made);
	CHECK(log.has_more);
	CHECK(log.number.value == 1);
	CHECK_FALSE(logIn("local q = Game.createQuest('Q', { missions = {} })\nq.name = Hunt.NAME\nq:register()").name);
}

TEST_CASE("follows_the_right_table", "[logs]") {
	const auto table = [](const std::string& name) { return "{ { name = '" + name + "', description = 'x' } }"; };
	const std::vector<ScriptLog> two = logsIn(
		"local missions = " + table("A") + "\nlocal first = { missions = missions }\nlocal missions = " + table("B")
		+ "\nlocal second = { missions = missions }\nGame.createQuest('1', first):register()\nGame.createQuest('2', second):register()"
	);
	REQUIRE(two.size() == 2);
	REQUIRE(two[0].missions.size() == 1);
	CHECK(two[0].missions[0].name == "A");
	REQUIRE(two[1].missions.size() == 1);
	CHECK(two[1].missions[0].name == "B");

	const auto is_open = [](const std::string& text) {
		INFO(text);
		const ScriptLog log = logIn(text);
		CHECK(log.missions.empty());
		CHECK(log.has_more);
	};
	const std::string top = "local missions = " + table("A") + "\nlocal quest = { storageId = 5, missions = missions }\n";
	const std::string call = "Game.createQuest('Q', { missions = missions }):register()\n";
	is_open(top + "do\nlocal missions = Hunt.missions\n" + call + "end");
	is_open(top + "do\nlocal missions = " + table("B") + "\n" + call + "end");
	is_open(top + "missions = Hunt.missions\n" + call);
	is_open(top + "for _, missions in ipairs(Hunt.all) do\n" + call + "end");
	is_open(top + "Hunt.each(function(missions)\n" + call + "end)");
	is_open(top + "local missions, more = {}, 1\n" + call);
	is_open(top + "local function make(name, quest)\nGame.createQuest(name, quest):register()\nend");
	// A function that ends before it is not around it.
	const ScriptLog log = logIn(
		"local missions = " + table("A") + "\nlocal quest = { isStarted = function() return true end, missions = missions }\n"
		+ "Game.createQuest('Q', quest):register()"
	);
	CHECK(log.missions.size() == 1);
	CHECK_FALSE(log.has_more);
}

TEST_CASE("reads_tables_as_the_server_does", "[logs]") {
	const auto mission = [](const std::string& name) { return "{ name = '" + name + "', description = 'x' }"; };
	const ScriptLog log = logIn(
		"Game.createQuest('Q', { missions = { [0] = " + mission("Z") + ", [1] = " + mission("A") + ", [3] = " + mission("C") + " } })"
	);
	REQUIRE(log.missions.size() == 1);
	CHECK(log.missions[0].name == "A");

	// The key may be any of the names.
	CHECK(isComputed(withMission("[Hunt.KEY] = 7").missions.at(0).number));
	CHECK(isComputed(logIn("Game.createQuest('Q', { [Hunt.KEY] = 7, missions = {} })").number));

	// Both are the same table, and it has one name.
	const std::vector<ScriptLog> same
		= logsIn("local quest = { missions = {} }\nGame.createQuest('A', quest):register()\nGame.createQuest('B', quest):register()");
	REQUIRE(same.size() == 2);
	CHECK(same[0].name == "B");
	CHECK(same[1].name == "B");
}

TEST_CASE("mission_without_name_or_text", "[logs]") {
	const std::string left_out = "the server leaves it out, because a mission has no name or no text";
	const Texts nameless = described(logIn("Game.createQuest('Q', { missions = { { description = 'x' } } })"));
	CHECK(nameless.at(2) == "mission without a name: without a quest number");
	CHECK(nameless.back() == left_out);
	CHECK(described(withMission("storageId = 5")).back() == left_out);
	CHECK(described(withMission("description = ''")).back() == "    \"\"");
	// Code may add it.
	CHECK_FALSE(
		std::ranges::contains(
			described(logIn("local q = Game.createQuest('Q', { missions = { {} } })\nq.missions[1].name = 'M'")),
			left_out
		)
	);
}

TEST_CASE("keys_are_no_uses", "[logs]") {
	const std::vector<ScriptLog> logs = logsIn(R"(
local missions = { { name = 'M', storageId = 5, description = 'x' } }
local quest = { storageId = 5, missions = missions }
Game.createQuest('A', quest):register()
Game.createQuest('B', { storageId = 6, missions = { { name = 'N', storageId = 6, description = 'y' } } }):register()
)");
	REQUIRE(logs.size() == 2);
	CHECK(logs[0].missions.size() == 1);
	CHECK_FALSE(logs[0].has_more);
	CHECK(logs[1].missions.size() == 1);
	CHECK_FALSE(logs[1].has_more);

	// Inside a function of a table it is no key.
	CHECK(logIn("local missions = {}\nlocal t = { f = function() missions = {} end }\nGame.createQuest('Q', { missions = missions })")
			  .has_more);
}

TEST_CASE("named_numbers_count", "[logs]") {
	const ScriptLog log = logIn(
		"local STATE = 70\nlocal DONE = 3\nGame.createQuest('Q', { storageId = STATE, missions = { { name = 'M', storageId = STATE, "
		"endValue = DONE, description = { [DONE] = 'x' } } } }):register()"
	);
	CHECK(log.number.value == 70);
	REQUIRE(log.missions.size() == 1);
	CHECK(log.missions[0].number.value == 70);
	CHECK(log.missions[0].to.value == 3);
	CHECK(log.missions[0].text == Text::Written);
	CHECK(log.missions[0].texts == std::map<int64_t, std::string>{{3, "x"}});
}

TEST_CASE("several_logs_in_one_file", "[logs]") {
	// The same name is used again for the next one, as many servers do it.
	const std::vector<ScriptLog> logs = logsIn(
		"local quest = Game.createQuest('A', { missions = {} })\nquest:register()\n"
		"quest = Game.createQuest('B', { missions = {} })\nquest:register()\n"
	);
	REQUIRE(logs.size() == 2);
	CHECK(logs[0].name == "A");
	CHECK(logs[1].name == "B");
	CHECK(logs[1].where.place.line == 3);
	CHECK_FALSE(logs[0].has_more);
	CHECK_FALSE(logs[1].has_more);
	CHECK(logsIn("local quest = 5\n").empty());
	CHECK(logsIn("-- Game.createQuest('A', {})\n").empty());
}

TEST_CASE("finds_a_log_again", "[logs]") {
	const auto made = [](const std::string& name) { return "Game.createQuest(" + name + ", { missions = {} }):register()\n"; };
	Server server;
	server.scriptLog("b.lua", made("'A'") + made("'B'") + made("'A'"));
	const ScriptLogSet before = ReadScriptLogs(server.files(), server.reader(), {});
	REQUIRE(before.logs.size() == 3);
	for (size_t log = 0; log < 3; ++log) {
		CHECK(FindScriptLog(before, KeyOfScriptLog(before, log)) == log);
	}

	Server later;
	later.scriptLog("a.lua", made("'A'")).scriptLog("b.lua", made("NAME") + made("'A'") + made("'A'"));
	const ScriptLogSet after = ReadScriptLogs(later.files(), later.reader(), {});
	CHECK(FindScriptLog(after, KeyOfScriptLog(before, 0)) == 2);
	CHECK_FALSE(FindScriptLog(after, KeyOfScriptLog(before, 1)));
	CHECK(FindScriptLog(after, KeyOfScriptLog(before, 2)) == 3);
	CHECK(FindScriptLog(after, KeyOfScriptLog(after, 1)) == 1);
	CHECK_FALSE(FindScriptLog({}, KeyOfScriptLog(before, 0)));
}

TEST_CASE("mistake_in_one_file_leaves_the_others", "[logs]") {
	Sample sample;
	sample.server.scriptLog("a.lua", "\nGame.createQuest('A', { missions = {}");
	sample.server.scriptLog("b.lua", "Game.createQuest('B', { missions = {} }):register()");
	const QuestBook book = sample.book();
	REQUIRE(book.script_logs.problems.size() == 1);
	CHECK(book.script_logs.problems[0].file == 0);
	CHECK(book.script_logs.problems[0].error.line == 2);
	REQUIRE(book.script_logs.logs.size() == 1);
	CHECK(book.script_logs.logs[0].name == "B");
	CHECK(book.script_logs.logs[0].where.file == 1);
	const std::vector<ReadingGap> gaps = ReadingGaps(book);
	REQUIRE(gaps.size() == 1);
	CHECK(gaps[0].source.name == "scripts/quests/a.lua");
	CHECK(gaps[0].source.line == 2);
}

TEST_CASE("describes_a_log", "[logs]") {
	Sample sample;
	sample.server.scriptLog("a.lua", FULL);
	const QuestBook book = sample.book();
	const StepText text = DescribeScriptLog(book, 0);
	CHECK(text.title == "Quest log: The Hunt");
	CHECK(text.source.name == "scripts/quests/a.lua");
	CHECK(text.source.line == 2);
	CHECK(
		text.lines
		== Texts{
			"made by a script, only shown here",
			"in the log from 70 = 1 on",
			"mission \"Rats\": 71 from 5 to 9",
			"    \"Kill them.\"",
			"mission \"Wolves\": 71 from 5 on",
			"    5: \"Find one.\"",
			"    7: \"Go back.\"",
			"mission \"Bears\": 71 from 5 on, completed from 9 on",
			"    a script decides when it begins or ends",
			"    the text is worked out by a script",
		}
	);
	const std::string search = SearchText(book.script_logs.logs[0]);
	CHECK(search.contains("the hunt"));
	CHECK(search.contains("wolves"));
	CHECK(search.contains("70"));
	CHECK(search.contains("71"));
}

TEST_CASE("describes_what_is_not_written", "[logs]") {
	const Texts code = described(logIn(
		"Game.createQuest(NAME, { storageId = Hunt.STATE, missions = { { name = NAME, storageId = Hunt.STATE, description = { [1] = 'a', "
		"[Hunt.A] = 'b' } }, f() } })"
	));
	CHECK(
		code
		== Texts{
			"made by a script, only shown here",
			"a script decides when it is in the log",
			"mission with a name worked out by a script: its quest number is worked out by a script",
			"    1: \"a\"",
			"    other texts are worked out by a script",
			"a script may add or change missions, which cannot be read here",
		}
	);
	CHECK(ScriptLogTitle({}) == "Quest log: name worked out by a script");

	const auto range = [](const std::string& fields) { return described(withMission(fields)).at(2); };
	CHECK(described(withMission("")).at(1) == "in the log as soon as one of its missions is");
	CHECK(range("description = 'x'") == "mission \"M\": without a quest number");
	CHECK(range("storageId = 71") == "mission \"M\": 71 from 0 on");
	CHECK(range("storageId = 71, startValue = Hunt.A") == "mission \"M\": 71, its values are worked out by a script");
	CHECK(range("storageId = 71, endValue = Hunt.A") == "mission \"M\": 71, its values are worked out by a script");
	CHECK(range("storageId = 71, ignoreEndValue = true") == "mission \"M\": 71 from 0 on");
	CHECK(described(withMission("storageId = 71")).at(3) == "    without a text");

	const auto starts
		= [](const std::string& fields) { return described(logIn("Game.createQuest('Q', { missions = {}, " + fields + " })")).at(1); };
	CHECK(starts("storageId = 70") == "in the log from 70 = 0 on");
	CHECK(starts("storageId = 70, storageValue = Hunt.A") == "a script decides when it is in the log");
	CHECK(starts("storageId = 70, isStarted = function() return true end") == "a script decides when it is in the log");
}
