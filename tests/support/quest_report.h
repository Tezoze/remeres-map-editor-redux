#ifndef RME_TESTS_SUPPORT_QUEST_REPORT_H_
#define RME_TESTS_SUPPORT_QUEST_REPORT_H_

#include "quest/npc_answer.h"
#include "quest/quest_checks.h"
#include "quest/quest_flow.h"
#include "quest/quest_walk.h"
#include "quest/quest_words.h"
#include "quest/script_log_words.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

// Quests as text, to look at them before there is a window.
namespace rme::quest::samples {

	class QuestReporter {
	public:
		QuestReporter(const QuestBook& book, ItemName item_name) : book_(book), item_name_(std::move(item_name)) {}

		/// One quest with every walk through it.
		[[nodiscard]] std::string quest(const Quest& quest, const QuestWalks& walks) const {
			std::string text
				= std::format("\n{0}\n{1}\n{0}\nSteps: {2}\n\nRows\n", std::string(100, '='), QuestTitle(quest), quest.steps.size());
			for (const QuestRow& row : quest.rows) {
				text += std::format("  {:>5}  {} steps: {}\n", RowTitle(row), row.steps.size(), namesOf(row));
			}
			text += flow(quest, walks);
			for (size_t i = 0; i < walks.walks.size(); ++i) {
				text += walk(quest, walks.walks[i], i, walks.walks.size());
			}
			text += walks.also_possible.empty() ? "" : "\nSteps that are also possible\n";
			for (const auto& [step, move] : walks.also_possible) {
				text += std::format("  {}  {}  {}\n", title(step), detailsOf(quest, walks, step), place(step));
			}
			text += walks.complete ? "\nSteps no walk reaches\n" : "\nSteps not reached before the search stopped\n";
			for (const uint32_t step : walks.not_reached) {
				text += std::format("  {}  {}  {}\n", title(step), detailsOf(quest, walks, step), place(step));
			}
			text += walks.not_reached.empty() ? "  none\n" : "";
			text += "\nSteps that cannot be read in full (see script)\n";
			size_t uncertain = 0;
			for (const uint32_t step : quest.steps) {
				if (!book_.steps[step].isCertain()) {
					++uncertain;
					text += std::format("  {}  {}\n", title(step), place(step));
				}
			}
			return text + (uncertain == 0 ? "  none\n" : "");
		}

		/// The mistakes and what stands beside them.
		[[nodiscard]] std::string findings(const std::vector<Finding>& findings) const {
			std::string text = "\nFindings\n";
			for (const Finding& finding : findings) {
				text += std::format(
					"  {}{}\n",
					FindingText(finding, item_name_),
					finding.quest ? std::format("  (quest of {})", *finding.quest) : ""
				);
				for (const Finding::Place& place : finding.places) {
					text += "    " + place.what;
					text += place.source ? std::format("  {}:{}", place.source->name, place.source->line) : "";
					text += place.at ? std::format("  {}, {}, {}", place.at->x, place.at->y, place.at->z) : "";
					text += "\n";
				}
			}
			return text;
		}

		/// What could not be read, as the window lists it.
		[[nodiscard]] std::string gaps() const {
			std::string text = "\nCannot be read\n";
			for (const ReadingGap& gap : ReadingGaps(book_)) {
				text += std::format("  {}:{}: {}\n", gap.source.name, gap.source.line, gap.text);
			}
			return text;
		}

		/// Empty when no script makes one.
		[[nodiscard]] std::string scriptLogs() const {
			const size_t count = book_.script_logs.logs.size();
			std::string text = count == 0 ? "" : "\nQuest logs of scripts\n";
			for (size_t log = 0; log < count; ++log) {
				const StepText one = DescribeScriptLog(book_, log);
				text += std::format("  {} ({}:{})\n", one.title, one.source.name, one.source.line);
				for (const std::string& line : one.lines) {
					text += std::format("    {}\n", line);
				}
			}
			return text;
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

		[[nodiscard]] std::string place(uint32_t index) const {
			const StepSource source = SourceOf(book_, index);
			return std::format("{}:{}", source.name, source.line);
		}

		[[nodiscard]] std::string title(uint32_t index) const {
			return StepTitle(book_, index, item_name_);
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

		[[nodiscard]] std::string detailsOf(const Quest& quest, const QuestWalks& walks, uint32_t step) const {
			std::string text;
			for (const std::string& line : DescribeStep(book_, quest, walks, step, item_name_).lines) {
				text += (text.empty() ? "" : "; ") + line;
			}
			return text;
		}

		[[nodiscard]] std::string walk(const Quest& quest, const Walk& walk, size_t index, size_t count) const {
			const std::string given = GivenText(book_, walk.given, item_name_);
			std::string text
				= std::format("\nWalk {} of {}, {} moves{}{}\n", index + 1, count, walk.moves.size(), given.empty() ? "" : ", ", given);
			if (index > 0 && walk.same_as_first > 0) {
				text += std::format("  (the first {} moves are those of walk 1)\n", walk.same_as_first);
			}
			for (size_t i = index > 0 ? walk.same_as_first : 0; i < walk.moves.size();) {
				const WalkedMove& move = walk.moves[i];
				std::vector<const WalkedMove*> same;
				for (size_t next = i; next < walk.moves.size() && walk.moves[next].step == move.step; ++next) {
					same.push_back(&walk.moves[next]);
				}
				const std::string said = SaidText(move);
				text += std::format(
					"{:>5}. [{}] {}{}{}\n         {}{}{}\n",
					i + 1,
					rowOf(quest, move.step),
					title(move.step),
					same.size() > 1 ? std::format(" x{}", same.size()) : "",
					said.empty() ? "" : "  " + said,
					EffectText(same, item_name_),
					move.certain ? "  " : "  (see script)  ",
					place(move.step)
				);
				i += same.size();
			}
			return text;
		}

		/// The boxes of the window as text.
		[[nodiscard]] std::string flow(const Quest& quest, const QuestWalks& walks) const {
			std::string text = "\nFlow\n";
			for (const FlowRow& row : BuildFlow(book_, quest, walks, item_name_)) {
				text += "  " + row.name + "\n";
				for (const FlowLane& lane : row.lanes) {
					text += lane.label.empty() ? "" : "    (" + lane.label + ")\n";
					for (const FlowBox& box : lane.boxes) {
						text += std::format(
							"    {} [{}{}{}] {} | {}\n",
							box.beside         ? "+"
								: lane.ordered ? ">"
											   : " ",
							box.title,
							box.times > 1 ? std::format(" x{}", box.times) : "",
							box.certain ? "" : ", see script",
							box.line,
							box.effect
						);
					}
				}
			}
			return text;
		}

		static std::string rowOf(const Quest& quest, uint32_t step) {
			for (const QuestRow& row : quest.rows) {
				if (std::ranges::contains(row.steps, step)) {
					return RowTitle(row);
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
			if (std::holds_alternative<FileRef>(step.from)) {
				++counts["place or script of a quest file"];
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
