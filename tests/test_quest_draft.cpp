#include "quest/quest_draft.h"

#include <catch2/catch_test_macros.hpp>

#include <format>
#include <string>

using namespace rme::quest;

namespace {

	QuestFile named(const std::string& name) {
		QuestFile quest;
		quest.name = name;
		return quest;
	}

} // namespace

TEST_CASE("undo_goes_back_and_forth", "[quest]") {
	QuestDraft draft(named("a"), false);
	CHECK_FALSE(draft.undo());
	draft.change(named("b"));
	draft.change(named("c"));
	CHECK_FALSE(draft.canRedo());
	CHECK(draft.undo());
	CHECK(draft.quest().name == "b");
	CHECK(draft.undo());
	CHECK(draft.quest().name == "a");
	CHECK_FALSE(draft.canUndo());
	CHECK(draft.redo());
	CHECK(draft.redo());
	CHECK(draft.quest().name == "c");
	CHECK_FALSE(draft.redo());
}

TEST_CASE("typing_is_one_step", "[quest]") {
	QuestDraft draft(named(""), false);
	draft.change(named("a"), "name");
	draft.change(named("ab"), "name");
	draft.endTyping();
	draft.change(named("abc"), "name");
	draft.change(named("x"), "other");
	draft.undo();
	CHECK(draft.quest().name == "abc");
	draft.undo();
	CHECK(draft.quest().name == "ab");
	// Typing on after an undo is a step of its own, too.
	draft.change(named("abd"), "name");
	draft.undo();
	CHECK(draft.quest().name == "ab");
	draft.undo();
	CHECK(draft.quest().name.empty());
	CHECK_FALSE(draft.canUndo());
}

TEST_CASE("change_after_undo_forgets_what_was_undone", "[quest]") {
	QuestDraft draft(named("a"), false);
	draft.change(named("b"));
	draft.undo();
	draft.change(named("c"));
	CHECK_FALSE(draft.canRedo());
	draft.undo();
	CHECK(draft.quest().name == "a");
}

TEST_CASE("saved_state_is_found_again", "[quest]") {
	QuestDraft draft(named("a"), false);
	CHECK(draft.isSaved());
	draft.change(named("b"), "name");
	CHECK_FALSE(draft.isSaved());
	draft.undo();
	CHECK(draft.isSaved());
	draft.redo();
	draft.markSaved();
	CHECK(draft.isSaved());
	// What was saved is not typed over.
	draft.change(named("bc"), "name");
	CHECK_FALSE(draft.isSaved());
	draft.undo();
	CHECK(draft.isSaved());
	draft.undo();
	CHECK_FALSE(draft.isSaved());
	draft.change(named("c"));
	CHECK_FALSE(draft.isSaved());
	draft.undo();
	CHECK_FALSE(draft.isSaved());

	CHECK_FALSE(QuestDraft(named("new"), true).isSaved());
}

TEST_CASE("keeps_200_states", "[quest]") {
	QuestDraft draft(named("0"), false);
	for (int i = 1; i <= 250; ++i) {
		draft.change(named(std::format("{}", i)));
		if (i == 100) {
			draft.markSaved();
		}
	}
	int back = 0;
	while (draft.undo()) {
		++back;
		CHECK(draft.isSaved() == (draft.quest().name == "100"));
	}
	CHECK(back == 200);
	CHECK(draft.quest().name == "50");
}

TEST_CASE("no_change_is_no_step", "[quest]") {
	QuestDraft draft(named("a"), false);
	draft.change(named("a"));
	CHECK_FALSE(draft.canUndo());
	CHECK(draft.isSaved());
}
