//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/quest_words.h"

#include "quest/played_log.h"
#include "quest/quest_file_steps.h"
#include "quest/quest_file_words.h"
#include "quest/quest_values.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdlib>
#include <format>
#include <map>
#include <set>
#include <string_view>
#include <tuple>
#include <utility>
#include <variant>

namespace rme::quest {

	namespace {

		// As bytes, because not every compiler reads this file as UTF-8.
		constexpr std::string_view ARROW = "\xE2\x86\x92";
		constexpr std::string_view TIMES = "\xC3\x97";
		constexpr std::string_view DOOR_ASKS_MORE = "the door in front of it asks for more, see the quest file";

		/// "227, 230 to 251"
		std::string numberList(std::span<const uint32_t> numbers) {
			std::string text;
			for (size_t i = 0; i < numbers.size(); ++i) {
				size_t end = i;
				while (end + 1 < numbers.size() && numbers[end + 1] == numbers[end] + 1) {
					++end;
				}
				text += text.empty() ? "" : ", ";
				// Two in a row are no range.
				if (end > i + 1) {
					text += std::format("{} to {}", numbers[i], numbers[end]);
					i = end;
				} else {
					text += std::format("{}", numbers[i]);
				}
			}
			return text;
		}

		std::string titleOf(const std::string& name, std::span<const uint32_t> numbers) {
			return !name.empty() ? name : std::format("{} {}", numbers.size() == 1 ? "Number" : "Numbers", numberList(numbers));
		}

		std::string oneOf(std::span<const std::string> names) {
			if (names.size() > 2) {
				return std::format("{} or {} others", names.front(), names.size() - 1);
			}
			return names.size() == 2 ? std::format("{} or {}", names[0], names[1]) : std::string(names.front());
		}

		std::string join(std::span<const std::string> parts, std::string_view between) {
			std::string text;
			for (const std::string& part : parts) {
				text += text.empty() ? "" : between;
				text += part;
			}
			return text;
		}

		std::string counted(uint32_t item, int64_t count, const ItemName& item_name) {
			return count > 1 ? std::format("{} {}{}", item_name(item), TIMES, count) : item_name(item);
		}

		std::string_view signOf(Compare compare) {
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

		/// ", from Umar", or empty when nothing sets the number to it.
		std::string originOf(const QuestBook& book, uint32_t number, int64_t value, const ItemName& item_name) {
			std::vector<std::string> names;
			// Every number is 0 until something sets it.
			for (const uint32_t step : value == 0 ? std::vector<uint32_t>() : StepsThatSet(book, number, value)) {
				std::string name = StepTitle(book, step, item_name);
				if (!std::ranges::contains(names, name)) {
					names.push_back(std::move(name));
				}
			}
			return names.empty() ? std::string() : ", from " + oneOf(names);
		}

		std::vector<std::string> factsText(const PlayerFacts& facts) {
			const PlayerFacts usual;
			std::vector<std::string> parts;
			if (facts.vocation != usual.vocation) {
				static constexpr std::string_view VOCATIONS[] = {"no vocation", "a knight", "a paladin", "a sorcerer", "a druid"};
				parts.emplace_back(VOCATIONS[static_cast<size_t>(facts.vocation)]);
			}
			if (facts.male != usual.male) {
				parts.emplace_back(facts.male ? "male" : "female");
			}
			if (facts.promoted != usual.promoted) {
				parts.emplace_back(facts.promoted ? "promoted" : "not promoted");
			}
			return parts;
		}

		std::string nameOf(const ServerFile& file) {
			return file.layer == 0 ? file.relative : std::format("versions/{}/{}", file.layer, file.relative);
		}

		StepSource sourceIn(const ServerFile& file, uint32_t line) {
			return {.path = file.path, .name = nameOf(file), .line = line};
		}

		std::string unreadText(const Unread& unread) {
			const auto text = [&]() -> std::string {
				switch (unread.kind) {
					case Unread::Kind::Price:
						return "the price is calculated";
					case Unread::Kind::Value:
						return "a value is calculated";
					case Unread::Kind::Condition:
						return "a condition cannot be read";
					case Unread::Kind::Action:
						return "what the answer does cannot be read";
					case Unread::Kind::Answers:
						return "answers are made by a function";
					case Unread::Kind::SharedAnswers:
						return "the shared answers are missing";
					case Unread::Kind::Number:
						return "the quest number is calculated";
					case Unread::Kind::AfterCondition:
						return "it depends on a condition that cannot be read";
				}
				return "";
			}();
			if (unread.hides_quest) {
				return text;
			}
			return text + (unread.kind == Unread::Kind::Number ? ", but nothing is set" : ", no quest value seen in it");
		}

		/// Several NPCs share the same answers, so each place counts once.
		void sortOnce(std::vector<ReadingGap>& gaps) {
			const auto key = [](const ReadingGap& gap) { return std::tie(gap.source.name, gap.source.line, gap.text); };
			std::ranges::sort(gaps, [&](const ReadingGap& a, const ReadingGap& b) {
				return a.hides_quest != b.hides_quest ? a.hides_quest : key(a) < key(b);
			});
			const auto same = std::ranges::unique(gaps, [&](const ReadingGap& a, const ReadingGap& b) { return key(a) == key(b); });
			gaps.erase(same.begin(), same.end());
		}

		/// What moves change together.
		class EffectSum {
		public:
			void add(const Move& move) {
				for (const NumberChange& change : move.numbers) {
					numbers_.try_emplace(change.number, change.before, change.after).first->second.second = change.after;
				}
				for (const ItemChange& change : move.items) {
					const auto same = std::ranges::find_if(items_, [&](const ItemChange& one) {
						return one.item == change.item && (one.count > 0) == (change.count > 0);
					});
					if (same == items_.end()) {
						items_.push_back(change);
					} else {
						same->count += change.count;
					}
				}
			}

			[[nodiscard]] std::string text(const ItemName& item_name) const {
				std::vector<std::string> parts;
				for (const auto& [number, values] : numbers_) {
					parts.push_back(std::format("{}: {} {} {}", number, values.first, ARROW, values.second));
				}
				for (const ItemChange& change : items_) {
					parts.push_back((change.count > 0 ? "gives " : "takes ") + counted(change.item, std::abs(change.count), item_name));
				}
				return join(parts, ", ");
			}

		private:
			/// The first and the last value.
			std::map<uint32_t, std::pair<int64_t, int64_t>> numbers_;
			std::vector<ItemChange> items_;
		};

		/// Collects the lines that tell about one step.
		class StepLines {
		public:
			StepLines(const QuestBook& book, const Quest& quest, const QuestWalks& walks, uint32_t index, const ItemName& item_name) :
				book_(book), quest_(quest), walks_(walks), index_(index), step_(book.steps[index]), item_name_(item_name) {
				findWalk();
			}

			[[nodiscard]] std::vector<std::string> take() {
				FileStepText file = DescribeFileStep(book_, index_, item_name_);
				add(std::move(file.where));
				add(move_ ? SaidText(*move_) : "");
				lines_.append_range(StepEffects(book_, index_, item_name_));
				lines_.append_range(std::move(file.effects));
				addNeeds();
				lines_.append_range(std::move(file.needs));
				addState();
				lines_.append_range(std::move(file.tells));
				return std::move(lines_);
			}

		private:
			const QuestBook& book_;
			const Quest& quest_;
			const QuestWalks& walks_;
			uint32_t index_;
			const Step& step_;
			const ItemName& item_name_;
			/// The first walk that comes to the step, and how it does.
			const Walk* walk_ = nullptr;
			const Move* move_ = nullptr;
			/// Numbers whose origin has been said.
			std::set<uint32_t> explained_;
			std::vector<std::string> lines_;

			void findWalk() {
				for (const Walk& walk : walks_.walks) {
					const auto move = std::ranges::find(walk.moves, index_, &WalkedMove::step);
					if (move != walk.moves.end()) {
						walk_ = &walk;
						move_ = &*move;
						return;
					}
				}
				if (const auto move = walks_.also_possible.find(index_); move != walks_.also_possible.end()) {
					move_ = &move->second;
				}
			}

			void add(std::string line) {
				if (!line.empty()) {
					lines_.push_back(std::move(line));
				}
			}

			void addTest(std::string_view before, const NumberTest& test) {
				std::string origin;
				if (test.compare == Compare::Equal && !std::ranges::contains(quest_.numbers, test.number)) {
					origin = originOf(book_, test.number, test.value, item_name_);
					explained_.insert(test.number);
				}
				add(std::format("{}{}{}", before, TestText(test), origin));
			}

			void addNeeds() {
				for (const NumberTest& test : step_.needs) {
					addTest("needs ", test);
				}
				for (const NumberTest& test : step_.needs_before) {
					addTest("earlier in the talk: ", test);
				}
				for (const ChestItem& item : step_.needs_items) {
					add("needs " + counted(item.item, item.count, item_name_));
				}
				for (const uint32_t item : step_.lacks_items) {
					add("only without " + item_name_(item));
				}
				for (const NumberTest& test : step_.door ? std::span(step_.door->needs) : std::span<const NumberTest>()) {
					addTest("behind the door: ", test);
				}
				for (const uint32_t index : step_.maybe_doors) {
					const QuestPlaces::Door& door = book_.places.doors[index];
					addTest("may be behind this door: ", {.number = door.number, .compare = Compare::Equal, .value = door.value});
				}
				if (walk_) {
					Given others = walk_->given;
					std::erase_if(others.numbers, [&](const auto& number) { return explained_.contains(number.first); });
					add(GivenText(book_, others, item_name_));
				}
			}

			void addState() {
				if (!step_.certain && !IsComputed(step_)) {
					add("a part of it cannot be read, see script");
				}
				if (step_.door && step_.door->asks_more) {
					add(std::string(DOOR_ASKS_MORE));
				}
				if (walks_.also_possible.contains(index_)) {
					add("also possible");
				}
				if (std::ranges::contains(walks_.not_reached, index_)) {
					const bool out_of_reach = walks_.out_of_reach.contains(index_);
					add(walks_.complete || out_of_reach ? "not reached" : "search stopped");
					if (out_of_reach) {
						addWhyOutOfReach();
					}
				}
				if (step_.places.empty()) {
					addWhyWithoutPlace();
				}
			}

			void addWhyWithoutPlace() {
				if (const auto* file = std::get_if<FileRef>(&step_.from)) {
					// Every other step of a quest file has a place.
					const QuestStep& written = book_.quest_files.quests[file->at.quest].steps[file->at.step];
					const bool at_npc = !NpcsOfScript(book_.npcs, std::get<ScriptStep>(written.what)).empty();
					add(at_npc ? "not on this map" : "the quest file does not say where");
				} else {
					add(belongsOnTheMap() ? "not on this map" : "the script names no place");
				}
			}

			void addWhyOutOfReach() {
				const QuestValues values(book_);
				for (const Need& need : NeedsOf(step_)) {
					if (values.canHold(need.test, need.not_set) == Possible::No) {
						const std::string value = (need.test.compare == Compare::Equal ? "" : std::string(signOf(need.test.compare)) + " ")
							+ std::to_string(need.test.value);
						add(std::format("nobody can get here: {} never becomes {}", need.test.number, value));
						return;
					}
				}
				add("nobody can get here: a step before it is out of reach");
			}

			[[nodiscard]] bool belongsOnTheMap() const {
				const auto* from = std::get_if<BranchRef>(&step_.from);
				return !from || std::ranges::any_of(book_.scripts.branches[from->branch].triggers, [](const ScriptTrigger& trigger) {
					return trigger.kind == ScriptTrigger::Kind::ActionId;
				});
			}
		};

	} // namespace

	std::string QuestTitle(const Quest& quest) {
		return titleOf(quest.name, quest.numbers);
	}

	std::string RowTitle(const QuestRow& row) {
		return titleOf(row.name, row.numbers);
	}

	std::string StepTitle(const QuestBook& book, uint32_t index, const ItemName& item_name) {
		const Step& step = book.steps[index];
		if (!step.title.empty()) {
			return step.title;
		}
		if (!step.who.empty()) {
			return oneOf(step.who);
		}
		const auto* from = std::get_if<BranchRef>(&step.from);
		if (!from) {
			return "Chest";
		}
		const ScriptBranch& branch = book.scripts.branches[from->branch];
		std::string text = "Script";
		if (!branch.triggers.empty()) {
			const ScriptTrigger& trigger = branch.triggers.front();
			if (trigger.kind == ScriptTrigger::Kind::ItemId) {
				text = (trigger.step_on ? "Step on " : "Use ") + item_name(trigger.id);
			} else {
				text = trigger.step_on ? "Step on a tile" : "Use something";
			}
		}
		for (size_t i = 0; i < branch.targets.size(); ++i) {
			text += (i == 0 ? " on " : " or ") + item_name(branch.targets[i]);
		}
		return text;
	}

	std::string SearchText(const QuestBook& book, const Quest& quest, const ItemName& item_name) {
		std::string text = quest.name;
		for (const uint32_t number : quest.numbers) {
			text += std::format("\n{}", number);
		}
		for (const QuestRow& row : quest.rows) {
			text += "\n" + row.name;
		}
		for (const uint32_t step : quest.steps) {
			const Step& one = book.steps[step];
			// All of them, while a title stops after the first.
			text += "\n" + join(one.who, "\n");
			if (one.who.empty() || !one.title.empty()) {
				text += "\n" + StepTitle(book, step, item_name);
			}
		}
		std::ranges::transform(text, text.begin(), [](unsigned char letter) { return static_cast<char>(std::tolower(letter)); });
		return text;
	}

	std::string SaidText(const Move& move) {
		return move.said.empty() ? std::string() : (move.goes_on ? "go on: " : "say: ") + join(move.said, ", ");
	}

	std::string EffectText(std::span<const WalkedMove* const> moves, const ItemName& item_name) {
		EffectSum sum;
		for (const WalkedMove* move : moves) {
			sum.add(*move);
		}
		return sum.text(item_name);
	}

	std::string ResultText(const Move& move, const ItemName& item_name) {
		EffectSum sum;
		sum.add(move);
		return sum.text(item_name);
	}

	std::vector<std::string> StepEffects(const QuestBook& book, uint32_t index, const ItemName& item_name) {
		const Step& step = book.steps[index];
		std::vector<std::string> effects;
		for (const auto& [number, value] : step.sets) {
			if (const auto added = std::ranges::find(step.adds, number, &QuestNumberValue::first); added != step.adds.end()) {
				effects.push_back(std::format("adds {} to {}", added->second, number));
				continue;
			}
			effects.push_back(
				value ? std::format("sets {} to {}", number, *value)
					  : std::format("changes {}{}", number, IsComputed(step) ? ", see script" : "")
			);
		}
		for (const ChestItem& item : step.takes) {
			effects.push_back("takes " + counted(item.item, item.count, item_name));
		}
		for (const ChestItem& item : step.gives) {
			effects.push_back("gives " + counted(item.item, item.count, item_name));
		}
		return effects;
	}

	std::string GivenText(const QuestBook& book, const Given& given, const ItemName& item_name) {
		std::vector<std::string> parts;
		for (const auto& [number, value] : given.numbers) {
			parts.push_back(std::format("{} = {}{}", number, value, originOf(book, number, value, item_name)));
		}
		parts.append_range(factsText(given.facts));
		return parts.empty() ? std::string() : "needs first: " + join(parts, "; ");
	}

	std::string TestText(const NumberTest& test) {
		return std::format("{} {} {}", test.number, signOf(test.compare), test.value);
	}

	std::string MissingText(const Missing& missing, const ItemName& item_name) {
		if (missing.empty()) {
			return "not possible now: it depends on the talk, on the player, or is already done";
		}
		std::vector<std::string> parts;
		const auto add = [&](std::string_view before, const Missing::Number& number) {
			const std::string now = number.now == NOT_SET_FOR_SCRIPTS ? "not set" : std::to_string(number.now);
			parts.push_back(std::format("{}{}, now {}", before, TestText(number.test), now));
		};
		for (const Missing::Number& number : missing.numbers) {
			add("needs ", number);
		}
		for (const Missing::Number& number : missing.door) {
			add("the door in front of it is closed: ", number);
		}
		for (const ChestItem& item : missing.items) {
			parts.push_back("needs " + counted(item.item, item.count, item_name));
		}
		for (const uint32_t item : missing.too_many) {
			parts.push_back("only without " + item_name(item));
		}
		if (missing.door_asks_more) {
			parts.emplace_back(DOOR_ASKS_MORE);
		}
		if (missing.script) {
			parts.emplace_back("a part of it cannot be read, see script");
		}
		return join(parts, "; ");
	}

	std::string PlayStatus(const QuestPlay& play) {
		std::set<uint32_t> possible;
		for (const Move& move : play.possible()) {
			possible.insert(move.step);
		}
		std::string text = std::format("{} {} done", play.movesMade(), play.movesMade() == 1 ? "step" : "steps");
		text += possible.empty() ? ". Nothing more is possible." : std::format(", {} possible", possible.size());
		if (!play.isComplete()) {
			text += possible.empty() ? "" : ".";
			text += " There may be more, the search stopped.";
		}
		return text;
	}

	std::vector<std::string> ResultChoices(std::span<const Move* const> moves, const ItemName& item_name) {
		std::vector<std::string> results;
		for (const Move* move : moves) {
			results.push_back(ResultText(*move, item_name));
		}
		std::vector<std::string> choices = results;
		for (size_t i = 0; i < moves.size(); ++i) {
			if (std::ranges::count(results, results[i]) > 1) {
				choices[i] += std::format(" ({})", SaidText(*moves[i]));
			}
		}
		return choices;
	}

	std::map<uint32_t, int64_t> NumbersNow(const PlayState& state, const Given& given) {
		std::map<uint32_t, int64_t> numbers = state.numbers;
		numbers.insert(given.numbers.begin(), given.numbers.end());
		return numbers;
	}

	std::vector<std::string> StateLines(const PlayState& state, const Given& given, const ItemName& item_name) {
		std::vector<std::string> lines;
		for (const auto& [number, value] : NumbersNow(state, given)) {
			lines.push_back(std::format("{} = {}", number, value));
		}
		for (const auto& [item, count] : state.items) {
			lines.push_back("has " + counted(item, count, item_name));
		}
		lines.append_range(factsText(given.facts));
		return lines;
	}

	std::vector<std::string> LogLines(const PlayedLog& log) {
		const auto title = [](const std::string& name, bool completed) { return completed ? name + " (completed)" : name; };
		std::vector<std::string> lines{"Quest log: " + title(log.name, log.completed)};
		for (const PlayedMission& mission : log.missions) {
			lines.push_back(std::format("{}: {}", title(mission.name, mission.completed), mission.text));
		}
		return lines;
	}

	bool IsComputed(const Step& step) {
		return std::holds_alternative<BranchRef>(step.from)
			&& std::ranges::any_of(step.sets, [](const NumberAssignment& set) { return !set.second; });
	}

	StepSource SourceIn(std::span<const ServerFile> files, const SourceRef& where) {
		return sourceIn(files[where.file], where.place.line);
	}

	StepSource SourceInQuestFile(const QuestBook& book, uint32_t quest, uint32_t line) {
		return sourceIn(book.quest_files.files[book.quest_files.quests[quest].file], line);
	}

	StepSource SourceOf(const QuestBook& book, uint32_t index) {
		const Step& step = book.steps[index];
		if (const auto* answer = std::get_if<AnswerRef>(&step.from)) {
			const auto& [npc, rule] = answer->at.front();
			const SourceRef& where = book.npcs.npcs[npc].rules[rule].where;
			return SourceIn(book.npcs.files, where);
		}
		if (const auto* file = std::get_if<FileRef>(&step.from)) {
			return SourceInQuestFile(book, file->at.quest, book.quest_files.quests[file->at.quest].steps[file->at.step].line);
		}
		const auto* branch = std::get_if<BranchRef>(&step.from);
		const SourceRef& where
			= branch ? book.scripts.branches[branch->branch].where : book.scripts.chests[std::get<ChestRef>(step.from).chest].where;
		return SourceIn(book.scripts.files, where);
	}

	std::vector<ReadingGap> ReadingGaps(const QuestBook& book) {
		std::vector<ReadingGap> whole_files;
		std::vector<ReadingGap> gaps;
		const auto addFrom = [&](const std::vector<ServerFile>& files, const std::vector<FileProblem>& problems) {
			for (const FileProblem& problem : problems) {
				whole_files.push_back({
					.source = sourceIn(files[problem.file], problem.error.line),
					.text = problem.error.message,
					.hides_quest = true,
					.is_mistake = problem.is_mistake,
				});
			}
		};
		const auto addUnreadable = [&](const std::vector<ServerFile>& files, const std::vector<Unread>& unreadable) {
			for (const Unread& unread : unreadable) {
				gaps.push_back({
					.source = SourceIn(files, unread.where),
					.text = unreadText(unread),
					.hides_quest = unread.hides_quest,
				});
			}
		};
		addFrom(book.npcs.files, book.npcs.problems);
		addFrom(book.scripts.files, book.scripts.problems);
		addFrom(book.quest_files.files, book.quest_files.problems);
		addFrom(book.script_logs.files, book.script_logs.problems);
		for (const NpcScript& npc : book.npcs.npcs) {
			addUnreadable(book.npcs.files, npc.unreadable);
		}
		addUnreadable(book.scripts.files, book.scripts.unreadable);
		sortOnce(whole_files);
		sortOnce(gaps);
		whole_files.append_range(std::move(gaps));
		return whole_files;
	}

	StepText DescribeStep(const QuestBook& book, const Quest& quest, const QuestWalks& walks, uint32_t step, const ItemName& item_name) {
		StepText text{
			.title = StepTitle(book, step, item_name),
			.lines = StepLines(book, quest, walks, step, item_name).take(),
			.source = SourceOf(book, step),
			.shared_with = {},
		};
		if (const auto* answer = std::get_if<AnswerRef>(&book.steps[step].from)) {
			const auto& [npc, rule] = answer->at.front();
			const auto users = book.catalog_users.find(book.npcs.npcs[npc].rules[rule].catalog);
			if (users != book.catalog_users.end() && users->second.size() > 1) {
				text.shared_with = users->second;
			}
		}
		return text;
	}

} // namespace rme::quest
