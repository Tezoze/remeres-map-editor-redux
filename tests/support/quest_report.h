#ifndef RME_TESTS_SUPPORT_QUEST_REPORT_H_
#define RME_TESTS_SUPPORT_QUEST_REPORT_H_

#include "quest/npc_answer.h"
#include "quest/quest_walk.h"

#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

// Quests as text, to look at them before there is a window.
namespace rme::quest::samples {

	using ItemName = std::function<std::string(uint32_t item)>;

	class QuestReporter {
	public:
		QuestReporter(const QuestBook& book, ItemName item_name) : book_(book), item_name_(std::move(item_name)) {}

		/// One quest with every walk through it.
		[[nodiscard]] std::string quest(const Quest& quest, const QuestWalks& walks) const {
			std::string text = std::format(
				"\n{0}\nQuest with number {1}\n{0}\nNumbers: {2}\nSteps: {3}\n\nRows\n",
				std::string(100, '='),
				quest.numbers.front(),
				join(quest.numbers),
				quest.steps.size()
			);
			for (const QuestRow& row : quest.rows) {
				text += std::format("  {:>5}  {} steps: {}\n", join(row.numbers), row.steps.size(), namesOf(row));
			}
			for (size_t i = 0; i < walks.walks.size(); ++i) {
				text += walk(quest, walks.walks[i], i, walks.walks.size());
			}
			text += walks.complete ? "\nSteps no walk reaches\n" : "\nSteps not reached before the search stopped\n";
			for (const uint32_t step : walks.not_reached) {
				text += std::format("  {}  needs {}  {}\n", title(step), needsOf(book_.steps[step]), place(step));
			}
			text += walks.not_reached.empty() ? "  none\n" : "";
			text += "\nSteps that cannot be read in full (see script)\n";
			size_t uncertain = 0;
			for (const uint32_t step : quest.steps) {
				if (!book_.steps[step].certain) {
					++uncertain;
					text += std::format("  {}  {}\n", title(step), place(step));
				}
			}
			return text + (uncertain == 0 ? "  none\n" : "");
		}

		/// How often each kind of step stands in all quests.
		[[nodiscard]] std::string kinds() const {
			std::map<std::string, size_t> counts;
			for (const Quest& quest : book_.quests) {
				for (const uint32_t step : quest.steps) {
					count(book_.steps[step], counts);
				}
				counts["door: asks for a number of the quest"] += quest.doors.size();
			}
			std::string text
				= std::format("\n{0}\nWhat the steps of all {1} quests are made of\n{0}\n", std::string(100, '='), book_.quests.size());
			for (const auto& [kind, times] : counts) {
				text += std::format("  {:>6}  {}\n", times, kind);
			}
			return text;
		}

	private:
		const QuestBook& book_;
		ItemName item_name_;

		static std::string join(std::span<const uint32_t> numbers) {
			std::string text;
			for (size_t i = 0; i < numbers.size(); ++i) {
				size_t end = i;
				while (end + 1 < numbers.size() && numbers[end + 1] == numbers[end] + 1) {
					++end;
				}
				text += text.empty() ? "" : ", ";
				text += end > i + 1 ? std::format("{} to {}", numbers[i], numbers[end]) : std::format("{}", numbers[i]);
				i = end > i + 1 ? end : i;
			}
			return text;
		}

		[[nodiscard]] SourceRef sourceOf(uint32_t index) const {
			const Step& step = book_.steps[index];
			if (const auto* answer = std::get_if<AnswerRef>(&step.from)) {
				return book_.npcs.npcs[answer->at.front().first].rules[answer->at.front().second].where;
			}
			const auto* branch = std::get_if<BranchRef>(&step.from);
			return branch ? book_.scripts.branches[branch->branch].where : book_.scripts.chests[std::get<ChestRef>(step.from).chest].where;
		}

		[[nodiscard]] std::string place(uint32_t index) const {
			const SourceRef where = sourceOf(index);
			const bool npc = std::holds_alternative<AnswerRef>(book_.steps[index].from);
			return std::format("{}:{}", (npc ? book_.npcs.files : book_.scripts.files)[where.file].relative, where.place.line);
		}

		[[nodiscard]] std::string title(uint32_t index) const {
			const Step& step = book_.steps[index];
			if (!step.who.empty()) {
				std::string names;
				for (const std::string& name : step.who) {
					names += (names.empty() ? "" : " or ") + name;
				}
				return names;
			}
			if (std::holds_alternative<ChestRef>(step.from)) {
				return "Chest";
			}
			const ScriptBranch& branch = book_.scripts.branches[std::get<BranchRef>(step.from).branch];
			std::string text = "Script";
			if (!branch.triggers.empty()) {
				const ScriptTrigger& trigger = branch.triggers.front();
				if (trigger.kind == ScriptTrigger::Kind::ItemId) {
					text = (trigger.step_on ? "Step on " : "Use ") + item_name_(trigger.id);
				} else {
					text = trigger.step_on ? "Step on a tile" : "Use something";
				}
			}
			for (size_t i = 0; i < branch.targets.size(); ++i) {
				text += (i == 0 ? " on " : " or ") + item_name_(branch.targets[i]);
			}
			return text;
		}

		[[nodiscard]] std::string namesOf(const QuestRow& row) const {
			std::vector<std::pair<std::string, size_t>> names;
			for (const uint32_t step : row.steps) {
				const std::string name = title(step);
				if (names.empty() || names.back().first != name) {
					names.emplace_back(name, 0);
				}
				++names.back().second;
			}
			std::string text;
			for (const auto& [name, times] : names) {
				text += (text.empty() ? "" : ", ") + name + (times > 1 ? std::format(" x{}", times) : "");
			}
			return text;
		}

		[[nodiscard]] static std::string_view sign(Compare compare) {
			switch (compare) {
				case Compare::Equal:
					return "=";
				case Compare::NotEqual:
					return "is not";
				case Compare::Less:
					return "<";
				case Compare::LessEqual:
					return "<=";
				case Compare::Greater:
					return ">";
				case Compare::GreaterEqual:
					return ">=";
			}
			return "";
		}

		[[nodiscard]] std::string needsOf(const Step& step) const {
			std::string text;
			for (const std::vector<NumberTest>* tests : {&step.needs, &step.needs_before}) {
				for (const NumberTest& test : *tests) {
					text += std::format("{}{} {} {}", text.empty() ? "" : ", ", test.number, sign(test.compare), test.value);
				}
			}
			for (const ChestItem& item : step.needs_items) {
				text += std::format("{}{} x{}", text.empty() ? "" : ", ", item_name_(item.item), item.count);
			}
			for (const uint32_t item : step.lacks_items) {
				text += std::format("{}only without {}", text.empty() ? "" : ", ", item_name_(item));
			}
			if (step.door) {
				const QuestPlaces::Door& door = book_.places.doors[*step.door];
				text += std::format("{}the door {} = {}", text.empty() ? "" : ", ", door.number, door.value);
			}
			return text.empty() ? "nothing" : text;
		}

		[[nodiscard]] std::string effectOf(const Move& move, const PlayState& before) const {
			std::string text;
			std::map<uint32_t, int64_t> changed;
			for (const NumberChange& change : move.numbers) {
				changed.try_emplace(change.number, change.before);
			}
			for (const auto& [number, old] : changed) {
				const auto known = before.numbers.find(number);
				text += std::format(
					"{}{}: {} -> {}",
					text.empty() ? "" : ", ",
					number,
					known == before.numbers.end() ? old : known->second,
					move.after.numbers.at(number)
				);
			}
			for (const ItemChange& change : move.items) {
				text += std::format("{}{} {}", text.empty() ? "" : ", ", change.count > 0 ? "gives" : "takes", item_name_(change.item));
				text += change.count > 1 || change.count < -1 ? std::format(" x{}", change.count > 0 ? change.count : -change.count) : "";
			}
			return text;
		}

		[[nodiscard]] std::string walk(const Quest& quest, const Walk& walk, size_t index, size_t count) const {
			std::string text = std::format("\nWalk {} of {}, {} moves", index + 1, count, walk.moves.size());
			std::string first;
			for (const auto& [number, value] : walk.given.numbers) {
				std::string from;
				for (const uint32_t step : value == 0 ? std::vector<uint32_t>() : StepsThatSet(book_, number, value)) {
					const std::string one = title(step);
					if (!from.contains(one)) {
						from += (from.empty() ? ", from " : " or ") + one;
					}
				}
				first += std::format("{}{} = {}{}", first.empty() ? "" : "; ", number, value, from);
			}
			const PlayerFacts& facts = walk.given.facts;
			static constexpr std::string_view VOCATIONS[] = {"no vocation", "knight", "paladin", "sorcerer", "druid"};
			if (facts != PlayerFacts()) {
				first += std::format(
					"{}{}{}{}",
					first.empty() ? "" : ", ",
					VOCATIONS[static_cast<size_t>(facts.vocation)],
					facts.male ? "" : ", female",
					facts.promoted ? "" : ", not promoted"
				);
			}
			text += first.empty() ? "\n" : std::format(", needs first: {}\n", first);
			if (index > 0 && walk.same_as_first > 0) {
				text += std::format("  (the first {} moves are those of walk 1)\n", walk.same_as_first);
			}
			for (size_t i = index > 0 ? walk.same_as_first : 0; i < walk.moves.size();) {
				size_t end = i + 1;
				while (end < walk.moves.size() && walk.moves[end].step == walk.moves[i].step) {
					++end;
				}
				Move move = walk.moves[i];
				move.after = walk.moves[end - 1].after;
				std::string say;
				for (const std::string& said : move.said) {
					say += (say.empty() ? "say: " : ", ") + said;
				}
				text += std::format(
					"{:>5}. [{}] {}{}{}\n         {}{}{}\n",
					i + 1,
					rowOf(quest, move.step),
					title(move.step),
					end > i + 1 ? std::format(" x{}", end - i) : "",
					say.empty() ? "" : "  " + say,
					effectOf(move, i == 0 ? PlayState() : walk.moves[i - 1].after),
					move.certain ? "  " : "  (see script)  ",
					place(move.step)
				);
				i = end;
			}
			return text;
		}

		static std::string rowOf(const Quest& quest, uint32_t step) {
			for (const QuestRow& row : quest.rows) {
				for (const uint32_t one : row.steps) {
					if (one == step) {
						return join(row.numbers);
					}
				}
			}
			return "";
		}

		static std::string conditionName(const Condition& condition) {
			static constexpr std::string_view NAMES[]
				= {"situation", "words", "select", "captured number", "property", "test of", "code", "unreadable"};
			std::string name(NAMES[static_cast<size_t>(condition.kind)]);
			if (condition.kind == Condition::Kind::Property) {
				return name + " " + condition.texts.front();
			}
			return condition.kind == Condition::Kind::Test ? name + " " + exprName(condition.left) : name;
		}

		static std::string exprName(const Expr& expr) {
			static constexpr std::string_view NAMES[]
				= {"a plain number",
				   "topic, price, amount, type or data",
				   "a text",
				   "a captured number",
				   "a quest number",
				   "an item count",
				   "money",
				   "level",
				   "magic level",
				   "health",
				   "burning",
				   "poison",
				   "a chance",
				   "a known spell",
				   "a spell level",
				   "a discount",
				   "a calculation",
				   "something unreadable"};
			return std::string(NAMES[static_cast<size_t>(expr.kind)]);
		}

		void count(const Step& step, std::map<std::string, size_t>& counts) const {
			if (const auto* answer = std::get_if<AnswerRef>(&step.from)) {
				const NpcScript& npc = book_.npcs.npcs[answer->at.front().first];
				++counts["answer of an NPC"];
				counts["answer of an NPC: shared by several"] += step.who.size() > 1 ? 1 : 0;
				for (const Condition& condition : npc.rules[answer->at.front().second].when) {
					++counts["answer asks: " + conditionName(condition)];
				}
				for (const NpcAction* action : EffectiveActions(npc, answer->at.front().second)) {
					++counts["answer does: " + action->name];
				}
				return;
			}
			if (std::holds_alternative<ChestRef>(step.from)) {
				++counts["chest"];
				counts["chest: behind a quest door"] += step.door ? 1 : 0;
				counts["chest: may be behind a quest door"] += step.maybe_doors.empty() ? 0 : 1;
				counts["chest: not on this map"] += step.places.empty() ? 1 : 0;
				return;
			}
			const ScriptBranch& branch = book_.scripts.branches[std::get<BranchRef>(step.from).branch];
			++counts["script"];
			counts["script: cannot be read in full"] += branch.certain ? 0 : 1;
			static constexpr std::string_view TRIGGERS[] = {"an item id", "an action id", "a unique id", "something else"};
			for (const ScriptTrigger& trigger : branch.triggers) {
				++counts[std::format(
					"script starts by: {} {}",
					trigger.step_on ? "stepping on" : "using",
					TRIGGERS[static_cast<size_t>(trigger.kind)]
				)];
			}
			counts["script asks: a place"] += branch.at ? 1 : 0;
			counts["script asks: the item it is used on"] += branch.targets.empty() ? 0 : 1;
			counts["script asks: a quest number"] += branch.needs.empty() ? 0 : 1;
			counts["script asks: an item"] += branch.needs_items.empty() ? 0 : 1;
			counts["script does: set a quest number"] += branch.sets.empty() ? 0 : 1;
			counts["script does: give an item"] += branch.gives.empty() ? 0 : 1;
			counts["script does: take an item"] += branch.takes.empty() ? 0 : 1;
		}
	};

} // namespace rme::quest::samples

#endif // RME_TESTS_SUPPORT_QUEST_REPORT_H_
