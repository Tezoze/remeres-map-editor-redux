//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/quest_values.h"

#include "quest/npc_answer.h"

#include <algorithm>
#include <ranges>
#include <utility>
#include <variant>

namespace rme::quest {

	namespace {

		std::vector<uint32_t> allSteps(const QuestBook& book) {
			return std::ranges::to<std::vector>(std::views::iota(uint32_t{0}, static_cast<uint32_t>(book.steps.size())));
		}

		/// Whether the answer sets the number to a value that can be read, such as one more than it is.
		bool computesReadably(const QuestBook& book, const AnswerRef& answer, uint32_t number) {
			const auto& [npc, rule] = answer.at.front();
			return std::ranges::none_of(EffectiveActions(book.npcs.npcs[npc], rule), [&](const NpcAction* action) {
				return action->kind == NpcAction::Kind::SetQuestValue && action->target.kind == Expr::Kind::Literal
					&& static_cast<uint32_t>(action->target.first) == number && !IsReadable(*action);
			});
		}

	} // namespace

	QuestValues::QuestValues(const QuestBook& book) : QuestValues(book, allSteps(book)) {}

	QuestValues::QuestValues(const QuestBook& book, std::span<const uint32_t> steps) {
		for (const std::vector<UnreadSet>* sets : {&book.npcs.unread_sets, &book.scripts.unread_sets}) {
			for (const UnreadSet& set : *sets) {
				Values& values = numbers_[set.number];
				if (set.value) {
					values.known.insert(*set.value);
				} else {
					values.unread = true;
				}
			}
		}
		for (const uint32_t step : steps) {
			add(book, step);
		}
	}

	void QuestValues::add(const QuestBook& book, uint32_t step) {
		const Step& one = book.steps[step];
		for (const auto& [number, value] : one.sets) {
			Values& values = numbers_[number];
			if (value) {
				values.known.insert(*value);
			} else if (std::ranges::contains(one.adds, number, &QuestNumberValue::first)) {
				values.every = true;
			} else if (const auto* answer = std::get_if<AnswerRef>(&one.from); answer && computesReadably(book, *answer, number)) {
				values.every = true;
			} else {
				values.unread = true;
			}
		}
	}

	Possible QuestValues::canHold(const NumberTest& test, int64_t not_set) const {
		const auto holds = [&](int64_t value) { return Holds(value, test.compare, test.value); };
		if (holds(not_set)) {
			return Possible::Yes;
		}
		const auto values = numbers_.find(test.number);
		if (values == numbers_.end()) {
			return Possible::No;
		}
		if (values->second.every || std::ranges::any_of(values->second.known, holds)) {
			return Possible::Yes;
		}
		return values->second.unread ? Possible::CannotTell : Possible::No;
	}

	bool QuestValues::isSet(uint32_t number) const {
		return numbers_.contains(number);
	}

	std::set<int64_t> QuestValues::known(uint32_t number) const {
		const auto values = numbers_.find(number);
		return values == numbers_.end() ? std::set<int64_t>() : values->second.known;
	}

	std::vector<Need> NeedsOf(const Step& step) {
		const bool by_script = std::holds_alternative<BranchRef>(step.from) || std::holds_alternative<ChestRef>(step.from);
		const int64_t not_set = by_script ? NOT_SET_FOR_SCRIPTS : NOT_SET_FOR_NPCS;
		std::vector<Need> needs;
		for (const std::vector<NumberTest>* tests : {&step.needs, &step.needs_before}) {
			for (const NumberTest& test : *tests) {
				needs.push_back({.test = test, .not_set = not_set, .door = false});
			}
		}
		if (step.door) {
			for (const NumberTest& test : step.door->needs) {
				needs.push_back({.test = test, .not_set = NOT_SET_FOR_NPCS, .door = true});
			}
		}
		return needs;
	}

	std::set<uint32_t> StepsOutOfReach(const QuestBook& book, const Quest& quest) {
		std::set<uint32_t> open(quest.steps.begin(), quest.steps.end());
		std::set<uint32_t> set_here;
		for (const uint32_t step : quest.steps) {
			set_here.insert_range(book.steps[step].sets | std::views::transform(&NumberAssignment::first));
		}
		QuestValues values(
			book,
			allSteps(book) | std::views::filter([&](uint32_t step) { return !open.contains(step); }) | std::ranges::to<std::vector>()
		);
		const auto isPossible = [&](uint32_t step) {
			return std::ranges::all_of(NeedsOf(book.steps[step]), [&](const Need& need) {
				// A number from outside can be given first.
				return !set_here.contains(need.test.number) || values.canHold(need.test, need.not_set) != Possible::No;
			});
		};
		for (bool again = true; again;) {
			again = false;
			for (auto step = open.begin(); step != open.end();) {
				if (isPossible(*step)) {
					values.add(book, *step);
					step = open.erase(step);
					again = true;
				} else {
					++step;
				}
			}
		}
		return open;
	}

} // namespace rme::quest
