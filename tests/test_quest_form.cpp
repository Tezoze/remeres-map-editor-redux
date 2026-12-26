#include "quest/quest_form.h"

#include "quest/quest_edits.h"
#include "support/quest_file_sample.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <set>
#include <string>
#include <vector>

using namespace rme::quest;

namespace {

	using Kind = QuestNode::Kind;
	using enum FieldId;

	QuestFile everything() {
		return WithoutLines(ReadQuestFile(samples::EVERYTHING).value());
	}

	std::vector<FormField> fieldsOf(const QuestFile& quest, const QuestNode& node) {
		std::vector<FormField> fields;
		for (const FormGroup& group : FormOf(quest, node)) {
			fields.append_range(group.fields);
		}
		return fields;
	}

	std::set<FieldId> idsOf(const QuestNode& node) {
		std::set<FieldId> ids;
		for (const FormField& field : fieldsOf(everything(), node)) {
			CHECK(ids.insert(field.id).second);
		}
		return ids;
	}

	std::vector<QuestNode> allNodes(const QuestFile& quest) {
		std::vector<QuestNode> nodes{{.kind = Kind::Quest}, {.kind = Kind::Log}, {.kind = Kind::Mission}};
		for (uint32_t i = 0; i < quest.steps.size(); ++i) {
			nodes.push_back({.kind = Kind::Step, .index = i});
		}
		nodes.push_back({.kind = Kind::Answer, .index = 0, .answer = 0});
		nodes.push_back({.kind = Kind::Answer, .index = 0, .answer = 1});
		return nodes;
	}

	/// Another value of the same type, and one that a file can have.
	FieldValue changed(const FormField& field) {
		if (field.id == After) {
			return Question{"new"};
		}
		if (std::holds_alternative<std::string>(field.value)) {
			return std::string("new");
		}
		if (std::holds_alternative<std::vector<std::string>>(field.value)) {
			return std::vector<std::string>{"one", "two", "three"};
		}
		if (std::holds_alternative<std::optional<int64_t>>(field.value)) {
			return std::optional<int64_t>(77);
		}
		if (const auto* yes = std::get_if<bool>(&field.value)) {
			return !*yes;
		}
		if (std::holds_alternative<std::optional<Position>>(field.value)) {
			return std::optional(Position(33, 44, 5));
		}
		if (std::holds_alternative<NumberName>(field.value)) {
			return NumberName{7};
		}
		if (std::holds_alternative<ItemId>(field.value)) {
			return ItemId{555};
		}
		if (std::holds_alternative<std::vector<ItemId>>(field.value)) {
			return std::vector<ItemId>{{555}, {556}};
		}
		if (std::holds_alternative<std::vector<QuestNeed>>(field.value)) {
			return std::vector<QuestNeed>{{.number = 7, .min = 2, .max = 9}};
		}
		if (std::holds_alternative<std::vector<QuestNumberValue>>(field.value)) {
			return std::vector<QuestNumberValue>{{50002, 6}};
		}
		if (std::holds_alternative<std::optional<QuestOutfit>>(field.value)) {
			return std::optional(QuestOutfit{.line = 0, .looks = {7, 8}, .addon = 2});
		}
		QuestItem item;
		item.id = 556;
		item.count = 3;
		if (std::holds_alternative<std::vector<QuestItem>>(field.value)) {
			return std::vector{item, item};
		}
		if (std::holds_alternative<std::vector<QuestDrop>>(field.value)) {
			return std::vector<QuestDrop>{{.item = item, .at = Position(1, 2, 3)}};
		}
		return std::map<int64_t, std::string>{{4, "four"}, {5, "five"}};
	}

} // namespace

TEST_CASE("each_kind_has_its_fields", "[quest]") {
	const std::set<FieldId> common{
		Needs,
		Level,
		Premium,
		Has,
		Wears,
		Takes,
		TakesMoney,
		Gives,
		GivesMoney,
		GivesExperience,
		GivesOutfit,
		Says,
		Effect,
		Sets,
		Adds
	};
	const auto with = [&](std::set<FieldId> more) {
		more.insert(common.begin(), common.end());
		return more;
	};
	CHECK(idsOf({.kind = Kind::Quest}) == std::set{Name});
	CHECK(idsOf({.kind = Kind::Numbers}).empty());
	CHECK(idsOf({.kind = Kind::Step, .index = 0}) == std::set{Name, Npc});
	CHECK(idsOf({.kind = Kind::Answer, .index = 0, .answer = 0}) == with({Words, After, Asks, Ends, Teleport}));
	CHECK(idsOf({.kind = Kind::Step, .index = 1}) == with({Name, At, Thing, Tool, Drops, Teleport, OtherwiseSays, OtherwiseTeleport}));
	CHECK(idsOf({.kind = Kind::Step, .index = 2}) == with({Name, At, Thing, Once, Drops, Teleport, OtherwiseSays, OtherwiseTeleport}));
	CHECK(idsOf({.kind = Kind::Step, .index = 3}) == with({Name, At, Thing, Drops, OtherwiseSays, OtherwiseTeleport}));
	CHECK(idsOf({.kind = Kind::Step, .index = 4}) == with({Name, At, Drops, Teleport, OtherwiseSays, OtherwiseTeleport}));
	CHECK(idsOf({.kind = Kind::Step, .index = 5}) == std::set{Name, Script, Needs, Sets});
	CHECK(idsOf({.kind = Kind::Log}) == std::set{Starts, OneCompletes});
	CHECK(idsOf({.kind = Kind::Mission}) == std::set{Name, Number, LogTexts});
}

TEST_CASE("every_field_can_be_set", "[quest]") {
	const QuestFile quest = everything();
	for (const QuestNode& node : allNodes(quest)) {
		const std::vector<FormField> before = fieldsOf(quest, node);
		for (size_t i = 0; i < before.size(); ++i) {
			INFO("kind " << static_cast<int>(node.kind) << ", step " << node.index << ", field " << before[i].label);
			const FieldValue value = changed(before[i]);
			const QuestFile edited = WithField(quest, node, before[i].id, value);
			const std::vector<FormField> after = fieldsOf(edited, node);
			REQUIRE(after.size() == before.size());
			CHECK(after[i].value == value);
			CHECK(after[i].value != before[i].value);
			// Setting it back gives the quest as it was, so no other field has changed.
			CHECK(WithField(edited, node, before[i].id, before[i].value) == quest);
			const auto read = ReadQuestFile(WriteQuestFile(edited).text);
			REQUIRE(read);
			CHECK(WithoutLines(*read) == edited);
		}
	}
}

TEST_CASE("log_can_do_without_a_start", "[quest]") {
	const QuestNode log{.kind = Kind::Log};
	const QuestFile bare = WithField(everything(), log, Starts, std::vector<QuestNumberValue>());
	CHECK_FALSE(bare.log->starts);
	CHECK(fieldsOf(bare, log)[0].value == FieldValue(std::vector<QuestNumberValue>()));
	CHECK(WithField(bare, log, Starts, std::vector<QuestNumberValue>{{50001, 1}}) == everything());
}

TEST_CASE("otherwise_goes_away_when_empty", "[quest]") {
	const QuestNode barrier{.kind = Kind::Step, .index = 4};
	QuestFile quest = WithField(everything(), barrier, OtherwiseSays, std::string());
	REQUIRE(std::get<PlaceStep>(quest.steps[4].what).otherwise);
	CHECK_FALSE(std::get<PlaceStep>(quest.steps[4].what).otherwise->says);
	quest = WithField(quest, barrier, OtherwiseTeleport, std::optional<Position>());
	CHECK_FALSE(std::get<PlaceStep>(quest.steps[4].what).otherwise);
}

TEST_CASE("empty_place_and_item_are_nothing", "[quest]") {
	const QuestFile quest = WithStep(everything(), 0, StepKind::Use);
	for (const FormField& field : fieldsOf(quest, {.kind = Kind::Step, .index = 0})) {
		if (field.id == At) {
			CHECK(field.value == FieldValue(std::optional<Position>()));
		} else if (field.id == Thing || field.id == Tool) {
			CHECK(field.value == FieldValue(ItemId()));
		}
	}
}

TEST_CASE("naming_a_question_names_it_in_its_answers", "[quest]") {
	QuestFile quest = everything();
	const QuestNode first{.kind = Kind::Answer, .index = 0, .answer = 0};
	quest = WithField(quest, {.kind = Kind::Answer, .index = 0, .answer = 1}, After, Question{"key found"});
	quest = WithField(quest, first, Asks, std::string("found it"));
	CHECK(std::get<QuestTalk>(quest.steps[0].what).answers[1].after == "found it");
	CHECK(QuestionsOf(quest, 0) == std::vector<std::string>{"found it"});
	CHECK(QuestionsOf(quest, 1).empty());
	CHECK(IsTakenWhenFinished(Asks));
	CHECK_FALSE(IsTakenWhenFinished(Says));
}

TEST_CASE("titles_of_the_tree", "[quest]") {
	QuestFile quest = everything();
	CHECK(NodeTitle(quest, {.kind = Kind::Quest}, {}) == "The lost key");
	CHECK(NodeTitle(quest, {.kind = Kind::Numbers}, {}) == "Quest numbers");
	CHECK(NodeTitle(quest, {.kind = Kind::Step, .index = 1}, {}) == "Tree");
	CHECK(NodeTitle(quest, {.kind = Kind::Answer, .index = 0, .answer = 0}, {}) == "parrot, chest (after \"before\")");
	CHECK(NodeTitle(quest, {.kind = Kind::Answer, .index = 0, .answer = 1}, {}) == "yes");
	CHECK(NodeTitle(quest, {.kind = Kind::Log}, {}) == "Quest log");
	CHECK(NodeTitle(quest, {.kind = Kind::Mission}, {}) == "The key");
	quest = WithAnswer(quest, 0, 0);
	CHECK(NodeTitle(quest, {.kind = Kind::Answer}, {}) == "(no words)");

	// The second one becomes a twin of the first, and then asks for something else.
	const QuestNode first{.kind = Kind::Answer, .index = 0, .answer = 0};
	const QuestNode second{.kind = Kind::Answer, .index = 0, .answer = 1};
	quest = WithAnswer(WithAnswer(quest, 0, 0), 0, 0);
	for (const QuestNode& node : {first, second}) {
		quest = WithField(quest, node, Words, std::vector<std::string>{"yes$"});
		quest = WithField(quest, node, After, Question{"a cookie"});
	}
	CHECK(NodeTitle(quest, first, {}) == NodeTitle(quest, second, {}));
	quest = WithField(quest, first, Level, std::optional<int64_t>(20));
	CHECK(NodeTitle(quest, first, {}) == "yes [level 20] (after \"a cookie\")");
	CHECK(NodeTitle(quest, second, {}) == "yes [otherwise] (after \"a cookie\")");
}

TEST_CASE("details_of_an_item", "[quest]") {
	QuestItem item;
	CHECK(DetailsOf(item).empty());
	item.key = 3001;
	item.inside.emplace_back();
	CHECK(DetailsOf(item) == "key 3001, 1 inside");
	item = {};
	item.fluid = "water";
	item.text = "Hello";
	item.charges = 5;
	CHECK(DetailsOf(item) == "5 charges, water, a text");
}

TEST_CASE("next_number_is_not_there_yet", "[quest]") {
	const std::vector<QuestNumber> numbers{{.name = "a", .number = 5}, {.name = "b", .number = 6}};
	CHECK(FirstUnused(numbers, std::vector<QuestNeed>()) == 5);
	CHECK(FirstUnused(numbers, std::vector<QuestNeed>{{.number = 5}}) == 6);
	CHECK(FirstUnused(numbers, std::vector<QuestNumberValue>{{6, 1}}, {}) == 5);
	CHECK_FALSE(FirstUnused(numbers, std::vector<QuestNumberValue>{{6, 1}, {5, 1}}, {}));
	CHECK(FirstUnused(numbers, std::vector<QuestNumberValue>(), std::vector<uint32_t>{5}) == 6);
	CHECK_FALSE(FirstUnused(numbers, std::vector<QuestNumberValue>{{6, 1}}, std::vector<uint32_t>{5}));
	CHECK_FALSE(FirstUnused({}, std::vector<QuestNeed>()));
}

TEST_CASE("number_is_set_or_counted", "[quest]") {
	using Numbers = std::vector<uint32_t>;
	const QuestFile quest = everything();
	const QuestNode answer{.kind = Kind::Answer, .index = 0, .answer = 0};
	const QuestNode chest{.kind = Kind::Step, .index = 2};
	CHECK(NumbersTaken(quest, answer, Sets) == Numbers{50003});
	CHECK(NumbersTaken(quest, answer, Adds) == Numbers{50001, 50002});
	CHECK(NumbersTaken(quest, answer, Needs).empty());
	// The chest sets its own number.
	CHECK(NumbersTaken(quest, chest, Adds) == Numbers{50002});
	CHECK(NumbersTaken(quest, {.kind = Kind::Log}, Starts).empty());
}
