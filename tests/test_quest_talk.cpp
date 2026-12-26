#include "quest/npc_answer.h"
#include "quest/quest_talk.h"
#include "support/quest_samples.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <format>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace rme::quest;
using namespace rme::quest::samples;

namespace {

	const std::string HELLO = rule(words("hi$") + GREETING, "{ say = \"Hello.\" }");
	const std::string SELECT = "{ select = true },";

	/// A quest that talks through Kevin.
	std::string kevinQuest(const std::string& answers) {
		return "return { name = \"Q\", numbers = { a = 50 }, uses = { b = 60 },\n steps = { { name = \"First\", npc = \"KEVIN\", answers = "
			   "{\n"
			+ answers + "\n} } } }";
	}

	NpcSet joined(const Server& server) {
		const QuestFileSet quests = server.questFiles();
		for (const FileProblem& problem : quests.problems) {
			FAIL(problem.error.message);
		}
		NpcSet npcs = server.npcs();
		JoinTalks(npcs, quests);
		return npcs;
	}

	/// Talks to the first NPC.
	struct Talk {
		NpcSet set;
		PlayState state{.numbers = {{50, 0}, {60, 0}}, .items = {}};
		Session session;
		PlayerFacts facts;
		std::set<uint32_t> quest_items{100, 101};
		Unknowns unknowns{
			.chance = [](int64_t low, int64_t) { return low; },
			.outside_number = [](uint32_t) { return 0; },
		};

		explicit Talk(const Server& server) : set(joined(server)) {}

		[[nodiscard]] TalkWorld world() const {
			return {.state = state, .quest_items = quest_items, .facts = facts, .unknowns = unknowns};
		}
		/// What is said, after the talk has gone on.
		std::optional<AnswerEffect> say(const std::string& text, Situation situation = Situation::Default) {
			const auto answer = ChooseAnswer(set.npcs[0], situation, text, session, world());
			if (!answer) {
				return std::nullopt;
			}
			CHECK(answer->certain);
			AnswerEffect effect = RunAnswer(set.npcs[0], *answer, session, world());
			session = effect.session;
			state = effect.state;
			return effect;
		}
		/// The first line of the answer.
		std::string line(const std::string& text, Situation situation = Situation::Default) {
			const auto effect = say(text, situation);
			return !effect ? "-" : effect->said.empty() ? "" : effect->said.front();
		}
	};

} // namespace

TEST_CASE("first_fitting_answer_wins", "[quest]") {
	Server server;
	server.npc("Kevin", HELLO);
	server.quest(
		"q.lua",
		kevinQuest(
			"{ words = \"ring$\", needs = { a = 1 }, takes = { { id = 100 } }, says = \"Thanks.\", sets = { a = 2 } },"
			"{ words = \"ring$\", needs = { a = 1 }, says = \"Lost it?\" },"
			"{ words = \"ring$\", says = \"What ring?\" }"
		)
	);
	Talk talk(server);
	CHECK(talk.line("ring") == "What ring?");
	talk.state.numbers[50] = 1;
	CHECK(talk.line("the ring") == "Lost it?");
	talk.state.items[100] = 1;
	CHECK(talk.line("ring") == "Thanks.");
	CHECK(talk.state.numbers.at(50) == 2);
	CHECK_FALSE(talk.state.items.contains(100));
}

TEST_CASE("every_condition_of_an_answer_counts", "[quest]") {
	const auto fits = [](const std::string& condition, const auto& change) {
		Server server;
		server.npc("Kevin", HELLO).quest("q.lua", kevinQuest("{ words = \"x\", says = \"yes\", " + condition + " }"));
		Talk talk(server);
		change(talk);
		return talk.line("x") == "yes";
	};
	const auto number = [](int64_t value) { return [value](Talk& talk) { talk.state.numbers[60] = value; }; };
	const auto item = [](int64_t count) { return [count](Talk& talk) { talk.state.items[100] = count; }; };
	CHECK(fits("needs = { b = 2 }", number(2)));
	CHECK_FALSE(fits("needs = { b = 2 }", number(3)));
	CHECK(fits("needs = { b = { min = 2 } }", number(9)));
	CHECK_FALSE(fits("needs = { b = { min = 2 } }", number(1)));
	CHECK(fits("needs = { b = { min = 2, max = 4 } }", number(4)));
	CHECK_FALSE(fits("needs = { b = { min = 2, max = 4 } }", number(5)));
	CHECK(fits("level = 200", [](Talk&) {}));
	CHECK_FALSE(fits("level = 201", [](Talk&) {}));
	CHECK_FALSE(fits("premium = true", [](Talk& talk) { talk.facts.premium = false; }));
	// The same item twice in a list is one count.
	CHECK_FALSE(fits("has = { { id = 100, key = 1 }, { id = 100, key = 2 } }", item(1)));
	CHECK(fits("has = { { id = 100, key = 1 }, { id = 100, key = 2 } }", item(2)));
	CHECK_FALSE(fits("takes = { { id = 100, count = 3 } }", item(2)));
	CHECK_FALSE(fits("wears = { { id = 100 } }", item(0)));
	CHECK(fits("wears = { { id = 100 } }", item(1)));
}

TEST_CASE("an_answer_gives_what_is_in_the_bag", "[quest]") {
	Server server;
	server.npc("Kevin", HELLO);
	server.quest(
		"q.lua",
		kevinQuest(
			"{ words = \"x\", gives = { { id = 7, count = 2, inside = { { id = 101, count = 3 }, { id = 100 } } } }, "
			"gives_money = 5, says = { \"One\", \"Two\" }, effect = 3 }"
		)
	);
	Talk talk(server);
	const auto effect = talk.say("x");
	REQUIRE(effect);
	CHECK(effect->said == std::vector<std::string>{"One", "Two"});
	CHECK(talk.state.items == std::map<uint32_t, int64_t>{{100, 2}, {101, 6}});
	const std::vector<NpcAction>& actions = talk.set.npcs[0].rules[0].actions;
	REQUIRE(std::ranges::contains(actions, NpcAction::Kind::CreateMoney, &NpcAction::kind));
	CHECK(std::ranges::find(actions, NpcAction::Kind::CreateMoney, &NpcAction::kind)->value.first == 5);
}

TEST_CASE("never_in_a_greeting", "[quest]") {
	Server server;
	server.npc("Kevin", HELLO).quest("q.lua", kevinQuest("{ words = \"key$\", says = \"Quest.\" }"));
	Talk talk(server);
	CHECK(talk.line("hi key", Situation::Address) == "Hello.");
	CHECK(talk.line("key") == "Quest.");
}

TEST_CASE("question_of_two_files", "[quest]") {
	Server server;
	server.npc(
		"Kevin",
		HELLO + rule(words("bank$"), "{ say = \"Sure?\" }," + setsTopic(1)) + rule(words("yes$") + topic(1), "{ say = \"Own.\" }")
	);
	const auto file = [](const std::string& word) {
		return std::format(
			"return {{ name = \"{0}\", steps = {{ {{ name = \"S\", npc = \"Kevin\", answers = {{"
			"{{ words = \"yes$\", after = \"sure\", says = \"{0} it is.\" }}, {{ words = \"{0}$\", asks = \"sure\", says = \"{0}?\" }} }} "
			"}} }} }}",
			word
		);
	};
	server.quest("a.lua", file("apple")).quest("b.lua", file("pear"));
	Talk talk(server);
	CHECK(talk.line("yes") == "-");
	CHECK(talk.line("pear") == "pear?");
	CHECK(talk.session.topic == FIRST_QUESTION + 1);
	CHECK(talk.line("yes") == "pear it is.");
	CHECK(talk.line("apple") == "apple?");
	CHECK(talk.session.topic == FIRST_QUESTION);
	CHECK(talk.line("yes") == "apple it is.");
	CHECK(talk.line("bank") == "Sure?");
	CHECK(talk.line("yes") == "Own.");
}

TEST_CASE("teleport_ends_the_talk", "[quest]") {
	Server server;
	server.npc("Kevin", HELLO);
	server.quest(
		"q.lua",
		kevinQuest("{ words = \"sail$\", teleport = { 1, 2, 7 } }, { words = \"bye$\", ends = true }, { words = \"x\" }")
	);
	Talk talk(server);
	CHECK(talk.say("sail")->ended);
	CHECK(talk.say("bye")->ended);
	CHECK_FALSE(talk.say("x")->ended);
}

TEST_CASE("own_rules_stay_as_they_are", "[quest]") {
	const std::string own = HELLO + rule(words("hi$") + GREETING + asks(60, "=", 0), "{ say = \"New here?\" }," + setsTopic(2))
		+ rule(words("yes$") + topic(2), "{ say = \"Good.\" }") + rule(words("oh$") + topic(2), "{ repeatPrevious = true }")
		+ rule(words("job$"), "{ say = \"Long.\" }") + rule(words("job$") + SELECT, "{ say = \"Short.\" }")
		+ rule(words("job$") + has(100) + has(101), "{ say = \"Never.\" }");
	Server without;
	without.npc("Kevin", own);
	Server with = without;
	with.quest("q.lua", kevinQuest("{ words = { \"hi$\", \"yes$\", \"oh$\", \"job$\" }, needs = { a = 9 }, says = \"Quest.\" }"));
	for (const Situation situation : {Situation::Address, Situation::Default}) {
		for (const int64_t at_topic : {0, 1, 2}) {
			for (const char* text : {"hi", "yes", "oh", "job", "nothing"}) {
				Talk before(without);
				Talk after(with);
				before.session.topic = after.session.topic = at_topic;
				CHECK(before.line(text, situation) == after.line(text, situation));
				CHECK(before.session == after.session);
			}
		}
	}
}

TEST_CASE("a_joined_rule_knows_its_step", "[quest]") {
	Server server;
	server.npc("Bob", HELLO).npc("Kevin", HELLO).quest("q.lua", kevinQuest("{ words = \"a\" },\n{ words = \"b\" }"));
	const NpcSet set = joined(server);
	CHECK(set.npcs[0].rules.size() == 1);
	REQUIRE(set.npcs[1].rules.size() == 3);
	const NpcRule& second = set.npcs[1].rules[1];
	REQUIRE(second.of_file);
	CHECK(second.of_file->at.quest == 0);
	CHECK(second.of_file->at.step == 0);
	CHECK(second.of_file->answer == 1);
	CHECK(set.files[second.where.file].relative == "quests/q.lua");
	CHECK(second.where.place.line == 4);
	CHECK_FALSE(set.npcs[1].rules[2].of_file);
}

TEST_CASE("bags_in_bags_have_a_largest_count", "[quest]") {
	QuestItem item{.id = 8, .count = 500};
	for (uint32_t id = 7; id > 0; --id) {
		QuestItem bag{.id = id, .count = 500};
		bag.inside = {item, item};
		item = std::move(bag);
	}
	const std::vector<ChestItem> all = AllItems({item});
	REQUIRE(all.size() == 8);
	CHECK(all[0].count == 500);
	CHECK(all[1].count == 500'000);
	for (size_t i = 3; i < all.size(); ++i) {
		CHECK(all[i].count == MOST_OF_ONE_ITEM);
	}
}

TEST_CASE("an_answer_gives_an_outfit_and_counts", "[quest]") {
	Server server;
	server.npc("Kevin", HELLO);
	server.quest(
		"q.lua",
		"return { name = \"Q\", numbers = { a = 50, c = 51 }, steps = { { name = \"First\", npc = \"Kevin\", answers = { { words = \"x\", "
		"gives_experience = 5, gives_outfit = { looks = { 1 } }, says = \"Yes.\", sets = { c = 7 }, adds = { a = 2 } } } } } }"
	);
	Talk talk(server);
	const std::vector<NpcAction>& actions = talk.set.npcs[0].rules[0].actions;
	std::vector<std::string> names;
	for (const NpcAction& action : actions) {
		names.push_back(action.name);
		CHECK(IsReadable(action));
	}
	CHECK(names == std::vector<std::string>{"addExperience", "addOutfit", "say", "setQuestValue", "setQuestValue"});
	const auto effect = talk.say("x");
	REQUIRE(effect);
	CHECK(talk.state.numbers == std::map<uint32_t, int64_t>{{50, 2}, {51, 7}, {60, 0}});
	talk.say("x");
	CHECK(talk.state.numbers.at(50) == 4);
	talk.state.numbers[50] = INT32_MAX - 1;
	talk.say("x");
	CHECK(talk.state.numbers.at(50) == INT32_MAX);
}
