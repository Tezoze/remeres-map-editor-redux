#include "quest/quest_draft_checks.h"

#include "quest/quest_edits.h"
#include "quest/quest_form.h"
#include "support/quest_samples.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <algorithm>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace rme::quest;
using namespace rme::quest::samples;
using Catch::Matchers::ContainsSubstring;

namespace {

	using Kind = QuestNode::Kind;

	const std::string HELLO_RULE
		= "{ when = { { situation = \"address\" }, { words = { \"hi$\" } } }, actions = { { say = \"Hello.\" } } },";
	const std::string REPEATS = "{ when = { { words = { \"x\" } } }, actions = { { repeatPrevious = true } } },";

	QuestFile parsed(std::string_view text) {
		auto quest = ReadQuestFile(text);
		REQUIRE(quest);
		return WithoutLines(std::move(*quest));
	}

	std::string talk(std::string_view npc, std::string_view answers, uint32_t number = 50010) {
		return std::format(
			"return {{ name = 'Q', numbers = {{ a = {} }}, steps = {{ {{ name = 'S', npc = '{}', answers = {{ {} }} }} }} }}",
			number,
			npc,
			answers
		);
	}

	DraftSource sourceOf(const Server& server) {
		NpcSet npcs = ReadNpcs(server.files(), server.reader(), {});
		QuestFileSet quests = ReadQuestFiles(server.files(), server.reader(), npcs, server.lists(), {});
		JoinTalks(npcs, quests);
		QuestBook book = BuildQuestBook(std::move(npcs), server.scripts(), std::move(quests), {}, {});
		book.lists = server.lists();
		DraftSource source = MakeDraftSource("/no/such/folder", server.files(), book, server.reader());
		source.all_quests = server.files().quests;
		source.all_script_logs = server.files().script_logs;
		return source;
	}

	ServerFile file(const std::string& name) {
		return {.path = "quests/" + name, .relative = "quests/" + name, .layer = 0};
	}

} // namespace

TEST_CASE("message_leads_to_its_part", "[quest]") {
	Server server;
	server.npc("X", HELLO_RULE);
	const DraftSource source = sourceOf(server);
	QuestFile quest = parsed(talk("X", "{ words = 'a' }, { words = 'b' }"));
	CHECK(CheckDraft(source, file("q.lua"), quest).empty());

	std::get<QuestTalk>(quest.steps[0].what).answers[1].words = {"\xC3\xA4"};
	auto messages = CheckDraft(source, file("q.lua"), quest);
	REQUIRE(messages.size() == 1);
	CHECK(messages[0].stops);
	CHECK(messages[0].at == QuestNode{.kind = Kind::Answer, .index = 0, .answer = 1});
	CHECK_THAT(messages[0].text, ContainsSubstring("must start with a letter"));
	CHECK_FALSE(messages[0].text.contains("left out"));

	std::get<QuestTalk>(quest.steps[0].what).npc = "";
	messages = CheckDraft(source, file("q.lua"), quest);
	REQUIRE_FALSE(messages.empty());
	CHECK(messages[0].at == QuestNode{.kind = Kind::Step, .index = 0});

	quest = WithLog(parsed(talk("X", "{ words = 'a' }")));
	quest.log->missions[0].name = "M";
	quest.log->missions[0].texts = {{1, std::string(200, 'x')}};
	messages = CheckDraft(source, file("q.lua"), quest);
	REQUIRE(messages.size() == 1);
	CHECK(messages[0].at == QuestNode{.kind = Kind::Mission, .index = 0});
}

TEST_CASE("note_does_not_stop", "[quest]") {
	Server server;
	server.npc("X", HELLO_RULE);
	const auto messages = CheckDraft(sourceOf(server), file("q.lua"), parsed(talk("X", "{ words = 'a', asks = 'who' }")));
	REQUIRE(messages.size() == 1);
	CHECK_FALSE(messages[0].stops);
	CHECK(messages[0].at == QuestNode{.kind = Kind::Answer});
	CHECK_THAT(messages[0].text, ContainsSubstring("nobody can answer"));
}

TEST_CASE("unread_npc_is_one_message", "[quest]") {
	Server server;
	server.npcFile("X.lua", "local npc = NpcType(\"X\")\nnpc:dialogue(makeTalk())\n");
	const auto messages = CheckDraft(
		sourceOf(server),
		file("q.lua"),
		parsed(
			"return { name = 'Q', numbers = { a = 50010 }, steps = { { name = 'S', npc = 'X', answers = { { words = 'a' } } }, "
			"{ name = 'T', npc = 'X', answers = { { words = 'b' } } } } }"
		)
	);
	REQUIRE(messages.size() == 1);
	CHECK_FALSE(messages[0].stops);
	CHECK(messages[0].at == QuestNode{.kind = Kind::Step});
	CHECK(messages[0].text == "X has more answers in a script that cannot be read, they are not shown");
}

TEST_CASE("joined_talks_do_not_confuse", "[quest]") {
	Server server;
	server.npc("Good", HELLO_RULE + REPEATS);
	server.npc("Bad", REPEATS + HELLO_RULE);
	server.quest("a.lua", talk("Good", "{ words = 'a' }"));
	const DraftSource source = sourceOf(server);
	CHECK(CheckDraft(source, file("a.lua"), parsed(talk("Good", "{ words = 'b' }"))).empty());
	const auto messages = CheckDraft(source, file("b.lua"), parsed(talk("Bad", "{ words = 'b' }", 50011)));
	REQUIRE(messages.size() == 1);
	CHECK_THAT(messages[0].text, ContainsSubstring("repeatPrevious"));
}

TEST_CASE("other_quest_that_would_fall_out", "[quest]") {
	Server server;
	server.npc("X", HELLO_RULE);
	server.quest("a.lua", talk("X", "{ words = 'a' }", 50001));
	server.quest("b.lua", "return { broken");
	server.quest("c.lua", talk("X", "{ words = 'c' }", 50003));
	const DraftSource source = sourceOf(server);
	CHECK(CheckDraft(source, file("a.lua"), parsed(talk("X", "{ words = 'a' }", 50001))).empty());
	const auto messages = CheckDraft(source, file("a.lua"), parsed(talk("X", "{ words = 'a' }", 50003)));
	REQUIRE(messages.size() == 1);
	CHECK(messages[0].stops);
	CHECK(messages[0].text == "quests/c.lua would be left out: the number 50003 already belongs to \"Q\"");
}

TEST_CASE("quest_that_counts_again_may_not_fall_out_again", "[quest]") {
	Server server;
	server.npc("X", HELLO_RULE);
	const QuestFile clash = parsed(talk("X", "{ words = 'a' }", 50003));
	const QuestFile solved = parsed(talk("X", "{ words = 'a' }", 50001));
	server.quest("a.lua", talk("X", "{ words = 'a' }", 50003));
	server.quest("c.lua", talk("X", "{ words = 'c' }", 50003));
	DraftSource source = sourceOf(server);
	// It is out already, so that is not the fault of the draft.
	CHECK(CheckDraft(source, file("a.lua"), clash).empty());
	CHECK(CheckDraft(source, file("a.lua"), solved).empty());
	MarkDraftSaved(source, file("a.lua"), solved);
	const auto messages = CheckDraft(source, file("a.lua"), clash);
	REQUIRE(messages.size() == 1);
	CHECK(messages[0].stops);
}

TEST_CASE("free_number", "[quest]") {
	Server server;
	server.npc("X", HELLO_RULE + std::format("{{ when = {{ {} }}, actions = {{ {} }} }},", words("a"), sets(50001, 1)));
	server.script("s.lua", onUse("id(5)", "player:setStorageValue(50002, 1)"));
	server.quest("a.lua", "return { numbers = { a = 50000 }, colour = 1 }");
	DraftSource source = sourceOf(server);
	CHECK(FreeNumber(source, {}) == 50003U);
	Server other;
	other.quest("own/z.lua", talk("X", "", 50003));
	source.all_quests = other.files().quests;
	source.read = [&, first = server.reader(), second = other.reader()](const std::filesystem::path& path) {
		const auto text = second(path);
		return text ? text : first(path);
	};
	source.all_quests.push_back(file("a.lua"));
	CHECK(FreeNumber(source, {}) == 50004U);
	CHECK(FreeNumber(source, NewQuest("N", 50004)) == 50005U);
	for (uint32_t number = 50000; number < 60000; ++number) {
		source.used_numbers.insert(number);
	}
	CHECK_FALSE(FreeNumber(source, {}));
}

TEST_CASE("free_number_knows_script_logs", "[quest]") {
	Server server;
	server.npc("X", HELLO_RULE);
	server.scriptLog(
		"a.lua",
		"Game.createQuest('A', { missions = { { name = 'M', description = function(player)\n return player:getStorageValue(50000)\nend } } "
		"})"
	);
	server.scriptLog("b.lua", "Game.createQuest('B', { storageId = 50001");
	// An open quote leaves no tokens at all.
	server.scriptLog("c.lua", "Game.createQuest('C', { storageId = 50002, missions = { { name = 'M } } })");
	// It replaces nothing of this version, but its number is taken all the same.
	Server other;
	other.scriptLog("old.lua", "Game.createQuest('D', { storageId = 50003, missions = {} })");
	DraftSource source = sourceOf(server);
	source.all_script_logs.append_range(other.files().script_logs);
	source.read = [first = server.reader(), second = other.reader()](const std::filesystem::path& path) {
		const auto text = second(path);
		return text ? text : first(path);
	};
	CHECK(FreeNumber(source, {}) == 50004U);
}

TEST_CASE("file_name_of_a_new_quest", "[quest]") {
	Server server;
	server.quest("own/key.lua", "");
	const DraftSource source = sourceOf(server);
	const auto name = [&](std::string_view quest) {
		const auto place = PlaceOfNewQuest(source, 0, quest);
		return place ? place->relative : "";
	};
	CHECK(name("The lost key") == "quests/own/the_lost_key.lua");
	CHECK(name("\xC3\x84pfel & Birnen!") == "quests/own/aepfel_birnen.lua");
	CHECK(name("Eleonore's 2nd ring") == "quests/own/eleonores_2nd_ring.lua");
	CHECK(name("  ../..") == "");
	CHECK_THAT(PlaceOfNewQuest(source, 860, "Key").error(), ContainsSubstring("quests/own/key.lua already"));
	const auto place = PlaceOfNewQuest(source, 860, "Lamp");
	REQUIRE(place);
	CHECK(place->path == std::filesystem::path("/no/such/folder/versions/860/quests/own/lamp.lua"));
	CHECK(place->layer == 860);
	CHECK(PlaceOfNewQuest(source, 0, "Lamp")->path == std::filesystem::path("/no/such/folder/quests/own/lamp.lua"));
}

TEST_CASE("new_quest_can_be_saved", "[quest]") {
	const Server server;
	const QuestFile quest = NewQuest("The lost key", 50000);
	const auto messages = CheckDraft(sourceOf(server), file("own/key.lua"), quest);
	CHECK(std::ranges::none_of(messages, &DraftMessage::stops));
	CHECK(quest.numbers.front().name == "state");
}

TEST_CASE("empty_worn_item_is_a_mistake", "[quest]") {
	Server server;
	server.npc("X", HELLO_RULE);
	const QuestNode answer{.kind = Kind::Answer};
	const QuestFile quest = WithField(parsed(talk("X", "{ words = 'a' }")), answer, FieldId::Wears, std::vector<ItemId>{{}});
	bool shown = false;
	for (const FormGroup& group : FormOf(quest, answer)) {
		for (const FormField& field : group.fields) {
			shown |= field.id == FieldId::Wears && field.value == FieldValue(std::vector<ItemId>{{}});
		}
	}
	CHECK(shown);
	const auto messages = CheckDraft(sourceOf(server), file("q.lua"), quest);
	REQUIRE_FALSE(messages.empty());
	CHECK(messages[0].stops);
	CHECK(messages[0].at == answer);
}

TEST_CASE("worn_items_stop_saving", "[quest]") {
	Server server;
	server.npc("X", HELLO_RULE).items(R"(ItemCatalog(items: [
		Item(id: 200, name: "boots", slot_type: Feet),
		Item(id: 201, name: "more boots", slot_type: Feet),
	]))");
	DraftSource source = sourceOf(server);
	const QuestFile wrong
		= parsed(talk("X", "{ words = 'a', wears = { { id = 200 } } }, { words = 'b', wears = { { id = 200 }, { id = 201 } } }"));
	const auto messages = CheckDraft(source, file("q.lua"), wrong);
	REQUIRE(messages.size() == 1);
	CHECK(messages[0].stops);
	CHECK(messages[0].at == QuestNode{.kind = Kind::Answer, .index = 0, .answer = 1});
	CHECK(messages[0].text == "step \"S\": nobody can wear the item 201 (more boots) and the item 200 (boots) at once");

	MarkDraftSaved(source, file("q.lua"), wrong);
	CHECK(source.left_out.contains("quests/q.lua"));
	MarkDraftSaved(source, file("q.lua"), parsed(talk("X", "{ words = 'a', wears = { { id = 200 } } }")));
	CHECK(source.left_out.empty());
}

TEST_CASE("new_parts_say_what_is_missing", "[quest]") {
	using Lines = std::vector<std::string>;
	const Server server;
	const DraftSource source = sourceOf(server);
	const auto lines_of = [&](const QuestFile& quest) {
		Lines lines;
		for (const DraftMessage& message : CheckDraft(source, file("own/q.lua"), quest)) {
			if (message.stops) {
				lines.push_back(LineOf(message));
			}
		}
		std::ranges::sort(lines);
		return lines;
	};
	const auto with_step = [](StepKind kind) {
		return WithField(WithStep(NewQuest("Q", 50000), 0, kind), {.kind = Kind::Step}, FieldId::Name, std::string("S"));
	};
	const std::string place = "Missing: step \"S\": the place on the map";
	CHECK(lines_of(with_step(StepKind::Talk)) == Lines{"Missing: step \"S\": the NPC", "Missing: step \"S\": what the player says"});
	CHECK(lines_of(with_step(StepKind::Use)) == Lines{place, "Missing: step \"S\": the thing that is used"});
	CHECK(
		lines_of(with_step(StepKind::Chest))
		== Lines{"Missing: step \"S\": the number of the chest", place, "Missing: step \"S\": the thing at this place"}
	);
	CHECK(lines_of(with_step(StepKind::Door)) == Lines{place, "Missing: step \"S\": the thing at this place"});
	CHECK(lines_of(with_step(StepKind::Walk)) == Lines{place});
	CHECK(lines_of(with_step(StepKind::Script)) == Lines{"Missing: step \"S\": the file of the script"});
	CHECK(lines_of(NewQuest("", 50000)) == Lines{"Missing: the name of the quest"});
	CHECK(
		lines_of(WithStep(NewQuest("Q", 50000), 0, StepKind::Walk))
		== Lines{"Missing: the name of the step", "Missing: the place on the map"}
	);
	CHECK(lines_of(WithLog(NewQuest("Q", 50000))) == Lines{"Missing: a text for the mission", "Missing: the name of the mission"});
	QuestFile bare = NewQuest("Q", 50000);
	bare.numbers.clear();
	bare = WithLog(std::move(bare));
	CHECK_FALSE(std::ranges::contains(lines_of(bare), "Missing: the number and the value the log starts with"));
	bare.log->starts = QuestNumberValue(0, 1);
	CHECK(std::ranges::contains(lines_of(bare), "Missing: the number and the value the log starts with"));
	CHECK(lines_of(Without(WithLog(NewQuest("Q", 50000)), {.kind = Kind::Mission})) == Lines{"Missing: a mission for the log"});
}

TEST_CASE("unfilled_fields_lead_to_their_part", "[quest]") {
	Server server;
	server.npc("X", HELLO_RULE);
	const DraftSource source = sourceOf(server);
	const QuestNode answer{.kind = Kind::Answer};
	const auto messages_with = [&](FieldId id, const FieldValue& value) {
		return CheckDraft(source, file("q.lua"), WithField(parsed(talk("X", "{ words = 'a' }")), answer, id, value));
	};
	const auto missing = [&](const std::string& text, FieldId field) {
		return std::vector<DraftMessage>{{.text = "step \"S\": " + text, .at = answer, .stops = true, .unfilled = true, .field = field}};
	};
	CHECK(messages_with(FieldId::Words, std::vector<std::string>{"a", ""}) == missing("the text in an empty row", FieldId::Words));
	CHECK(messages_with(FieldId::Words, std::vector<std::string>{""}) == missing("what the player says", FieldId::Words));
	CHECK(messages_with(FieldId::Has, std::vector<QuestItem>(2)) == missing("the item in an empty row", FieldId::Has));

	CHECK(messages_with(FieldId::GivesOutfit, std::optional(QuestOutfit())) == missing("the outfit", FieldId::GivesOutfit));

	// Filled in, but wrong: the words of the reader.
	const auto wrong = messages_with(FieldId::Wears, std::vector<ItemId>{{70000}});
	REQUIRE(wrong.size() == 1);
	CHECK(LineOf(wrong[0]) == "Mistake: step \"S\": \"id\" must be 1 to 65535, not 70000");
}

TEST_CASE("two_empty_places_are_two_messages", "[quest]") {
	const Server server;
	const QuestNode step{.kind = Kind::Step};
	QuestFile quest = parsed("return { name = 'Q', numbers = { a = 50010 }, steps = { { name = 'S', walk = { at = { 1, 1, 7 } } } } }");
	QuestDrop drop;
	drop.item.id = 5;
	quest = WithField(quest, step, FieldId::Teleport, std::optional(Position(0, 0, 7)));
	quest = WithField(quest, step, FieldId::Drops, std::vector{drop});
	std::vector<std::string> texts;
	for (const DraftMessage& message : CheckDraft(sourceOf(server), file("q.lua"), quest)) {
		texts.push_back(message.text);
	}
	std::ranges::sort(texts);
	CHECK(texts == std::vector<std::string>{"step \"S\": where the item falls", "step \"S\": where the player is brought"});
}

TEST_CASE("another_file_keeps_its_words", "[quest]") {
	Server server;
	server.npc("X", HELLO_RULE).quest("a.lua", talk("X", "{ words = 'a' }", 50011));
	DraftSource source = sourceOf(server);
	source.read = [&, read = source.read](const std::filesystem::path& path) {
		return path == "quests/a.lua" ? std::optional(talk("X", "{ words = '' }", 50011)) : read(path);
	};
	const auto messages = CheckDraft(source, file("q.lua"), parsed(talk("X", "{ words = 'b' }")));
	REQUIRE(messages.size() == 1);
	CHECK(LineOf(messages[0]) == "Mistake: quests/a.lua would be left out: step \"S\": \"words\" is empty");
}

TEST_CASE("hint_counts_what_stops", "[quest]") {
	const DraftMessage note{.text = "n", .at = {}, .stops = false};
	const DraftMessage mistake{.text = "m", .at = {}, .stops = true};
	CHECK(SaveHint({}).empty());
	CHECK(SaveHint(std::vector{note, note}).empty());
	CHECK(SaveHint(std::vector{note, mistake}) == "1 thing to fix before saving");
	CHECK(SaveHint(std::vector{mistake, note, mistake}) == "2 things to fix before saving");
}

TEST_CASE("mistakes_know_their_field", "[quest]") {
	Server server;
	server.npc("X", HELLO_RULE);
	const DraftSource source = sourceOf(server);
	using Fields = std::vector<std::pair<QuestNode, std::optional<FieldId>>>;
	const auto fields_of = [&](const QuestFile& quest) {
		Fields fields;
		for (const DraftMessage& message : CheckDraft(source, file("q.lua"), quest)) {
			fields.emplace_back(message.at, message.field);
		}
		return fields;
	};
	const auto in_answers = [&](std::string_view answers) { return fields_of(parsed(talk("X", answers))); };
	const auto answer = [](uint32_t at) { return QuestNode{.kind = Kind::Answer, .index = 0, .answer = at}; };
	CHECK(in_answers("{ words = '\xC3\xA4' }") == Fields{{answer(0), FieldId::Words}});
	CHECK(in_answers("{ words = 'a', after = 'q' }") == Fields{{answer(0), FieldId::After}});
	CHECK(in_answers("{ words = 'a', wears = { { id = 5 }, { id = 5 } } }") == Fields{{answer(0), FieldId::Wears}});
	CHECK(in_answers("{ words = 'a', has = { { id = 5 } }, takes = { { id = 5 } } }") == Fields{{answer(0), FieldId::Takes}});
	CHECK(in_answers("{ words = 'a', has = { { id = 5, charges = 2 } } }") == Fields{{answer(0), FieldId::Has}});
	// Two short answers, each on one line of the file.
	CHECK(
		in_answers("{ words = 'a', after = 'q' }, { words = '\xC3\xA4' }")
		== Fields{{answer(0), FieldId::After}, {answer(1), FieldId::Words}}
	);
	QuestFile quest = parsed(talk("X", "{ words = 'a', asks = 'q' }, { words = 'b', after = 'q' }"));
	std::get<QuestTalk>(quest.steps[0].what).answers[0].ends = true;
	CHECK(fields_of(quest) == Fields{{answer(0), FieldId::Asks}});
	CHECK(fields_of(parsed(talk("Nobody", "{ words = 'a' }"))) == Fields{{{.kind = Kind::Step}, FieldId::Npc}});

	const auto with = [&](FieldId id, const FieldValue& value) {
		return fields_of(WithField(parsed(talk("X", "{ words = 'a' }, { words = 'b' }")), answer(1), id, value));
	};
	CHECK(with(FieldId::Gives, std::vector<QuestItem>(2)) == Fields{{answer(1), FieldId::Gives}});
	CHECK(with(FieldId::Takes, std::vector<QuestItem>(1)) == Fields{{answer(1), FieldId::Takes}});
	CHECK(with(FieldId::Says, std::vector<std::string>{"One.", ""}) == Fields{{answer(1), FieldId::Says}});
	CHECK(with(FieldId::Teleport, std::optional(Position(0, 0, 7))) == Fields{{answer(1), FieldId::Teleport}});
	QuestFile logged = WithMission(WithLog(parsed(talk("X", "{ words = 'a' }"))), 1);
	for (QuestMission& mission : logged.log->missions) {
		mission.name = "M";
		mission.texts = {{1, "{a} of 3"}};
	}
	CHECK(fields_of(logged).empty());
	for (const char* const wrong : {"{z}", "{a"}) {
		logged.log->missions[1].texts = {{1, "x"}, {2, wrong}};
		CHECK(fields_of(logged) == Fields{{{.kind = Kind::Mission, .index = 1}, FieldId::LogTexts}});
	}
	// A note is no mistake.
	CHECK(in_answers("{ words = 'a', asks = 'who' }") == Fields{{answer(0), std::nullopt}});
}

TEST_CASE("wrong_outfits_and_counts_know_their_field", "[quest]") {
	Server server;
	server.npc("X", HELLO_RULE);
	server.outfits(
		"<outfits><outfit type=\"0\" looktype=\"136\" name=\"Citizen\" /><outfit type=\"1\" looktype=\"128\" name=\"Citizen\" />"
		"<outfit type=\"1\" looktype=\"251\" name=\"Norseman\" /></outfits>"
	);
	const DraftSource source = sourceOf(server);
	const QuestNode answer{.kind = Kind::Answer};
	const QuestFile good = parsed(talk("X", "{ words = 'a', needs = { a = { max = 5 } }, sets = { a = 9 } }"));
	const uint32_t number = good.numbers[0].number;
	const auto wrong = [&](FieldId field, const FieldValue& value) {
		const auto messages = CheckDraft(source, file("q.lua"), WithField(good, answer, field, value));
		REQUIRE(messages.size() == 1);
		INFO(messages[0].text);
		CHECK(messages[0].stops);
		CHECK(messages[0].at == answer);
		CHECK(messages[0].field == field);
	};
	const auto outfit = [](std::vector<uint32_t> looks, std::optional<int64_t> addon = {}) {
		return std::optional(QuestOutfit{.line = 0, .looks = std::move(looks), .addon = addon});
	};
	CHECK(CheckDraft(source, file("q.lua"), WithField(good, answer, FieldId::GivesOutfit, outfit({128, 136}, 1))).empty());
	wrong(FieldId::Adds, std::vector<QuestNumberValue>{{number, 1}});
	wrong(FieldId::Adds, std::vector<QuestNumberValue>{{number, 0}});
	wrong(FieldId::GivesOutfit, outfit({999}));
	wrong(FieldId::GivesOutfit, outfit({128, 251}));
	wrong(FieldId::GivesOutfit, outfit({128, 136}, 3));
	wrong(FieldId::GivesOutfit, outfit({128, 136, 251}));

	// A warning leads to its field too, and does not stop saving.
	const auto warned = [&](const QuestFile& quest, FieldId field) {
		const auto messages = CheckDraft(source, file("q.lua"), quest);
		REQUIRE(messages.size() == 1);
		INFO(messages[0].text);
		CHECK_FALSE(messages[0].stops);
		CHECK(messages[0].at == answer);
		CHECK(messages[0].field == field);
	};
	warned(WithField(good, answer, FieldId::GivesOutfit, outfit({128})), FieldId::GivesOutfit);
	warned(parsed(talk("X", "{ words = 'a', adds = { a = 1 } }")), FieldId::Adds);
}

TEST_CASE("mistakes_at_a_place_know_their_field", "[quest]") {
	const DraftSource source = sourceOf(Server());
	using Fields = std::vector<std::pair<uint32_t, std::optional<FieldId>>>;
	const auto fields_of = [&](const QuestFile& quest) {
		Fields fields;
		for (const DraftMessage& message : CheckDraft(source, file("q.lua"), quest)) {
			CHECK(message.at.kind == Kind::Step);
			fields.emplace_back(message.at.index, message.field);
		}
		return fields;
	};
	const auto steps = [](std::string_view text) {
		return parsed(std::format("return {{ name = 'Q', numbers = {{ a = 50010 }}, steps = {{ {} }} }}", text));
	};
	const QuestFile use
		= steps("{ name = 'S', use = { on = 9, at = { 1, 1, 7 }, tool = 8 }, otherwise = { says = 'No.', teleport = { 1, 2, 7 } } }");
	CHECK(fields_of(use).empty());
	const auto broken = [&](const auto& change) {
		QuestFile quest = use;
		change(std::get<PlaceStep>(quest.steps[0].what));
		return fields_of(quest);
	};
	CHECK(broken([](PlaceStep& step) { step.at.x = 0; }) == Fields{{0, FieldId::At}});
	CHECK(broken([](PlaceStep& step) { step.item = 0; }) == Fields{{0, FieldId::Thing}});
	CHECK(broken([](PlaceStep& step) { step.tool = 70000; }) == Fields{{0, FieldId::Tool}});
	CHECK(
		broken([](PlaceStep& step) { step.does.drops.push_back({.item = {.id = 0}, .at = Position(1, 1, 7)}); })
		== Fields{{0, FieldId::Drops}}
	);
	CHECK(broken([](PlaceStep& step) { step.otherwise->says = ""; }) == Fields{{0, FieldId::OtherwiseSays}});
	CHECK(broken([](PlaceStep& step) { step.otherwise->teleport = Position(0, 0, 7); }) == Fields{{0, FieldId::OtherwiseTeleport}});
	CHECK(
		broken([](PlaceStep& step) { step.otherwise = QuestOtherwise{.says = "", .teleport = {}}; }) == Fields{{0, FieldId::OtherwiseSays}}
	);

	// Who leads onto whom.
	const std::string there = "{ name = 'There', walk = { at = { 5, 5, 7 } } }, ";
	CHECK(
		fields_of(steps(there + "{ name = 'S', walk = { at = { 6, 5, 7 } }, teleport = { 5, 5, 7 } }")) == Fields{{1, FieldId::Teleport}}
	);
	CHECK(
		fields_of(steps(there + "{ name = 'S', walk = { at = { 6, 5, 7 } }, otherwise = { teleport = { 5, 5, 7 } } }"))
		== Fields{{1, FieldId::OtherwiseTeleport}}
	);
	CHECK(fields_of(steps("{ name = 'S', walk = { at = { 6, 5, 7 } }, teleport = { 5, 5, 7 } }, " + there)) == Fields{{1, FieldId::At}});
}

TEST_CASE("mistake_in_the_numbers_has_no_field", "[quest]") {
	QuestFile quest = NewQuest("Q", 50000);
	quest.numbers.push_back({.line = 0, .name = "b", .number = 50000});
	const auto messages = CheckDraft(sourceOf(Server()), file("q.lua"), quest);
	REQUIRE(messages.size() == 1);
	CHECK(messages[0].at.kind == Kind::Numbers);
	CHECK_FALSE(messages[0].field);
}
