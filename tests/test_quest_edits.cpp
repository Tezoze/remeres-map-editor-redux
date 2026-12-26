#include "quest/quest_edits.h"

#include "support/quest_file_sample.h"

#include <catch2/catch_test_macros.hpp>

#include <map>
#include <string>
#include <string_view>
#include <vector>

using namespace rme::quest;

namespace {

	using Kind = QuestNode::Kind;

	QuestFile everything() {
		return WithoutLines(ReadQuestFile(samples::EVERYTHING).value());
	}

	std::vector<std::string> stepNames(const QuestFile& quest) {
		std::vector<std::string> names;
		for (const QuestStep& step : quest.steps) {
			names.push_back(step.name);
		}
		return names;
	}

	const QuestTalk& talkOf(const QuestFile& quest, uint32_t step) {
		return std::get<QuestTalk>(quest.steps.at(step).what);
	}

	/// Two steps with X, one with Y. X asks "errand" in the first and is answered in the second.
	QuestFile questions() {
		return ReadQuestFile(R"(return { name = "Q", steps = {
			{ name = "A", npc = "X", answers = { { words = "a", asks = "errand" }, { words = "b", asks = "errand 2" } } },
			{ name = "B", npc = "x", answers = { { words = "yes", after = "errand" }, { words = "yes", after = "errand 2" } } },
			{ name = "C", npc = "Y", answers = { { words = "yes", after = "errand" } } },
		} })")
			.value();
	}

} // namespace

TEST_CASE("adds_moves_and_removes", "[quest]") {
	using Names = std::vector<std::string>;
	QuestFile quest = everything();
	CHECK(CountBeside(quest, {.kind = Kind::Step}) == 6);
	quest.steps[1].comments = {"-- moves along"};
	quest = Moved(quest, {.kind = Kind::Step, .index = 1}, 2);
	CHECK(stepNames(quest) == Names{"Talk", "Chest", "Door", "Tree", "Barrier", "Script"});
	CHECK(quest.steps[3].comments == Names{"-- moves along"});
	quest = Moved(quest, {.kind = Kind::Step, .index = 3}, -100);
	CHECK(stepNames(quest).front() == "Tree");
	CHECK(PlaceAfterMove(quest, {.kind = Kind::Step, .index = 3}, 100) == QuestNode{.kind = Kind::Step, .index = 5});
	quest = Without(quest, {.kind = Kind::Step, .index = 0});
	CHECK(quest.steps.size() == 5);

	const std::vector<StepKind> kinds{StepKind::Talk, StepKind::Use, StepKind::Chest, StepKind::Door, StepKind::Walk, StepKind::Script};
	for (const StepKind kind : kinds) {
		quest = WithStep(quest, 1, kind);
	}
	CHECK(quest.steps.size() == 11);
	CHECK(std::holds_alternative<ScriptStep>(quest.steps[1].what));
	CHECK(std::get<PlaceStep>(quest.steps[2].what).kind == PlaceStep::Kind::Walk);
	CHECK(std::get<PlaceStep>(quest.steps[3].what).kind == PlaceStep::Kind::Door);
	CHECK(std::get<PlaceStep>(quest.steps[4].what).kind == PlaceStep::Kind::Chest);
	CHECK(std::get<PlaceStep>(quest.steps[5].what).kind == PlaceStep::Kind::Use);
	CHECK(talkOf(quest, 6).answers.size() == 1);
	CHECK(WithStep(quest, 99, StepKind::Walk).steps.size() == 12);

	quest = WithAnswer(quest, 0, 1);
	CHECK(talkOf(quest, 0).answers.size() == 3);
	CHECK(talkOf(quest, 0).answers[1].words.empty());
	quest = Moved(quest, {.kind = Kind::Answer, .index = 0, .answer = 1}, -1);
	CHECK(talkOf(quest, 0).answers[0].words.empty());
	quest = Without(quest, {.kind = Kind::Answer, .index = 0, .answer = 0});
	CHECK(talkOf(quest, 0).answers.size() == 2);

	quest = WithMission(quest, 0);
	REQUIRE(quest.log->missions.size() == 2);
	CHECK(quest.log->missions[0].number == 50001);
	quest = Moved(quest, {.kind = Kind::Mission, .index = 0}, 1);
	CHECK(quest.log->missions[0].name == "The key");
	quest = Without(quest, {.kind = Kind::Mission, .index = 1});
	CHECK(quest.log->missions.size() == 1);
	quest = Without(quest, {.kind = Kind::Log});
	CHECK_FALSE(quest.log);
	quest = WithLog(quest);
	CHECK_FALSE(quest.log->starts);
	CHECK(quest.log->missions.size() == 1);
	CHECK(WithLog(quest) == quest);

	const QuestFile before = quest;
	CHECK(Without(quest, {.kind = Kind::Quest}) == before);
	CHECK(Moved(quest, {.kind = Kind::Numbers}, 1) == before);
	CHECK(Without(quest, {.kind = Kind::Step, .index = 99}) == before);
}

TEST_CASE("changed_number_follows_everywhere", "[quest]") {
	QuestFile quest = everything();
	quest = WithNumberChanged(quest, 50001, 60001).value();
	quest = WithNumberChanged(quest, 50002, 60002).value();
	quest = WithNumberChanged(quest, 50003, 60003).value();
	quest = WithNumberChanged(quest, 7, 8).value();
	const std::string text = WriteQuestFile(quest).text;
	std::string wanted = WriteQuestFile(everything()).text;
	for (const auto& [from, to] : std::vector<std::pair<std::string_view, std::string_view>>{
			 {"50001", "60001"},
			 {"50002", "60002"},
			 {"50003", "60003"},
			 {"other = 7", "other = 8"},
		 }) {
		wanted.replace(wanted.find(from), from.size(), to);
	}
	// The names are everywhere as before, so every use has followed.
	CHECK(text == wanted);
}

TEST_CASE("number_must_be_free", "[quest]") {
	const QuestFile quest = everything();
	CHECK(WithNumber(quest, "key", 5, true).error() == "There is a number \"key\" already.");
	CHECK(WithNumber(quest, "other", 5, true).error() == "There is a number \"other\" already.");
	CHECK(WithNumber(quest, "new", 7, true).error() == "7 is already the number \"other\".");
	CHECK(WithNumber(quest, "new", 0, true).error() == "0 is no quest number.");
	CHECK(WithNumber(quest, " ", 5, true).error() == "A number needs a name.");
	CHECK_FALSE(WithNumberNamed(quest, 50001, "chest"));
	CHECK_FALSE(WithNumberNamed(quest, 50001, ""));
	CHECK_FALSE(WithNumberChanged(quest, 50001, 7));
	CHECK_FALSE(WithNumberChanged(quest, 50001, 0));

	CHECK(WithNumber(quest, "new", 5, true)->numbers.back().name == "new");
	CHECK(WithNumber(quest, "new", 5, false)->uses.back().number == 5);
	CHECK(WithNumberNamed(quest, 50001, "ring")->numbers.front().name == "ring");
	CHECK(WithNumberNamed(quest, 50001, "key") == quest);
	CHECK(WithNumberChanged(quest, 50001, 50001) == quest);
}

TEST_CASE("used_number_stays", "[quest]") {
	QuestFile quest = everything();
	CHECK(WithoutNumber(quest, 50002).error() == "\"chest\" is still used in the step \"Talk\".");
	// Only "adds" has it.
	CHECK(WithoutNumber(quest, 50003).error() == "\"count\" is still used in the step \"Talk\".");
	CHECK(WriteQuestFile(WithNumberNamed(quest, 50003, "sum").value()).text.contains("adds = { sum = 1 }"));
	std::erase_if(quest.steps, [](const QuestStep& step) { return !std::holds_alternative<PlaceStep>(step.what); });
	CHECK(WithoutNumber(quest, 50003).error() == "\"count\" is still used in the step \"Tree\".");
	quest.steps.clear();
	CHECK(WithoutNumber(quest, 50001).error() == "\"key\" is still used in the quest log.");
	CHECK(WithoutNumber(quest, 50002)->numbers.size() == 2);
	CHECK(WithoutNumber(quest, 7)->uses.empty());
}

TEST_CASE("number_in_a_text_of_the_log", "[quest]") {
	QuestFile quest = WithNumber(everything(), "counts", 50004, true).value();
	quest = WithMission(quest, 1);
	quest.log->missions[1].name = "{count}";
	quest.log->missions[1].texts = {{1, "count {count} {counts} {other}"}, {2, "{count}{count}"}};
	const QuestFile renamed = WithNumberNamed(quest, 50003, "sum").value();
	CHECK(renamed.log->missions[0] == quest.log->missions[0]);
	CHECK(renamed.log->missions[1].name == "{count}");
	CHECK(renamed.log->missions[1].texts == std::map<int64_t, std::string>{{1, "count {sum} {counts} {other}"}, {2, "{sum}{sum}"}});
	CHECK(WithoutLines(ReadQuestFile(WriteQuestFile(renamed).text).value()) == renamed);
	CHECK(WithNumberNamed(renamed, 50003, "count") == quest);

	CHECK(WithNumberNamed(quest, 50003, "a}b").error() == "A name in a text of the log cannot have a \"}\".");
	CHECK(WithNumberNamed(quest, 50002, "a}b"));
	CHECK(WithNumberChanged(quest, 50003, 60003)->log->missions[1].texts == quest.log->missions[1].texts);

	// Only a text has it.
	std::erase_if(quest.steps, [](const QuestStep&) { return true; });
	CHECK(WithoutNumber(quest, 7).error() == "\"other\" is still used in the quest log.");
	CHECK(WithoutNumber(quest, 50002));
}

TEST_CASE("number_changes_its_owner", "[quest]") {
	const QuestFile quest = everything();
	const QuestFile owned = WithNumberOwned(quest, 7, true);
	CHECK(owned.uses.empty());
	CHECK(owned.numbers.back().name == "other");
	CHECK(owned.steps == quest.steps);
	CHECK(WithNumberOwned(owned, 7, false) == quest);
	CHECK(WithNumberOwned(quest, 7, false) == quest);
}

TEST_CASE("question_is_renamed_with_its_answers", "[quest]") {
	QuestFile quest = WithQuestionNamed(questions(), 0, 0, "job");
	CHECK(talkOf(quest, 0).answers[0].asks_question == "job");
	CHECK(talkOf(quest, 1).answers[0].after == "job");
	CHECK(talkOf(quest, 1).answers[1].after == "errand 2");
	CHECK(talkOf(quest, 2).answers[0].after == "errand");

	QuestFile twice = WithAnswer(questions(), 0, 2);
	twice = WithQuestionNamed(twice, 0, 2, "errand");
	twice = WithQuestionNamed(twice, 0, 0, "job");
	CHECK(talkOf(twice, 1).answers[0].after == "errand");
}

TEST_CASE("question_takes_a_name_that_is_there", "[quest]") {
	const QuestFile quest = WithQuestionNamed(questions(), 0, 1, "errand");
	CHECK(talkOf(quest, 0).answers[1].asks_question == "errand");
	CHECK(talkOf(quest, 1).answers[0].after == "errand");
	CHECK(talkOf(quest, 1).answers[1].after == "errand");
}

TEST_CASE("question_without_a_name", "[quest]") {
	const QuestFile quest = WithQuestionNamed(questions(), 0, 0, "");
	CHECK_FALSE(talkOf(quest, 0).answers[0].asks_question);
	CHECK(talkOf(quest, 1).answers[0].after == "errand");
}

TEST_CASE("nearest_part_of_one_that_is_gone", "[quest]") {
	using Kind = QuestNode::Kind;
	const QuestFile quest = everything();
	const auto steps = static_cast<uint32_t>(quest.steps.size());
	CHECK(NearestNode(quest, {.kind = Kind::Step, .index = steps}) == QuestNode{.kind = Kind::Step, .index = steps - 1});
	CHECK(NearestNode(quest, {.kind = Kind::Numbers}) == QuestNode{.kind = Kind::Numbers});
	CHECK(NearestNode(quest, {.kind = Kind::Log}) == QuestNode{.kind = Kind::Log});
	CHECK(NearestNode(QuestFile(), {.kind = Kind::Answer, .index = 3, .answer = 1}) == QuestNode());
	CHECK(NearestNode(QuestFile(), {.kind = Kind::Mission}) == QuestNode());
	CHECK(NearestNode(QuestFile(), {.kind = Kind::Log}) == QuestNode());

	QuestFile talk = WithStep(QuestFile(), 0, StepKind::Talk);
	CHECK(NearestNode(talk, {.kind = Kind::Answer, .answer = 4}) == QuestNode{.kind = Kind::Answer});
	talk = Without(talk, {.kind = Kind::Answer});
	CHECK(NearestNode(talk, {.kind = Kind::Answer}) == QuestNode{.kind = Kind::Step});
	talk = WithLog(talk);
	talk = Without(talk, {.kind = Kind::Mission});
	CHECK(NearestNode(talk, {.kind = Kind::Mission}) == QuestNode{.kind = Kind::Log});
}

TEST_CASE("new_number_gets_a_name", "[quest]") {
	QuestFile quest;
	CHECK(UnusedNumberName(quest) == "state");
	quest = WithNumber(quest, "state", 50000, true).value();
	quest = WithNumber(quest, "state 2", 7, false).value();
	CHECK(UnusedNumberName(quest) == "state 3");
}
