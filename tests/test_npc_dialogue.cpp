#include "quest/npc_dialogue.h"
#include "support/quest_samples.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;
using namespace rme::quest;
using rme::quest::samples::Server;

namespace {

	std::string dialogue(const std::string& rules) {
		return "local npc = NpcType(\"Kevin\")\nnpc:health(100)\nnpc:dialogue(NpcDialogue({ policy = \"per_player\", rules = {\n" + rules
			+ "\n} }))\nnpc:register()\n";
	}

	/// One NPC with one rule.
	struct OneRule {
		NpcSet set;
		explicit OneRule(const std::string& when, const std::string& actions) {
			Server server;
			server.npcFile("kevin.lua", dialogue("{ line = 5, when = { " + when + " }, actions = { " + actions + " } },"));
			set = ReadNpcs(server.files(), server.reader(), {});
			REQUIRE(set.problems.empty());
			REQUIRE(set.npcs.size() == 1);
			REQUIRE(set.npcs[0].rules.size() == 1);
		}
		[[nodiscard]] const std::vector<Condition>& when() const {
			return set.npcs[0].rules[0].when;
		}
		[[nodiscard]] const std::vector<NpcAction>& actions() const {
			return set.npcs[0].rules[0].actions;
		}
		[[nodiscard]] size_t unreadable() const {
			return set.npcs[0].unreadable.size();
		}
	};

	Expr exprOf(const std::string& source) {
		const OneRule rule("{ expr = " + source + ", op = \"=\", rhs = 1 }", "");
		REQUIRE(rule.when().size() == 1);
		CHECK(rule.when()[0].kind == Condition::Kind::Test);
		CHECK(rule.when()[0].right.first == 1);
		return rule.when()[0].left;
	}

	std::string readFile(const fs::path& path) {
		std::ifstream in(path, std::ios::binary);
		return std::string(std::istreambuf_iterator<char>(in), {});
	}

} // namespace

TEST_CASE("reads_a_whole_dialogue", "[npc]") {
	Server server;
	server.npcFile(
		"kevin.lua",
		dialogue(
			"{ when = { { situation = \"address\" }, { words = { \"hi$\" } }, { select = true } },\n"
			"  actions = { { say = \"Hello.\" } } },\n"
			"{ when = { { words = { \"mission\", \"yes\" } }, { capture = 1 }, { property = \"premium\" }, { custom = \"Rich\" },\n"
			"    { expr = { questValue = 227 }, op = \">=\", rhs = 4 } },\n"
			"  actions = { { set = { var = \"topic\", value = 2 } }, { create = { item = 3217, count = 5 } }, { delete = { item = 3220 } "
			"},\n"
			"    { createMoney = 10 }, { deleteMoney = true }, { setQuestValue = { id = 227, value = 5 } }, { repeatPrevious = true },\n"
			"    { teleport = { x = 1, y = 2, z = 3 } }, { effectMe = 13 }, { idle = true }, { nop = true } } },"
		)
	);
	const NpcSet set = ReadNpcs(server.files(), server.reader(), {});
	REQUIRE(set.problems.empty());
	REQUIRE(set.npcs.size() == 1);
	const NpcScript& npc = set.npcs[0];
	CHECK(npc.name == "Kevin");
	CHECK(npc.unreadable.empty());
	REQUIRE(npc.rules.size() == 2);
	CHECK(npc.rules[0].where.place.line == 4);
	CHECK(npc.rules[1].where.place.line == 6);

	const auto& first = npc.rules[0];
	REQUIRE(first.when.size() == 3);
	CHECK(first.when[0].kind == Condition::Kind::Situation);
	CHECK(first.when[0].texts == std::vector<std::string>{"address"});
	CHECK(first.when[1].kind == Condition::Kind::Words);
	CHECK(first.when[1].texts == std::vector<std::string>{"hi$"});
	CHECK(first.when[2].kind == Condition::Kind::Select);
	CHECK(first.actions[0].kind == NpcAction::Kind::Say);
	CHECK(first.actions[0].text == "Hello.");

	const auto& when = npc.rules[1].when;
	REQUIRE(when.size() == 5);
	CHECK(when[0].texts.size() == 2);
	CHECK(when[1].kind == Condition::Kind::Capture);
	CHECK(when[1].slot == 1);
	CHECK(when[2].kind == Condition::Kind::Property);
	CHECK(when[2].texts[0] == "premium");
	CHECK(when[3].kind == Condition::Kind::Custom);
	CHECK(when[3].texts[0] == "rich");
	CHECK(when[4].kind == Condition::Kind::Test);
	CHECK(when[4].left.kind == Expr::Kind::QuestValue);
	CHECK(when[4].left.first == 227);
	CHECK(when[4].compare == Compare::GreaterEqual);
	CHECK(when[4].right.first == 4);

	using Kind = NpcAction::Kind;
	const auto& actions = npc.rules[1].actions;
	std::vector<Kind> kinds;
	for (const NpcAction& action : actions) {
		kinds.push_back(action.kind);
	}
	CHECK(
		kinds
		== std::vector{
			Kind::Set,
			Kind::Create,
			Kind::Delete,
			Kind::CreateMoney,
			Kind::DeleteMoney,
			Kind::SetQuestValue,
			Kind::RepeatPrevious,
			Kind::Teleport,
			Kind::Other,
			Kind::Idle,
			Kind::Other
		}
	);
	CHECK(actions[0].var == SessionVar::Topic);
	CHECK(actions[0].value.first == 2);
	CHECK(actions[1].target.first == 3217);
	CHECK(actions[1].value.first == 5);
	CHECK(actions[2].target.first == 3220);
	CHECK(actions[2].value.kind == Expr::Kind::Session);
	CHECK(actions[2].value.var == SessionVar::Amount);
	CHECK(actions[3].value.first == 10);
	CHECK(actions[4].value.kind == Expr::Kind::Session);
	CHECK(actions[4].value.var == SessionVar::Price);
	CHECK(actions[5].target.first == 227);
	CHECK(actions[5].value.first == 5);
	CHECK(actions[8].name == "effectMe");
}

TEST_CASE("reads_every_expression", "[npc]") {
	using Kind = Expr::Kind;
	CHECK(exprOf("7").first == 7);
	CHECK(exprOf("{ lit = 7 }").first == 7);
	CHECK(exprOf("{ session = \"type\" }").var == SessionVar::Type);
	CHECK(exprOf("\"data\"").var == SessionVar::Data);
	CHECK(exprOf("{ sessionString = true }").kind == Kind::SessionText);
	CHECK(exprOf("{ capture = 2 }").first == 2);
	CHECK(exprOf("{ level = true }").kind == Kind::Level);
	CHECK(exprOf("{ magicLevel = true }").kind == Kind::MagicLevel);
	CHECK(exprOf("{ hp = true }").kind == Kind::Hp);
	CHECK(exprOf("{ burning = true }").kind == Kind::Burning);
	CHECK(exprOf("{ poison = true }").kind == Kind::Poison);
	CHECK(exprOf("{ spellKnown = 5 }").kind == Kind::SpellKnown);
	CHECK(exprOf("{ spellLevel = 5 }").kind == Kind::SpellLevel);
	CHECK(exprOf("{ discounted = { price = 100, discounts = {} } }").first == 100);
	const Expr count = exprOf("{ count = { session = \"type\" } }");
	CHECK(count.kind == Kind::Count);
	REQUIRE(count.parts.size() == 1);
	CHECK(count.parts[0].kind == Kind::Session);
	const Expr random = exprOf("{ random = { 1, 6 } }");
	CHECK(random.kind == Kind::Random);
	CHECK(random.first == 1);
	CHECK(random.second == 6);
	const Expr sum = exprOf("{ binary = { op = \"*\", lhs = \"level\", rhs = 2 } }");
	CHECK(sum.kind == Kind::Binary);
	CHECK(sum.op == Operator::Times);
	REQUIRE(sum.parts.size() == 2);
	CHECK(sum.parts[1].first == 2);
	const Expr test = exprOf("{ binary = { op = \"<=\", lhs = \"level\", rhs = 30 } }");
	CHECK(test.op == Operator::Compare);
	CHECK(test.compare == Compare::LessEqual);
}

TEST_CASE("puts_shared_answers_in_place", "[npc]") {
	Server server;
	const auto rule = [](const std::string& word) { return "{ when = { { words = { \"" + word + "\" } } }, actions = {} },\n"; };
	server.catalogFile("gen-bank", "return {\n" + rule("balance") + rule("deposit") + "}\n");
	server.npcFile(
		"suzy.lua",
		"local npc = NpcType(\"Suzy\")\nlocal rules = {}\nNpcAppendRules(rules, {\n" + rule("name")
			+ "})\nNpcAppendRules(rules, NpcCatalogs[\"gen-bank\"])\nNpcAppendRules(rules, {\n" + rule("bye")
			+ "})\nnpc:dialogue(NpcDialogue({ policy = \"per_player\", rules = rules }))\n"
	);
	const NpcSet set = ReadNpcs(server.files(), server.reader(), {});
	REQUIRE(set.problems.empty());
	REQUIRE(set.npcs.size() == 1);
	const NpcScript& suzy = set.npcs[0];
	CHECK(suzy.unreadable.empty());
	CHECK(suzy.catalogs == std::vector<std::string>{"gen-bank"});
	std::vector<std::string> words;
	for (const NpcRule& one : suzy.rules) {
		words.push_back(one.when[0].texts[0]);
	}
	CHECK(words == std::vector<std::string>{"name", "balance", "deposit", "bye"});
	CHECK(suzy.rules[0].catalog.empty());
	CHECK(suzy.rules[2].catalog == "gen-bank");
	CHECK(suzy.rules[2].where.place.line == 3);
	CHECK(set.files[suzy.rules[2].where.file].relative == "npc/catalogs/gen-bank.lua");
	CHECK(suzy.rules[3].where.file == suzy.file);
}

TEST_CASE("unknown_condition_is_kept", "[npc]") {
	const OneRule rule("{ moonPhase = 2 }", "{ dance = true }, { say = \"a\", idle = true }");
	REQUIRE(rule.when().size() == 1);
	CHECK(rule.when()[0].kind == Condition::Kind::Unknown);
	REQUIRE(rule.actions().size() == 2);
	CHECK(rule.actions()[0].kind == NpcAction::Kind::Unknown);
	CHECK(rule.actions()[1].kind == NpcAction::Kind::Unknown);
	CHECK(rule.unreadable() == 3);

	// Names the server does not have.
	const OneRule names(
		"{ property = \"tall\" }, { situation = \"asleep\" }, { expr = \"mana\", op = \"=\", rhs = 1 }, { expr = 1, op = \"?\", rhs = 1 }",
		""
	);
	CHECK(names.when()[0].kind == Condition::Kind::Unknown);
	CHECK(names.when()[1].kind == Condition::Kind::Unknown);
	CHECK(names.when()[2].left.kind == Expr::Kind::Unknown);
	CHECK(names.when()[3].kind == Condition::Kind::Unknown);
	CHECK(names.unreadable() == 4);
}

TEST_CASE("function_in_a_value", "[npc]") {
	const OneRule rule("{ expr = { level = true }, op = \"<\", rhs = price(3) }", "{ set = { var = \"price\", value = price(4) } }");
	CHECK(rule.when()[0].kind == Condition::Kind::Test);
	CHECK(rule.when()[0].right.kind == Expr::Kind::Unknown);
	CHECK(rule.when()[0].right.source == "price(3)");
	CHECK(rule.actions()[0].kind == NpcAction::Kind::Set);
	CHECK(rule.actions()[0].value.source == "price(4)");
	CHECK(rule.unreadable() == 2);
}

TEST_CASE("code_in_a_rule_is_listed", "[npc]") {
	Server server;
	server.npcFile(
		"henricus.lua",
		"local DONE = 8200\nlocal npc = NpcType(\"Henricus\")\nlocal give = { { say = \"x\" } }\n"
		"for _, id in ipairs({ 101 }) do give[#give + 1] = { setQuestValue = { id = id, value = 1 } } end\n"
		"npc:dialogue(NpcDialogue({ rules = {\n"
		"{ when = { { words = { \"name\" } } }, actions = { { say = \"Henricus\" } } },\n"
		"{ when = { { expr = { questValue = DONE }, op = \">\", rhs = 0 } }, actions = { { say = \"y\" } } },\n"
		"{ when = { { expr = { questValue = 5 }, op = \">\", rhs = DONE } }, actions = give },\n"
		"} }))\n"
	);
	const NpcSet set = ReadNpcs(server.files(), server.reader(), {});
	REQUIRE(set.npcs.size() == 1);
	const NpcScript& npc = set.npcs[0];
	REQUIRE(npc.rules.size() == 3);
	CHECK(npc.rules[1].when[0].left.kind == Expr::Kind::QuestValue);
	CHECK(npc.rules[1].when[0].left.first == 8200);
	CHECK(npc.rules[2].when[0].right.first == 8200);
	REQUIRE(npc.rules[2].actions.size() == 1);
	CHECK(npc.rules[2].actions[0].kind == NpcAction::Kind::Unknown);
	CHECK(npc.rules[2].actions[0].text == "give");
	std::vector<uint32_t> lines;
	for (const Unread& unread : npc.unreadable) {
		lines.push_back(unread.where.place.line);
	}
	CHECK(lines == std::vector<uint32_t>{8});
	CHECK(server.cut(set.files[npc.unreadable[0].where.file], npc.unreadable[0].where.place) == "give");
}

TEST_CASE("rules_from_a_loop_are_listed", "[npc]") {
	Server server;
	server.npcFile(
		"eremo.lua",
		"local npc = NpcType(\"Eremo\")\nlocal rules = { { when = {}, actions = {} } }\n"
		"for i = 1, 2 do\n\tNpcAppendRules(rules, { { when = {}, actions = {} } })\nend\n"
		"addMore(rules)\nrules[#rules + 1] = extra\n"
		"NpcAppendRules(rules, { { when = {}, actions = {} }, extra })\nNpcAppendRules(rules, makeRules())\n"
		"npc:dialogue(NpcDialogue({ rules = rules }))\n"
	);
	const NpcSet set = ReadNpcs(server.files(), server.reader(), {});
	REQUIRE(set.npcs.size() == 1);
	CHECK(set.npcs[0].rules.size() == 2);
	std::vector<uint32_t> lines;
	for (const Unread& unread : set.npcs[0].unreadable) {
		lines.push_back(unread.where.place.line);
	}
	CHECK(lines == std::vector<uint32_t>{3, 6, 7, 8, 9});
}

TEST_CASE("missing_catalog_is_listed", "[npc]") {
	Server server;
	server.npcFile(
		"suzy.lua",
		"local npc = NpcType(\"Suzy\")\nlocal rules = {}\nNpcAppendRules(rules, NpcCatalogs[\"nowhere\"])\n"
		"npc:dialogue(NpcDialogue({ rules = rules }))\n"
	);
	server.npcFile("tom.lua", "local npc = NpcType(\"Tom\")\nnpc:dialogue(NpcDialogue({ rules = makeRules() }))\n");
	const NpcSet set = ReadNpcs(server.files(), server.reader(), {});
	REQUIRE(set.npcs.size() == 2);
	REQUIRE(set.npcs[0].unreadable.size() == 1);
	CHECK(set.npcs[0].unreadable[0].where.place.line == 3);
	REQUIRE(set.npcs[1].unreadable.size() == 1);
	CHECK(set.npcs[1].unreadable[0].where.place.line == 2);
}

TEST_CASE("broken_file_is_named_and_others_stay", "[npc]") {
	Server server;
	server.npcFile("a.lua", dialogue(""));
	server.npcFile("b.lua", "local npc = NpcType(\"Broken\")\nnpc:dialogue(NpcDialogue({\n\trules = {\n\t\t{ when = {");
	server.npcFile("c.lua", dialogue(""));
	server.npcFile("d.lua", "local x = 1\n");
	const NpcSet set = ReadNpcs(server.files(), server.reader(), {});
	CHECK(set.npcs.size() == 2);
	REQUIRE(set.problems.size() == 2);
	CHECK(set.files[set.problems[0].file].relative == "npc/scripts/b.lua");
	CHECK(set.problems[0].error.line == 4);
	CHECK(set.files[set.problems[1].file].relative == "npc/scripts/d.lua");
}

TEST_CASE("spelling", "[npc]") {
	const OneRule rule(
		"{ situation = \"ADDRESS\" }, { property = \"PvpEnforced\" }, { expr = \"countmoney\", op = \"<>\", rhs = \"PRICE\" }",
		"{ [\"repeat\"] = true }, { set = { var = \"Topic\", value = 1 } }"
	);
	CHECK(rule.when()[0].texts[0] == "address");
	CHECK(rule.when()[1].texts[0] == "pvpenforced");
	CHECK(rule.when()[2].left.kind == Expr::Kind::CountMoney);
	CHECK(rule.when()[2].compare == Compare::NotEqual);
	CHECK(rule.when()[2].right.var == SessionVar::Price);
	CHECK(rule.actions()[0].kind == NpcAction::Kind::RepeatPrevious);
	CHECK(rule.actions()[1].var == SessionVar::Topic);
	CHECK(rule.unreadable() == 0);
}

TEST_CASE("knows_who_has_a_dialogue", "[npc]") {
	Server server;
	server.npc("Rules", "").npcFile("made.lua", "local npc = NpcType(\"Made\")\nnpc:dialogue(make())\n");
	server.npcFile("silent.lua", "local npc = NpcType(\"Silent\")\nnpc:register()\n");
	const NpcSet set = server.npcs();
	REQUIRE(set.npcs.size() == 3);
	CHECK(set.npcs[0].has_dialogue);
	CHECK(set.npcs[1].has_dialogue);
	CHECK_FALSE(set.npcs[2].has_dialogue);
}

TEST_CASE("finds_an_npc_by_name", "[npc]") {
	Server server;
	server.npcFile("a.lua", "local npc = NpcType(\"Kevin\")\n").npcFile("b.lua", "local npc = NpcType(\"KEVIN\")\n");
	const NpcSet set = server.npcs();
	CHECK(FindNpc(set, "kevin") == 1U);
	CHECK_FALSE(FindNpc(set, "Kevi"));
}

TEST_CASE("reading_stops_on_request", "[npc]") {
	ServerFiles files;
	files.npcs.push_back({.path = "a.lua", .relative = "npc/scripts/a.lua", .layer = 0});
	std::stop_source stop;
	stop.request_stop();
	CHECK(ReadNpcs(files, [](const fs::path&) { return std::optional(dialogue("")); }, stop.get_token()).npcs.empty());
}

TEST_CASE("every_npc_file_is_read", "[.][real]") {
	const char* data = std::getenv("RME_TFS_DATA");
	if (!data) {
		SKIP("RME_TFS_DATA is not set");
	}
	for (const uint32_t version : {772U, 860U}) {
		const auto begin = std::chrono::steady_clock::now();
		const NpcSet set = ReadNpcs(ListServerFiles(data, version), [](const fs::path& path) { return std::optional(readFile(path)); }, {});
		const auto time = std::chrono::steady_clock::now() - begin;
		std::cout
			<< std::format("{}: {} NPCs in {}\n", version, set.npcs.size(), std::chrono::duration_cast<std::chrono::milliseconds>(time));
		CHECK_FALSE(set.npcs.empty());
		for (const FileProblem& problem : set.problems) {
			FAIL_CHECK(std::format("{}:{}: {}", set.files[problem.file].relative, problem.error.line, problem.error.message));
		}
		std::set<std::string> unreadable;
		for (const NpcScript& npc : set.npcs) {
			if (!npc.unreadable.empty()) {
				unreadable.insert(npc.name);
			}
		}
		const std::set<std::string> expected = version == 772
			? std::set<std::string>{}
			: std::set<std::string>{"Curos", "Edala", "Eremo", "Henricus", "Humphrey", "Norf", "Pydar", "Ruprecht", "Tereban"};
		CHECK(unreadable == expected);
	}
}

TEST_CASE("mistake_inside_a_table_is_named", "[npc]") {
	const std::string start = "local npc = NpcType(\"Broken\")\n";
	const std::string missing_comma = "{\n { when = { words = { \"a\" } } actions = {} },\n}";
	Server server;
	server.npcFile("a.lua", dialogue(""));
	server.npcFile("b.lua", start + "npc:dialogue(NpcDialogue({ rules = " + missing_comma + " }))\n");
	server.npcFile("c.lua", start + "local rules = " + missing_comma + "\nnpc:dialogue(NpcDialogue({ rules = rules }))\n");
	server.npcFile(
		"d.lua",
		start + "local rules = {}\nNpcAppendRules(rules, " + missing_comma + ")\nnpc:dialogue(NpcDialogue({ rules = rules }))\n"
	);
	server.npcFile(
		"e.lua",
		"local npc = NpcType(\"Suzy\")\nlocal rules = {}\nNpcAppendRules(rules, NpcCatalogs[\"bank\"])\n"
		"npc:dialogue(NpcDialogue({ rules = rules }))\n"
	);
	server.catalogFile("bank", "return " + missing_comma + "\n");
	server.npcFile("f.lua", dialogue(""));
	const NpcSet set = ReadNpcs(server.files(), server.reader(), {});
	// The server does not load a file with such a mistake either. Suzy only lacks the shared answers.
	REQUIRE(set.npcs.size() == 3);
	CHECK(set.npcs[1].name == "Suzy");
	CHECK(set.npcs[1].unreadable.size() == 1);
	std::vector<std::pair<std::string, uint32_t>> problems;
	for (const FileProblem& problem : set.problems) {
		problems.emplace_back(set.files[problem.file].relative, problem.error.line);
	}
	CHECK(
		problems
		== std::vector<std::pair<std::string, uint32_t>>{
			{"npc/scripts/b.lua", 3},
			{"npc/scripts/c.lua", 3},
			{"npc/scripts/d.lua", 4},
			{"npc/catalogs/bank.lua", 2}
		}
	);
}

TEST_CASE("huge_numbers_become_those_of_the_server", "[npc]") {
	const OneRule rule(
		"{ expr = { questValue = 5 }, op = \"<\", rhs = 4294967297 }, { expr = { questValue = 5 }, op = \"<\", rhs = 1e300 }",
		""
	);
	// It cuts whole numbers to 32 bits, and takes the nearest one for others.
	CHECK(rule.when()[0].right.first == 1);
	CHECK(rule.when()[1].right.first == INT32_MAX);
}

namespace {

	/// An NPC that asks for the number DONE.
	NpcScript asksDone(const std::string& before, const std::string& after = "") {
		Server server;
		server.npcFile(
			"kevin.lua",
			before
				+ dialogue(
					"{ when = { { expr = { questValue = DONE }, op = \"=\", rhs = 1 } }, "
					"actions = { { setQuestValue = { id = DONE, value = 2 } } } }"
				)
				+ after
		);
		return server.npcs().npcs.at(0);
	}

} // namespace

TEST_CASE("named_number_is_read", "[npc]") {
	const NpcScript npc = asksDone("local DONE = 8200\n");
	CHECK(npc.rules.at(0).when.at(0).left.kind == Expr::Kind::QuestValue);
	CHECK(npc.rules[0].when[0].left.first == 8200);
	CHECK(npc.rules[0].actions.at(0).target.first == 8200);
	CHECK(npc.unreadable.empty());
	// A field of that name is something else.
	CHECK(asksDone("local DONE = 8200\nlocal t = {}\nt.DONE = 1\n").unreadable.empty());
}

TEST_CASE("changed_name_is_not_a_number", "[npc]") {
	const std::string done = "local DONE = 8200\n";
	CHECK(asksDone(done, "DONE = 8201\n").unreadable.size() == 2);
	CHECK(asksDone(done, "npc:onSay(function(a) DONE = 8201 end)\n").unreadable.size() == 2);
	CHECK(asksDone(done, "local a\na, DONE = 1, 2\n").unreadable.size() == 2);
	CHECK(asksDone(done, "local a = {}\nDONE, a[1].x = 1, 2\n").unreadable.size() == 2);
	CHECK(asksDone(done, "local function f(a, DONE) end\n").unreadable.size() == 2);
	CHECK(asksDone(done, "for _, DONE in ipairs({}) do end\n").unreadable.size() == 2);
	CHECK(asksDone(done + "local DONE = 8201\n").unreadable.size() == 2);
	CHECK(asksDone(done, "local a\nlocal DONE = 8201\n").unreadable.size() == 2);
	CHECK(asksDone("local DONE = 8200 + 1\n").unreadable.size() == 2);
	CHECK(asksDone("DONE = 8200\n").unreadable.size() == 2);
}

namespace {

	const std::string PRICE = "local function blessingPrice(a, b, c)\n return { binary = { op = \"+\", lhs = a, rhs = b } }\nend\n";
	const std::string SETS_PRICE = "{ set = { var = \"price\", value = blessingPrice(200, 2000, 20000) } }";

	/// The only thing that cannot be read in this file.
	Unread onlyUnread(const Server& server) {
		const NpcSet set = server.npcs();
		REQUIRE(set.npcs.size() == 1);
		REQUIRE(set.npcs[0].unreadable.size() == 1);
		return set.npcs[0].unreadable[0];
	}

	Unread onlyUnread(const std::string& text) {
		Server server;
		server.npcFile("kevin.lua", text);
		return onlyUnread(server);
	}

	std::string answers(const std::string& actions) {
		return dialogue("{ when = {}, actions = " + actions + " },");
	}

	std::set<uint32_t> numbersOf(const std::vector<UnreadSet>& sets) {
		std::set<uint32_t> numbers;
		for (const UnreadSet& set : sets) {
			CHECK_FALSE(set.value);
			numbers.insert(set.number);
		}
		return numbers;
	}

} // namespace

TEST_CASE("price_is_calculated", "[npc]") {
	const Unread price = onlyUnread(PRICE + answers("{ " + SETS_PRICE + " }"));
	CHECK(price.kind == Unread::Kind::Price);
	CHECK_FALSE(price.hides_quest);
	CHECK(onlyUnread(answers("{ { deleteMoney = cost() } }")).kind == Unread::Kind::Price);
	CHECK(onlyUnread(answers("{ { set = { var = \"amount\", value = cost() } } }")).kind == Unread::Kind::Value);
}

TEST_CASE("price_beside_quest_answers_hides_nothing", "[npc]") {
	const std::string actions = "{ " + SETS_PRICE + ", { setQuestValue = { id = 101, value = 1 } } }";
	CHECK_FALSE(onlyUnread(PRICE + answers(actions)).hides_quest);
	const std::string appended = PRICE + "local npc = NpcType(\"Norf\")\nlocal rules = {}\nNpcAppendRules(rules, { { when = {}, actions = "
		+ actions + " } })\nnpc:dialogue(NpcDialogue({ rules = rules }))\n";
	CHECK_FALSE(onlyUnread(appended).hides_quest);
	// The price itself depends on a quest.
	CHECK(
		onlyUnread("local function blessingPrice() return player:getStorageValue(5) end\n" + answers("{ " + SETS_PRICE + " }")).hides_quest
	);
}

TEST_CASE("reward_list_filled_by_a_loop", "[npc]") {
	Server server;
	server.npcFile(
		"henricus.lua",
		"local blessings = { 101, 102, 103, 104, 105 }\nlocal give = { { say = \"x\" } }\n"
		"for _, id in ipairs(blessings) do give[#give + 1] = { setQuestValue = { id = id, value = 1 } } end\n"
			+ answers("give")
	);
	const Unread give = onlyUnread(server);
	CHECK(give.kind == Unread::Kind::Action);
	CHECK(give.hides_quest);
	const std::set<uint32_t> numbers = numbersOf(server.npcs().unread_sets);
	for (uint32_t number = 101; number <= 105; ++number) {
		CHECK(numbers.contains(number));
	}
}

TEST_CASE("answers_made_by_a_function", "[npc]") {
	const auto ruprecht = [](const std::string& actions) {
		return "local npc = NpcType(\"Ruprecht\")\nlocal rules = {}\nlocal function on(when, actions)\n when[#when + 1] = { select = true "
			   "}\n"
			   " NpcAppendRules(rules, { { when = when, actions = actions } })\nend\n"
			   "on({ { words = { \"yes\" } } }, { "
			+ actions + " })\nnpc:dialogue(NpcDialogue({ rules = rules }))\n";
	};
	const Unread trade = onlyUnread(ruprecht("{ delete = { item = 6526, count = 1 } }"));
	CHECK(trade.kind == Unread::Kind::Answers);
	CHECK_FALSE(trade.hides_quest);
	CHECK(onlyUnread(ruprecht("{ setQuestValue = { id = 5, value = 1 } }")).hides_quest);
	const Unread inside
		= onlyUnread("local function make() return { { setQuestValue = { id = 5, value = 1 } } } end\n" + dialogue("make()"));
	CHECK(inside.kind == Unread::Kind::Answers);
	CHECK(inside.hides_quest);
}

TEST_CASE("short_forms_hide_quest_values", "[npc]") {
	const auto hides = [](const std::string& before, const std::string& rules) {
		INFO(rules);
		const Unread unread = onlyUnread("local X = 5\n" + before + dialogue(rules));
		CHECK(unread.kind == Unread::Kind::Answers);
		return unread.hides_quest;
	};
	const std::string names = "local rule, quest, setQuest = NpcTalk.rule, NpcTalk.quest, NpcTalk.setQuest\n";
	CHECK(hides("", "NpcTalk.join({ rule({ quest(X, 1) }, { \"a\" }) })"));
	CHECK(hides("", "rule({ \"a\" }, { setQuest(X, 1) })"));
	CHECK(hides("", "rule({ \"a\" }, { NpcTalk.setQuest(X, 1) })"));
	CHECK(hides("local more = { rule({ quest(X, 1) }, {}) }\n", "NpcTalk.join(more)"));
	CHECK_FALSE(hides("", "rule({ \"a\" }, { \"b\" })"));
	CHECK_FALSE(hides("", "rule({ \"quest\" }, { \"setQuest(\" })"));
	CHECK_FALSE(hides("local quest = NpcTalk.quest\n", "rule({ \"a\" }, { \"b\" })"));
	// Names given together are not told apart.
	CHECK(hides(names, "rule({ \"a\" }, { \"b\" })"));
}

TEST_CASE("missing_shared_answers", "[npc]") {
	const Unread missing = onlyUnread(
		"local npc = NpcType(\"Suzy\")\nlocal rules = {}\nNpcAppendRules(rules, NpcCatalogs[\"nowhere\"])\n"
		"npc:dialogue(NpcDialogue({ rules = rules }))\n"
	);
	CHECK(missing.kind == Unread::Kind::SharedAnswers);
	// Nobody can say that there is none.
	CHECK(missing.hides_quest);
}

TEST_CASE("number_of_a_quest_value_is_calculated", "[npc]") {
	const Unread sets = onlyUnread(answers("{ { setQuestValue = { id = pick(), value = 1 } } }"));
	CHECK(sets.kind == Unread::Kind::Number);
	CHECK(sets.hides_quest);
	const Unread asks = onlyUnread(dialogue("{ when = { { expr = { questValue = pick() }, op = \"=\", rhs = 1 } }, actions = {} },"));
	CHECK(asks.kind == Unread::Kind::Number);
	CHECK_FALSE(asks.hides_quest);
}

TEST_CASE("code_in_an_npc_file_sets_a_number", "[npc]") {
	const auto custom = [](const std::string& code) {
		Server server;
		server.npcFile(
			"barry.lua",
			"local WAIT = 45\nlocal ids = { 7, 8 }\n" + dialogue("{ when = {}, actions = { { custom = \"setStorageValue\" } } },")
				+ "npc:onCustomAction(\"setStorageValue\", function(npcRef, player)\n player:setStorageValue(" + code + ")\nend)\n"
		);
		return server.npcs();
	};
	const NpcSet plain = custom("30224, 6");
	REQUIRE(plain.unread_sets.size() == 1);
	CHECK(plain.unread_sets[0].number == 30224);
	CHECK(plain.unread_sets[0].value == 6);
	CHECK(plain.unread_sets[0].where.place.line == 10);
	CHECK(plain.npcs.at(0).unreadable.empty());
	const NpcSet counter = custom("30224, player:getStorageValue(30224) + 1");
	REQUIRE(counter.unread_sets.size() == 1);
	CHECK_FALSE(counter.unread_sets[0].value);
	CHECK(custom("WAIT, -1").unread_sets.at(0).number == 45);
	CHECK(custom("WAIT, -1").unread_sets.at(0).value == -1);

	const NpcSet computed = custom("ids[1], 1");
	REQUIRE(computed.npcs.at(0).unreadable.size() == 1);
	CHECK(computed.npcs[0].unreadable[0].kind == Unread::Kind::Number);
	CHECK(computed.npcs[0].unreadable[0].hides_quest);
	const std::set<uint32_t> numbers = numbersOf(computed.unread_sets);
	CHECK(numbers.contains(7));
	CHECK(numbers.contains(8));
}

TEST_CASE("dialogue_from_a_variable_is_listed", "[npc]") {
	const Unread unread = onlyUnread(
		"local npc = NpcType(\"Kevin\")\nlocal d = NpcDialogue({ rules = { { actions = { { setQuestValue = { id = 40, value = 1 } } } } } "
		"})\n"
		"npc:dialogue(d)\n"
	);
	CHECK(unread.kind == Unread::Kind::Answers);
	CHECK(unread.hides_quest);
	CHECK(unread.where.place.line == 3);
}
