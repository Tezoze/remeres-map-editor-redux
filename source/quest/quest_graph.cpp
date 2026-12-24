//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/quest_graph.h"

#include "quest/npc_links.h"

#include <algorithm>
#include <ranges>
#include <span>
#include <string_view>

namespace rme::quest {

	namespace {

		/// Something that may become a step of a quest.
		struct Candidate {
			Step step;
			/// Quest numbers asked by it or on the way to it.
			std::set<uint32_t> asks;
			/// Items it takes, asks for, or is used with.
			std::set<uint32_t> uses;
		};

		/// The quest numbers one NPC asks for in its greetings, and all it changes.
		struct Greeter {
			std::set<uint32_t> asks;
			std::set<uint32_t> sets;
		};

		/// Numbers that belong together.
		class NumberGroups {
		public:
			void add(uint32_t number) {
				group_.try_emplace(number, number);
			}

			void join(uint32_t a, uint32_t b) {
				add(a);
				add(b);
				const uint32_t from = group_.at(a);
				const uint32_t to = group_.at(b);
				if (from != to) {
					for (auto& [number, group] : group_) {
						group = group == from ? to : group;
					}
				}
			}

			[[nodiscard]] bool contains(uint32_t number) const {
				return group_.contains(number);
			}

			[[nodiscard]] bool isAlone(uint32_t number) const {
				return std::ranges::count(group_ | std::views::values, group_.at(number)) == 1;
			}

			[[nodiscard]] bool areTogether(uint32_t a, uint32_t b) const {
				return group_.at(a) == group_.at(b);
			}

			/// Joins the numbers that exist.
			void joinKnown(std::span<const uint32_t> numbers) {
				std::optional<uint32_t> first;
				for (const uint32_t number : numbers) {
					if (group_.contains(number)) {
						first = first.value_or(number);
						join(*first, number);
					}
				}
			}

			/// Gives the numbers that exist a group of their own.
			void takeApart(std::span<const uint32_t> numbers) {
				const uint32_t name = next_name_--;
				for (const uint32_t number : numbers) {
					if (const auto known = group_.find(number); known != group_.end()) {
						known->second = name;
					}
				}
			}

			/// By their lowest number.
			[[nodiscard]] std::vector<std::vector<uint32_t>> all() const {
				std::vector<std::vector<uint32_t>> groups;
				std::map<uint32_t, size_t> places;
				for (const auto& [number, group] : group_) {
					const auto [place, added] = places.try_emplace(group, groups.size());
					if (added) {
						groups.emplace_back();
					}
					groups[place->second].push_back(number);
				}
				return groups;
			}

		private:
			std::map<uint32_t, uint32_t> group_;
			/// Above every quest number, so it is no number of another group.
			uint32_t next_name_ = UINT32_MAX;
		};

		void addOnce(std::vector<ChestItem>& to, const std::vector<ChestItem>& items) {
			for (const ChestItem& item : items) {
				if (!std::ranges::contains(to, item.item, &ChestItem::item)) {
					to.push_back(item);
				}
			}
		}

		std::string lowerCase(std::string text) {
			std::ranges::transform(text, text.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
			return text;
		}

		class BookBuilder {
		public:
			BookBuilder(QuestBook& book, const Corrections& corrections) : book_(book), corrections_(corrections) {}

			void build() {
				for (const NpcScript& npc : book_.npcs.npcs) {
					for (const std::string& catalog : npc.catalogs) {
						book_.catalog_users[catalog].push_back(npc.name);
					}
				}
				addAnswers();
				addBranches();
				addChests();
				joinNumbers();
				findDoors();
				buildQuests();
			}

		private:
			QuestBook& book_;
			const Corrections& corrections_;
			NumberGroups groups_;
			std::vector<Candidate> candidates_;
			std::vector<Greeter> greeters_;
			/// The step a candidate has become.
			std::map<size_t, uint32_t> steps_;

			void addAnswers() {
				std::multimap<std::string, Position> homes;
				for (const QuestPlaces::Npc& npc : book_.places.npcs) {
					homes.emplace(lowerCase(npc.name), npc.at);
				}
				// Rules of shared answers, by their place in the file.
				std::map<std::pair<uint32_t, uint32_t>, size_t> shared;
				for (uint32_t npc = 0; npc < book_.npcs.npcs.size(); ++npc) {
					const NpcScript& script = book_.npcs.npcs[npc];
					std::vector<RuleFacts> facts = FactsOfRules(script);
					greeters_.push_back(greeterOf(facts));
					const auto [home, homes_end] = homes.equal_range(lowerCase(script.name));
					// What the last rule became, which other wordings of it join.
					std::optional<size_t> last;
					for (uint32_t rule = 0; rule < facts.size(); ++rule) {
						if (facts[rule].sets.empty() && facts[rule].gives.empty()) {
							continue;
						}
						joinAnswer(facts[rule]);
						const NpcRule& source = script.rules[rule];
						std::optional<size_t> known = IsOtherWording(script, rule) ? last : std::nullopt;
						if (!source.catalog.empty()) {
							const auto [entry, added]
								= shared.try_emplace({source.where.file, source.where.place.begin}, known.value_or(candidates_.size()));
							known = added ? known : entry->second;
						}
						if (known) {
							mergeAnswer(candidates_[*known], facts[rule]);
						} else {
							known = candidates_.size();
							candidates_.push_back(fromAnswer(std::move(facts[rule])));
						}
						last = known;
						Step& step = candidates_[*known].step;
						std::vector<std::pair<uint32_t, uint32_t>>& at_rules = std::get<AnswerRef>(step.from).at;
						if (at_rules.empty() || at_rules.back().first != npc) {
							step.who.push_back(script.name);
							for (auto at = home; at != homes_end; ++at) {
								step.places.push_back(at->second);
							}
						}
						at_rules.emplace_back(npc, rule);
					}
				}
			}

			static Greeter greeterOf(std::span<const RuleFacts> rules) {
				Greeter greeter;
				for (const RuleFacts& facts : rules) {
					if (facts.greeting) {
						greeter.asks.insert_range(facts.asks);
					}
					greeter.sets.insert_range(facts.sets | std::views::transform(&NumberAssignment::first));
				}
				return greeter;
			}

			void joinAnswer(const RuleFacts& facts) {
				if (facts.sets.empty()) {
					return;
				}
				const uint32_t first = facts.sets.front().first;
				groups_.add(first);
				for (const auto& [number, value] : facts.sets) {
					groups_.join(first, number);
				}
				for (const uint32_t number : facts.asks) {
					groups_.join(first, number);
				}
			}

			static Candidate fromAnswer(RuleFacts facts) {
				Candidate candidate;
				candidate.asks = std::move(facts.asks);
				candidate.uses = std::move(facts.asks_items);
				candidate.uses.insert_range(facts.takes | std::views::transform(&ChestItem::item));
				candidate.step = {
					.from = AnswerRef{},
					.who = {},
					.needs = std::move(facts.needs),
					.needs_before = std::move(facts.needs_before),
					.needs_items = std::move(facts.needs_items),
					.lacks_items = std::move(facts.lacks_items),
					.sets = std::move(facts.sets),
					.gives = std::move(facts.gives),
					.takes = std::move(facts.takes),
					.places = {},
					.door = std::nullopt,
					.maybe_doors = {},
					.certain = facts.certain,
				};
				return candidate;
			}

			/// The same rule at another NPC: the way there and the items the talk is about can differ.
			static void mergeAnswer(Candidate& candidate, const RuleFacts& facts) {
				Step& step = candidate.step;
				std::erase_if(step.needs_before, [&](const NumberTest& test) { return !std::ranges::contains(facts.needs_before, test); });
				addOnce(step.needs_items, facts.needs_items);
				for (const uint32_t item : facts.lacks_items) {
					if (!std::ranges::contains(step.lacks_items, item)) {
						step.lacks_items.push_back(item);
					}
				}
				addOnce(step.gives, facts.gives);
				addOnce(step.takes, facts.takes);
				step.certain &= facts.certain;
				candidate.asks.insert_range(facts.asks);
				candidate.uses.insert_range(facts.asks_items);
				candidate.uses.insert_range(facts.takes | std::views::transform(&ChestItem::item));
			}

			[[nodiscard]] std::vector<Position> placesOf(uint32_t action_id) const {
				std::vector<Position> places;
				for (const QuestPlaces::Marked& marked : book_.places.marked) {
					if (marked.action_id == action_id) {
						places.push_back(marked.at);
					}
				}
				return places;
			}

			void addBranches() {
				for (uint32_t i = 0; i < book_.scripts.branches.size(); ++i) {
					const ScriptBranch& branch = book_.scripts.branches[i];
					Candidate candidate;
					candidate.step.from = BranchRef{i};
					candidate.step.needs = branch.needs;
					candidate.step.needs_items = branch.needs_items;
					candidate.step.sets = branch.sets;
					candidate.step.gives = branch.gives;
					candidate.step.takes = branch.takes;
					candidate.step.certain = branch.certain;
					candidate.uses.insert_range(branch.targets);
					candidate.uses.insert_range(branch.needs_items | std::views::transform(&ChestItem::item));
					candidate.uses.insert_range(branch.takes | std::views::transform(&ChestItem::item));
					for (const ScriptTrigger& trigger : branch.triggers) {
						if (trigger.kind == ScriptTrigger::Kind::ItemId) {
							candidate.uses.insert(trigger.id);
						} else if (trigger.kind == ScriptTrigger::Kind::ActionId && !branch.at) {
							candidate.step.places.append_range(placesOf(trigger.id));
						}
					}
					if (branch.at) {
						candidate.step.places.push_back(*branch.at);
					}
					candidate.asks.insert_range(branch.needs | std::views::transform(&NumberTest::number));
					candidates_.push_back(std::move(candidate));
				}
			}

			void addChests() {
				for (uint32_t i = 0; i < book_.scripts.chests.size(); ++i) {
					const ScriptChest& chest = book_.scripts.chests[i];
					Candidate candidate;
					candidate.step.from = ChestRef{i};
					candidate.step.sets.emplace_back(chest.number, 1);
					candidate.step.gives = chest.items;
					candidate.step.places = chest.at ? std::vector<Position>{*chest.at} : placesOf(chest.action_id);
					candidate.step.certain = chest.certain;
					candidates_.push_back(std::move(candidate));
				}
			}

			void joinNumbers() {
				for (const ScriptChest& chest : book_.scripts.chests) {
					groups_.add(chest.number);
				}
				for (const ScriptBranch& branch : book_.scripts.branches) {
					std::vector<uint32_t> numbers;
					numbers.append_range(branch.sets | std::views::transform(&NumberAssignment::first));
					std::ranges::for_each(numbers, [&](uint32_t number) { groups_.add(number); });
					if (!branch.separable) {
						continue;
					}
					numbers.append_range(branch.needs | std::views::transform(&NumberTest::number));
					for (const ScriptChest& chest : book_.scripts.chests) {
						if (std::ranges::any_of(chest.items, [&](const ChestItem& item) { return isTriggeredBy(branch, item.item); })) {
							numbers.push_back(chest.number);
						}
					}
					for (const uint32_t number : numbers) {
						groups_.join(numbers.front(), number);
					}
				}
				joinGreetings();
				for (const std::vector<uint32_t>& numbers : corrections_.apart) {
					groups_.takeApart(numbers);
				}
				for (const std::vector<uint32_t>& numbers : corrections_.together) {
					groups_.joinKnown(numbers);
				}
			}

			/// A number that decides how NPCs greet belongs to their quest: the side a player took, or that they met before.
			/// Only when it is no quest with other numbers, and all these NPCs work for the same quest.
			void joinGreetings() {
				std::map<uint32_t, std::set<uint32_t>> quests;
				for (const Greeter& greeter : greeters_) {
					const auto decides = [&](uint32_t number) { return greeter.asks.contains(number) && groups_.isAlone(number); };
					for (const uint32_t number : greeter.asks) {
						if (groups_.contains(number) && groups_.isAlone(number)) {
							quests[number].insert_range(greeter.sets | std::views::filter([&](uint32_t set) { return !decides(set); }));
						}
					}
				}
				std::erase_if(quests, [&](const auto& entry) {
					const std::set<uint32_t>& numbers = entry.second;
					return numbers.empty()
						|| !std::ranges::all_of(numbers, [&](uint32_t number) { return groups_.areTogether(*numbers.begin(), number); });
				});
				for (const auto& [number, others] : quests) {
					groups_.join(*others.begin(), number);
				}
			}

			static bool isTriggeredBy(const ScriptBranch& branch, uint32_t item) {
				return std::ranges::any_of(branch.triggers, [&](const ScriptTrigger& trigger) {
					return trigger.kind == ScriptTrigger::Kind::ItemId && trigger.id == item;
				});
			}

			/// Finds the door each chest stands behind.
			void findDoors() {
				for (Candidate& candidate : candidates_) {
					const auto* from = std::get_if<ChestRef>(&candidate.step.from);
					if (from) {
						candidate.step.door = doorOf(candidate.step, book_.scripts.chests[from->chest].number);
					}
				}
			}

			[[nodiscard]] std::optional<uint32_t> doorOf(const Step& chest, uint32_t number) const {
				const std::vector<QuestPlaces::Door>& doors = book_.places.doors;
				for (const Corrections::DoorLink& link : corrections_.doors) {
					const auto door = std::ranges::find(doors, link.door, &QuestPlaces::Door::at);
					if (door != doors.end() && std::ranges::contains(chest.places, link.chest)) {
						return static_cast<uint32_t>(door - doors.begin());
					}
				}
				for (uint32_t i = 0; i < doors.size(); ++i) {
					// A door that opens with the chest itself is a way out.
					const bool touches = std::ranges::any_of(chest.places, [&](const Position& at) { return Touches(at, doors[i].at); });
					if (touches && doors[i].number != number) {
						return i;
					}
				}
				return std::nullopt;
			}

			void buildQuests() {
				for (std::vector<uint32_t>& numbers : groups_.all()) {
					const std::set<uint32_t> known(numbers.begin(), numbers.end());
					std::vector<size_t> members = membersOf(known);
					if (members.empty()) {
						continue;
					}
					const bool only_chests = std::ranges::all_of(members, [&](size_t member) {
						return std::holds_alternative<ChestRef>(candidates_[member].step.from);
					});
					if (only_chests && numbers.size() == 1) {
						for (const size_t member : members) {
							book_.single_chests.push_back(stepFor(member));
						}
						continue;
					}
					Quest quest;
					quest.numbers = std::move(numbers);
					for (uint32_t i = 0; i < book_.places.doors.size(); ++i) {
						if (known.contains(book_.places.doors[i].number)) {
							quest.doors.push_back(i);
						}
					}
					findItems(quest, members);
					addRows(quest, known, members);
					nameQuest(quest, known);
					book_.quests.push_back(std::move(quest));
				}
			}

			static bool changesOneOf(const Candidate& candidate, const std::set<uint32_t>& numbers) {
				return std::ranges::any_of(candidate.step.sets, [&](const NumberAssignment& set) { return numbers.contains(set.first); });
			}

			/// The candidates that are steps of the quest with these numbers.
			[[nodiscard]] std::vector<size_t> membersOf(const std::set<uint32_t>& numbers) const {
				std::vector<size_t> members;
				std::vector<size_t> givers;
				std::set<uint32_t> used;
				for (size_t i = 0; i < candidates_.size(); ++i) {
					const Candidate& candidate = candidates_[i];
					if (changesOneOf(candidate, numbers)) {
						members.push_back(i);
						used.insert_range(candidate.uses);
					} else if (candidate.step.sets.empty() && std::ranges::any_of(candidate.asks, [&](uint32_t number) {
								   return numbers.contains(number);
							   })) {
						givers.push_back(i);
					}
				}
				for (bool again = true; again;) {
					again = false;
					for (const size_t giver : givers) {
						const Candidate& candidate = candidates_[giver];
						const bool gives
							= std::ranges::any_of(candidate.step.gives, [&](const ChestItem& item) { return used.contains(item.item); });
						if (gives && !std::ranges::contains(members, giver)) {
							members.push_back(giver);
							used.insert_range(candidate.uses);
							again = true;
						}
					}
				}
				std::ranges::sort(members);
				return members;
			}

			/// The step for a candidate, made when it is first needed.
			uint32_t stepFor(size_t candidate) {
				const auto [known, added] = steps_.try_emplace(candidate, static_cast<uint32_t>(book_.steps.size()));
				if (added) {
					book_.steps.push_back(candidates_[candidate].step);
				}
				return known->second;
			}

			void findItems(Quest& quest, std::span<const size_t> members) const {
				std::set<uint32_t> used;
				for (const size_t member : members) {
					used.insert_range(candidates_[member].uses);
				}
				for (const size_t member : members) {
					for (const ChestItem& item : candidates_[member].step.gives) {
						if (used.contains(item.item)) {
							quest.items.insert(item.item);
						}
					}
				}
			}

			void addRows(Quest& quest, const std::set<uint32_t>& numbers, std::span<const size_t> members) {
				std::map<uint32_t, std::vector<uint32_t>> rows;
				for (const size_t member : members) {
					const uint32_t index = stepFor(member);
					quest.steps.push_back(index);
					rows[rowOf(candidates_[member], numbers)].push_back(index);
					Step& step = book_.steps[index];
					if (std::holds_alternative<ChestRef>(step.from) && !step.door) {
						step.maybe_doors = freeDoors(quest);
					}
				}
				for (const Corrections::Row& wish : corrections_.rows) {
					QuestRow row{.numbers = {}, .steps = {}, .name = wish.name};
					for (const uint32_t number : std::set<uint32_t>(wish.numbers.begin(), wish.numbers.end())) {
						if (auto known = rows.extract(number)) {
							row.numbers.push_back(number);
							row.steps.append_range(known.mapped());
						}
					}
					if (!row.steps.empty()) {
						std::ranges::sort(row.steps);
						quest.rows.push_back(std::move(row));
					}
				}
				for (auto& [number, steps] : rows) {
					quest.rows.push_back({.numbers = {number}, .steps = std::move(steps), .name = {}});
				}
				std::ranges::sort(quest.rows, {}, [](const QuestRow& row) { return row.numbers.front(); });
			}

			[[nodiscard]] uint32_t rowOf(const Candidate& candidate, const std::set<uint32_t>& numbers) const {
				const Step& step = candidate.step;
				if (step.door && numbers.contains(book_.places.doors[*step.door].number)) {
					return book_.places.doors[*step.door].number;
				}
				std::optional<uint32_t> changed;
				for (const auto& [number, value] : step.sets) {
					if (!numbers.contains(number)) {
						continue;
					}
					changed = changed.value_or(number);
					const auto asked = [&](const NumberTest& test) { return test.number == number && test.compare == Compare::Equal; };
					if (std::ranges::any_of(step.needs, asked)) {
						return number;
					}
				}
				if (changed) {
					return *changed;
				}
				for (const std::vector<NumberTest>* tests : {&step.needs, &step.needs_before}) {
					for (const NumberTest& test : *tests) {
						if (numbers.contains(test.number)) {
							return test.number;
						}
					}
				}
				return *std::ranges::find_if(candidate.asks, [&](uint32_t number) { return numbers.contains(number); });
			}

			/// The doors of the quest that guard no chest.
			[[nodiscard]] std::vector<uint32_t> freeDoors(const Quest& quest) const {
				std::vector<uint32_t> free = quest.doors;
				std::erase_if(free, [&](uint32_t door) {
					return std::ranges::any_of(candidates_, [&](const Candidate& candidate) {
						const bool chest = std::holds_alternative<ChestRef>(candidate.step.from);
						return chest && (candidate.step.door == door || std::ranges::any_of(candidate.step.places, [&](const Position& at) {
											 return Touches(at, book_.places.doors[door].at);
										 }));
					});
				});
				return free;
			}

			void nameQuest(Quest& quest, const std::set<uint32_t>& numbers) const {
				const Corrections::QuestName* lowest = nullptr;
				for (const Corrections::QuestName& name : corrections_.quests) {
					if (numbers.contains(name.number) && (!lowest || name.number < lowest->number)) {
						lowest = &name;
					}
				}
				if (lowest) {
					quest.name = lowest->name;
					quest.hidden = lowest->hidden;
				}
			}
		};

	} // namespace

	QuestBook BuildQuestBook(NpcSet npcs, ScriptSet scripts, QuestPlaces places, const Corrections& corrections) {
		QuestBook book;
		book.npcs = std::move(npcs);
		book.scripts = std::move(scripts);
		book.places = std::move(places);
		BookBuilder(book, corrections).build();
		return book;
	}

	const Quest* QuestOf(const QuestBook& book, uint32_t number) {
		const auto quest = std::ranges::find_if(book.quests, [&](const Quest& one) { return std::ranges::contains(one.numbers, number); });
		return quest == book.quests.end() ? nullptr : &*quest;
	}

	std::vector<uint32_t> StepsThatSet(const QuestBook& book, uint32_t number, int64_t value) {
		std::vector<uint32_t> certain;
		std::vector<uint32_t> possible;
		for (uint32_t i = 0; i < book.steps.size(); ++i) {
			for (const auto& [set, to] : book.steps[i].sets) {
				if (set == number && (!to || to == value)) {
					(to ? certain : possible).push_back(i);
				}
			}
		}
		return certain.empty() ? possible : certain;
	}

} // namespace rme::quest
