//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/quest_checks.h"

#include "quest/npc_links.h"
#include "quest/quest_file_steps.h"
#include "quest/quest_values.h"

#include <algorithm>
#include <format>
#include <iterator>
#include <map>
#include <tuple>
#include <utility>
#include <variant>

namespace rme::quest {

	namespace {

		/// The server keeps these action ids for quest chests.
		constexpr uint32_t FIRST_CHEST_ID = 1000;
		constexpr uint32_t LAST_CHEST_ID = 2000;

		Finding::Place placeOf(const QuestBook& book, uint32_t index) {
			const Step& step = book.steps[index];
			std::string what = std::holds_alternative<ChestRef>(step.from) ? "Chest" : "Script";
			if (!step.who.empty()) {
				what = step.who.front() + (step.who.size() > 1 ? std::format(" and {} more", step.who.size() - 1) : "");
			} else if (!step.title.empty()) {
				what = step.title;
			}
			return {
				.what = std::move(what),
				.source = SourceOf(book, index),
				.at = step.places.empty() ? std::nullopt : std::optional(step.places.front()),
			};
		}

		/// Whether any answer or place of the quest files is like this.
		bool anyInQuestFiles(const QuestBook& book, const auto& is_like_this) {
			return std::ranges::any_of(book.quest_files.quests, [&](const QuestFile& quest) {
				return std::ranges::any_of(quest.steps, [&](const QuestStep& step) {
					if (const auto* talk = std::get_if<QuestTalk>(&step.what)) {
						return std::ranges::any_of(talk->answers, [&](const QuestAnswer& answer) {
							return is_like_this(answer.asks, answer.does);
						});
					}
					const auto* place = std::get_if<PlaceStep>(&step.what);
					return place && is_like_this(place->asks, place->does);
				});
			});
		}

		class BookCheck {
		public:
			explicit BookCheck(const QuestBook& book) : book_(book), values_(book) {
				for (const Quest& quest : book.quests) {
					for (const uint32_t step : quest.steps) {
						if (const auto* answer = std::get_if<AnswerRef>(&book.steps[step].from)) {
							for (const auto& at : answer->at) {
								quest_of_rule_.emplace(at, quest.numbers.front());
							}
						} else if (const auto* branch = std::get_if<BranchRef>(&book.steps[step].from)) {
							quest_of_branch_.emplace(branch->branch, quest.numbers.front());
						}
					}
					if (quest.file) {
						quest_of_file_.emplace(*quest.file, quest.numbers.front());
					}
				}
			}

			[[nodiscard]] std::vector<Finding> take() {
				checkAnswers();
				checkScripts();
				checkQuestFiles();
				checkList(
					book_.lists.items.error,
					anyInQuestFiles(book_, [](const QuestAsks& asks, const QuestDoes&) { return !asks.wears.empty(); }),
					"worn items",
					"Item list"
				);
				checkList(
					book_.lists.outfits.error,
					anyInQuestFiles(book_, [](const QuestAsks&, const QuestDoes& does) { return does.gives_outfit.has_value(); }),
					"outfits",
					"Outfit list"
				);
				checkDoors();
				checkChests();
				checkItems();
				for (auto& [key, finding] : tests_) {
					found_.push_back(std::move(finding));
				}
				std::ranges::stable_sort(found_, {}, &Finding::kind);
				return std::move(found_);
			}

		private:
			using QuestNumber = std::optional<uint32_t>;

			const QuestBook& book_;
			QuestValues values_;
			std::map<std::pair<uint32_t, uint32_t>, uint32_t> quest_of_rule_;
			std::map<uint32_t, uint32_t> quest_of_branch_;
			/// Those in the list of quests, by their index in QuestFileSet::quests.
			std::map<uint32_t, uint32_t> quest_of_file_;
			/// Any NPC, chest, script or quest file gives them.
			std::set<uint32_t> given_;
			/// Of a number nothing sets there is one finding, whatever value is asked for.
			std::map<std::tuple<uint32_t, Finding::Kind, Compare, int64_t>, Finding> tests_;
			std::vector<Finding> found_;

			static QuestNumber valueOf(const auto& map, const auto& key) {
				const auto found = map.find(key);
				return found == map.end() ? QuestNumber() : QuestNumber(found->second);
			}

			void check(const NumberTest& test, int64_t not_set, QuestNumber quest, const Finding::Place& place) {
				const Possible possible = values_.canHold(test, not_set);
				if (possible == Possible::Yes) {
					return;
				}
				using Kind = Finding::Kind;
				const Kind kind = possible == Possible::CannotTell ? Kind::CannotTell
					: values_.isSet(test.number)                   ? Kind::NeverTrue
																   : Kind::NeverSet;
				const auto key = kind == Kind::NeverSet ? std::tuple(test.number, kind, Compare::Equal, int64_t{0})
														: std::tuple(test.number, kind, test.compare, test.value);
				const auto [at, is_new] = tests_.try_emplace(key);
				Finding& finding = at->second;
				if (is_new) {
					finding.kind = kind;
					finding.test = test;
					finding.known = values_.known(test.number);
					finding.known.insert(not_set);
					const Quest* of_number = QuestOf(book_, test.number);
					finding.quest = of_number ? QuestNumber(of_number->numbers.front()) : quest;
				}
				if (!finding.quest) {
					finding.quest = quest;
				}
				addPlace(finding, place);
			}

			/// A shared answer stands in one file, however many NPCs use it.
			static void addPlace(Finding& finding, const Finding::Place& place) {
				const bool known = std::ranges::any_of(finding.places, [&](const Finding::Place& other) {
					return other.source && place.source && other.source->name == place.source->name
						&& other.source->line == place.source->line;
				});
				if (!known) {
					finding.places.push_back(place);
				}
			}

			/// Not only those that are steps: an answer that asks for a value and changes nothing can wait for it in vain, too.
			void checkAnswers() {
				for (uint32_t npc = 0; npc < book_.npcs.npcs.size(); ++npc) {
					const NpcScript& script = book_.npcs.npcs[npc];
					const std::vector<RuleFacts> facts = FactsOfRules(script);
					for (uint32_t rule = 0; rule < facts.size(); ++rule) {
						addGiven(facts[rule].gives);
						const Finding::Place place{
							.what = script.name,
							.source = SourceIn(book_.npcs.files, script.rules[rule].where),
							.at = std::nullopt,
						};
						for (const NumberTest& test : facts[rule].needs) {
							check(test, NOT_SET_FOR_NPCS, valueOf(quest_of_rule_, std::pair(npc, rule)), place);
						}
					}
				}
			}

			void checkScripts() {
				for (uint32_t index = 0; index < book_.scripts.branches.size(); ++index) {
					const ScriptBranch& branch = book_.scripts.branches[index];
					addGiven(branch.gives);
					const Finding::Place place{.what = "Script", .source = SourceIn(book_.scripts.files, branch.where), .at = branch.at};
					for (const NumberTest& test : branch.needs) {
						check(test, NOT_SET_FOR_SCRIPTS, valueOf(quest_of_branch_, index), place);
					}
				}
			}

			/// Their talks are answers of NPCs.
			void checkQuestFiles() {
				const QuestFileSet& set = book_.quest_files;
				const std::map<uint32_t, uint32_t> owners = OwnersOfNumbers(set);
				for (uint32_t index = 0; index < set.quests.size(); ++index) {
					const QuestFile& quest = set.quests[index];
					for (uint32_t at = 0; at < quest.steps.size(); ++at) {
						if (!std::holds_alternative<QuestTalk>(quest.steps[at].what)) {
							checkFileStep({.quest = index, .step = at}, quest.steps[at]);
						}
					}
					if (!quest_of_file_.contains(index)) {
						const bool has_number = std::ranges::contains(owners, index, &std::pair<const uint32_t, uint32_t>::second);
						const std::string why = has_number ? "none of its steps can be shown" : "it has no number";
						addAboutFile(quest.name, index, 1, why + ", so it is not in the list of quests");
					}
					checkLogIsAlone(index);
				}
				for (const QuestFileNote& note : set.notes) {
					const auto quest = std::ranges::find(set.quests, note.file, &QuestFile::file);
					if (quest != set.quests.end()) {
						const auto index = static_cast<uint32_t>(quest - set.quests.begin());
						const auto kind = note.unread ? Finding::Kind::NotRead : Finding::Kind::QuestFile;
						addAboutFile(note.step.empty() ? quest->name : note.step, index, note.line, note.text, kind);
					}
				}
			}

			/// One finding for a list that some quest needs and that could not be read.
			void checkList(const std::string& error, bool is_needed, std::string_view what, const char* list) {
				if (error.empty() || !is_needed) {
					return;
				}
				Finding finding;
				finding.kind = Finding::Kind::NotRead;
				finding.text = std::format("{} were not checked: {}", what, error);
				finding.places.push_back({.what = list, .source = std::nullopt, .at = std::nullopt});
				found_.push_back(std::move(finding));
			}

			/// The server puts the logs of quest files and those of scripts into one list.
			void checkLogIsAlone(uint32_t index) {
				const QuestFile& quest = book_.quest_files.quests[index];
				if (!quest.log) {
					return;
				}
				for (const ScriptLog& log : book_.script_logs.logs) {
					if (log.name == quest.name) {
						const std::string script = SourceIn(book_.script_logs.files, log.where).name;
						addAboutFile(quest.name, index, quest.log->line, "the quest log has this quest twice, also in " + script);
					}
				}
			}

			void checkFileStep(const QuestStepRef& at, const QuestStep& written) {
				const auto* place = std::get_if<PlaceStep>(&written.what);
				const Step step = place ? StepAtPlace(at, written, *place) : StepOfScript(at, written, std::get<ScriptStep>(written.what));
				addGiven(step.gives);
				const Finding::Place where{
					.what = written.name,
					.source = SourceInQuestFile(book_, at.quest, written.line),
					.at = place ? std::optional(place->at) : std::nullopt,
				};
				for (const NumberTest& test : step.needs) {
					check(test, NOT_SET_FOR_NPCS, valueOf(quest_of_file_, at.quest), where);
				}
			}

			void addAboutFile(
				const std::string& what,
				uint32_t quest,
				uint32_t line,
				std::string text,
				Finding::Kind kind = Finding::Kind::QuestFile
			) {
				Finding finding;
				finding.kind = kind;
				finding.text = std::move(text);
				finding.quest = valueOf(quest_of_file_, quest);
				finding.places.push_back({.what = what, .source = SourceInQuestFile(book_, quest, line), .at = std::nullopt});
				found_.push_back(std::move(finding));
			}

			void checkDoors() {
				for (const QuestPlaces::Door& door : book_.places.doors) {
					check(
						{.number = door.number, .compare = Compare::Equal, .value = door.value},
						NOT_SET_FOR_NPCS,
						std::nullopt,
						{.what = "Door", .source = std::nullopt, .at = door.at}
					);
				}
			}

			void checkChests() {
				std::set<uint32_t> known = book_.scripts.action_ids;
				Finding missing;
				missing.kind = Finding::Kind::EntryWithoutChest;
				for (const ScriptChest& chest : book_.scripts.chests) {
					addGiven(chest.items);
					// Without an id the entry says so itself: it is a step that cannot be read in full.
					if (chest.action_id == 0) {
						continue;
					}
					known.insert(chest.action_id);
					if (!std::ranges::contains(book_.places.marked, chest.action_id, &QuestPlaces::Marked::action_id)) {
						missing.places.push_back({
							.what = std::format("Chest {}", chest.action_id),
							.source = SourceIn(book_.scripts.files, chest.where),
							.at = chest.at,
						});
					}
				}
				const bool sure = book_.scripts.problems.empty();
				Finding strange;
				strange.kind = sure ? Finding::Kind::ChestWithoutEntry : Finding::Kind::CannotTell;
				for (const QuestPlaces::Marked& chest : book_.places.marked) {
					if (chest.action_id >= FIRST_CHEST_ID && chest.action_id <= LAST_CHEST_ID && !known.contains(chest.action_id)) {
						strange.places.push_back({
							.what = std::format("Chest {}", chest.action_id),
							.source = std::nullopt,
							.at = chest.at,
						});
					}
				}
				for (Finding* finding : {&strange, &missing}) {
					if (!finding->places.empty()) {
						found_.push_back(std::move(*finding));
					}
				}
			}

			void addGiven(const std::vector<ChestItem>& items) {
				for (const ChestItem& item : items) {
					given_.insert(item.item);
				}
			}

			void checkItems() {
				for (const Quest& quest : book_.quests) {
					Finding finding;
					finding.kind = Finding::Kind::NobodyGives;
					finding.quest = quest.numbers.front();
					for (const uint32_t step : quest.steps) {
						bool asks = false;
						for (const ChestItem& item : book_.steps[step].needs_items) {
							if (given_.contains(item.item)) {
								continue;
							}
							asks = true;
							if (!std::ranges::contains(finding.items, item.item)) {
								finding.items.push_back(item.item);
							}
						}
						if (asks) {
							addPlace(finding, placeOf(book_, step));
						}
					}
					if (!finding.items.empty()) {
						found_.push_back(std::move(finding));
					}
				}
			}
		};

		FindingGroup::Kind groupOf(Finding::Kind kind) {
			switch (kind) {
				case Finding::Kind::NeverTrue:
				case Finding::Kind::NeverSet:
				case Finding::Kind::ChestWithoutEntry:
				case Finding::Kind::EntryWithoutChest:
				case Finding::Kind::QuestFile:
					return FindingGroup::Kind::Mistakes;
				case Finding::Kind::CannotTell:
				case Finding::Kind::NoWayFound:
					return FindingGroup::Kind::CannotTell;
				case Finding::Kind::NotRead:
					return FindingGroup::Kind::CannotBeRead;
				case Finding::Kind::NobodyGives:
					break;
			}
			return FindingGroup::Kind::Hints;
		}

		std::string whereText(const StepSource& source) {
			return std::format("{}:{}", source.name, source.line);
		}

		/// "0, 2 to 5 and 9"
		std::string valueList(const std::set<int64_t>& values) {
			std::vector<std::string> parts;
			for (auto value = values.begin(); value != values.end();) {
				auto last = value;
				while (std::next(last) != values.end() && *std::next(last) == *last + 1) {
					++last;
				}
				// Two in a row are no range.
				if (*last > *value + 1) {
					parts.push_back(std::format("{} to {}", *value, *last));
					value = std::next(last);
				} else {
					parts.push_back(std::to_string(*value));
					++value;
				}
			}
			std::string text;
			for (size_t i = 0; i < parts.size(); ++i) {
				text += (i == 0 ? "" : i + 1 == parts.size() ? " and " : ", ") + parts[i];
			}
			return text;
		}

	} // namespace

	std::vector<Finding> CheckBook(const QuestBook& book) {
		return BookCheck(book).take();
	}

	std::optional<Finding> CheckWalks(const QuestBook& book, const Quest& quest, const QuestWalks& walks) {
		Finding finding;
		finding.kind = Finding::Kind::NoWayFound;
		finding.stopped = !walks.complete;
		finding.quest = quest.numbers.front();
		for (const uint32_t step : walks.not_reached) {
			// The number that never gets its value is a finding of its own.
			if (!walks.out_of_reach.contains(step)) {
				finding.places.push_back(placeOf(book, step));
			}
		}
		return finding.places.empty() ? std::nullopt : std::optional(std::move(finding));
	}

	std::string FindingText(const Finding& finding, const ItemName& item_name) {
		switch (finding.kind) {
			case Finding::Kind::NeverTrue:
				return std::format(
					"{} is never true: {} only gets {}",
					TestText(finding.test.value()),
					finding.test->number,
					valueList(finding.known)
				);
			case Finding::Kind::NeverSet:
				return std::format("{} is asked for, but nothing sets it", finding.test.value().number);
			case Finding::Kind::ChestWithoutEntry:
				return "chests on the map without an entry";
			case Finding::Kind::EntryWithoutChest:
				return "entries without a chest on the map";
			case Finding::Kind::QuestFile:
			case Finding::Kind::NotRead:
				return finding.text;
			case Finding::Kind::CannotTell:
				return finding.test ? std::format("cannot tell whether {} can be true: code sets the number", TestText(*finding.test))
									: "cannot tell whether these chests have an entry: a script has a mistake";
			case Finding::Kind::NoWayFound:
				return std::format(
					"no way found to {} {}{}",
					finding.places.size(),
					finding.places.size() == 1 ? "step" : "steps",
					finding.stopped ? ", the search stopped" : ""
				);
			case Finding::Kind::NobodyGives: {
				std::string text = "maybe from monsters or shops: ";
				for (const uint32_t item : finding.items) {
					text += (item == finding.items.front() ? "" : ", ") + item_name(item);
				}
				return text;
			}
		}
		return "";
	}

	std::vector<FindingGroup>
	GroupFindings(std::span<const Finding> findings, std::span<const ReadingGap> gaps, const ItemName& item_name) {
		using Group = FindingGroup::Kind;
		std::vector<FindingGroup> groups{
			{.kind = Group::Mistakes, .title = "Mistakes", .lines = {}},
			{.kind = Group::CannotTell, .title = "Cannot tell", .lines = {}},
			{.kind = Group::CannotBeRead, .title = "Cannot be read", .lines = {}},
			{.kind = Group::Hints, .title = "Hints", .lines = {}},
		};
		const auto addGaps = [&](bool mistakes) {
			std::vector<FindingLine>& lines = groups[static_cast<size_t>(mistakes ? Group::Mistakes : Group::CannotBeRead)].lines;
			for (const ReadingGap& gap : gaps) {
				if (gap.is_mistake == mistakes) {
					lines.push_back({
						.text = gap.text,
						.where = whereText(gap.source),
						.source = gap.source,
						.at = std::nullopt,
						.quest = std::nullopt,
					});
				}
			}
		};
		addGaps(true);
		for (const Finding& finding : findings) {
			const Group kind = groupOf(finding.kind);
			std::vector<FindingLine>& lines = groups[static_cast<size_t>(kind)].lines;
			const std::string text = FindingText(finding, item_name);
			for (const Finding::Place& place : finding.places) {
				lines.push_back({
					.text = std::format("{}: {}", place.what, text),
					.where = place.source ? whereText(*place.source)
						: place.at        ? PositionText(*place.at)
										  : "",
					.source = place.source,
					.at = place.at,
					.quest = finding.quest,
				});
				if (kind == Group::Hints) {
					// The items are those of the whole quest.
					lines.back().text = text;
					break;
				}
			}
		}
		addGaps(false);
		std::erase_if(groups, [](const FindingGroup& group) { return group.lines.empty(); });
		return groups;
	}

	std::string FindingsLabel(std::span<const FindingGroup> groups, bool all_checked) {
		const auto mistakes = std::ranges::find(groups, FindingGroup::Kind::Mistakes, &FindingGroup::kind);
		const size_t count = mistakes == groups.end() ? 0 : mistakes->lines.size();
		const std::string what = count == 0 ? "Findings" : std::format("{} {}", count, count == 1 ? "mistake" : "mistakes");
		return what + (all_checked ? "..." : " so far...");
	}

	std::vector<FindingGroup> FindingsOf(std::span<const FindingGroup> groups, std::span<const uint32_t> numbers) {
		std::vector<FindingGroup> found;
		for (const FindingGroup& group : groups) {
			FindingGroup part{.kind = group.kind, .title = group.title, .lines = {}};
			std::ranges::copy_if(group.lines, std::back_inserter(part.lines), [&](const FindingLine& line) {
				return line.quest && std::ranges::contains(numbers, *line.quest);
			});
			if (!part.lines.empty()) {
				found.push_back(std::move(part));
			}
		}
		return found;
	}

} // namespace rme::quest
