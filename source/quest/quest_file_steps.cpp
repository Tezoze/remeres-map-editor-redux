//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/quest_file_steps.h"

#include "quest/quest_talk.h"

#include <algorithm>
#include <ranges>
#include <tuple>
#include <variant>

namespace rme::quest {

	namespace {

		/// Calls `visit` for every step of the kind `What`, in the order of the files.
		template <typename What>
		void visitSteps(const QuestFileSet& quests, const auto& visit) {
			for (const QuestFile& quest : quests.quests) {
				for (const QuestStep& step : quest.steps) {
					if (const auto* what = std::get_if<What>(&step.what)) {
						visit(*what);
					}
				}
			}
		}

		std::vector<NumberAssignment> assignments(const std::vector<QuestNumberValue>& sets) {
			return {sets.begin(), sets.end()};
		}

		bool doesSomething(const QuestAnswer& answer) {
			const QuestDoes& does = answer.does;
			return !does.sets.empty() || !does.gives.empty() || !does.takes.empty() || does.teleport || does.takes_money > 0
				|| does.gives_money > 0 || does.gives_experience > 0 || does.gives_outfit || !does.adds.empty();
		}

		/// The item that is all an answer takes and asks for, apart from quest numbers.
		std::optional<uint32_t> onlyItemTaken(const QuestAnswer& answer) {
			const std::vector<ChestItem> taken = AllItems(answer.does.takes);
			const bool more = answer.does.takes_money > 0 || answer.asks.level || answer.asks.premium || !KeptItems(answer.asks).empty();
			return more || taken.size() != 1 ? std::nullopt : std::optional(taken.front().item);
		}

		bool asksForMoreThanNumbers(const PlaceStep& door) {
			return door.asks.level || door.asks.premium || !KeptItems(door.asks).empty() || !door.does.takes.empty()
				|| door.does.takes_money > 0;
		}

	} // namespace

	std::map<uint32_t, uint32_t> OwnersOfNumbers(const QuestFileSet& quests) {
		std::map<uint32_t, uint32_t> owners;
		for (uint32_t quest = 0; quest < quests.quests.size(); ++quest) {
			for (const QuestNumber& number : quests.quests[quest].numbers) {
				owners.emplace(number.number, quest);
			}
		}
		for (uint32_t quest = 0; quest < quests.quests.size(); ++quest) {
			if (const auto& log = quests.quests[quest].log) {
				for (const QuestMission& mission : log->missions) {
					owners.emplace(mission.number, quest);
				}
			}
		}
		return owners;
	}

	std::string NameOfNumber(const QuestFile& quest, uint32_t number) {
		if (quest.log) {
			const QuestMission* longest = nullptr;
			for (const QuestMission& mission : quest.log->missions) {
				if (mission.number == number && (!longest || mission.texts.size() > longest->texts.size())) {
					longest = &mission;
				}
			}
			if (longest) {
				return longest->name;
			}
		}
		const auto known = std::ranges::find(quest.numbers, number, &QuestNumber::number);
		return known == quest.numbers.end() ? std::string() : known->name;
	}

	Step StepAtPlace(const QuestStepRef& at, const QuestStep& step, const PlaceStep& place) {
		Step made;
		made.from = FileRef{at};
		made.title = step.name;
		made.counts_always = true;
		made.needs = TestsOf(place.asks.needs);
		made.sets = assignments(place.does.sets);
		made.adds = place.does.adds;
		for (const uint32_t number : made.adds | std::views::keys) {
			made.sets.emplace_back(number, std::nullopt);
		}
		if (place.once) {
			made.needs.push_back({.number = *place.once, .compare = Compare::Equal, .value = 0});
			made.sets.emplace_back(*place.once, 1);
		}
		if (place.tool) {
			made.needs_items.push_back({.item = *place.tool, .count = 1});
		}
		made.takes = AllItems(place.does.takes);
		made.needs_items.append_range(KeptItems(place.asks));
		made.needs_items.append_range(made.takes);
		std::vector<QuestItem> given = place.does.gives;
		given.append_range(place.does.drops | std::views::transform(&QuestDrop::item));
		made.gives = AllItems(given);
		made.places = {place.at};
		return made;
	}

	Step StepOfScript(const QuestStepRef& at, const QuestStep& step, const ScriptStep& script) {
		Step made;
		made.from = FileRef{at};
		made.title = step.name;
		made.needs = TestsOf(script.needs);
		made.sets = assignments(script.sets);
		return made;
	}

	std::vector<std::string> NpcsOfScript(const NpcSet& npcs, const ScriptStep& script) {
		const std::string path = ScriptPath(script);
		std::vector<std::string> names;
		for (const NpcScript& npc : npcs.npcs) {
			const bool known = std::ranges::any_of(names, [&](const std::string& name) { return SameName(name, npc.name); });
			if (!known && npcs.files[npc.file].relative == path) {
				names.push_back(npc.name);
			}
		}
		return names;
	}

	std::vector<StepDestination> DestinationsOf(const QuestBook& book, uint32_t index) {
		const Step& step = book.steps[index];
		std::vector<StepDestination> destinations;
		const auto add = [&](const std::optional<Position>& to, bool otherwise) {
			if (to) {
				destinations.push_back({.at = *to, .otherwise = otherwise});
			}
		};
		if (const auto* from = std::get_if<AnswerRef>(&step.from)) {
			const auto& [npc, rule] = from->at.front();
			if (const std::optional<QuestAnswerRef>& answer = book.npcs.npcs[npc].rules[rule].of_file) {
				const QuestStep& written = book.quest_files.quests[answer->at.quest].steps[answer->at.step];
				add(std::get<QuestTalk>(written.what).answers[answer->answer].does.teleport, false);
			}
		} else if (const auto* file = std::get_if<FileRef>(&step.from)) {
			const QuestStep& written = book.quest_files.quests[file->at.quest].steps[file->at.step];
			if (const auto* place = std::get_if<PlaceStep>(&written.what)) {
				add(place->does.teleport, false);
				add(place->otherwise ? place->otherwise->teleport : std::nullopt, true);
			}
		}
		return destinations;
	}

	bool IsLeftToScript(const QuestFileSet& quests, const Step& step) {
		const auto* file = std::get_if<FileRef>(&step.from);
		return file && step.sets.empty() && std::holds_alternative<ScriptStep>(quests.quests[file->at.quest].steps[file->at.step].what);
	}

	std::vector<uint32_t> AnswersThatCount(const QuestTalk& talk) {
		std::vector<uint32_t> answers;
		for (uint32_t i = 0; i < talk.answers.size(); ++i) {
			if (doesSomething(talk.answers[i])) {
				answers.push_back(i);
			}
		}
		if (answers.empty() && !talk.answers.empty()) {
			answers.push_back(0);
		}
		return answers;
	}

	std::optional<uint32_t> LostItem(const QuestFile& quest, const QuestAnswerRef& answer) {
		const auto& talk = std::get<QuestTalk>(quest.steps[answer.at.step].what);
		const QuestAnswer& one = talk.answers[answer.answer];
		const auto same_question = [&](const QuestAnswer& other) {
			return std::tie(other.words, other.after, other.asks.needs) == std::tie(one.words, one.after, one.asks.needs);
		};
		for (uint32_t step = 0; step <= answer.at.step; ++step) {
			const auto* other = std::get_if<QuestTalk>(&quest.steps[step].what);
			if (!other || !SameName(other->npc, talk.npc)) {
				continue;
			}
			const size_t end = step == answer.at.step ? answer.answer : other->answers.size();
			for (const QuestAnswer& before : other->answers | std::views::take(end) | std::views::filter(same_question)) {
				if (const auto item = onlyItemTaken(before)) {
					return item;
				}
			}
		}
		return std::nullopt;
	}

	std::optional<StepDoor> DoorOfFile(const QuestFileSet& quests, const std::vector<Position>& chest, uint32_t chest_number) {
		std::vector<const PlaceStep*> ways;
		visitSteps<PlaceStep>(quests, [&](const PlaceStep& place) {
			const bool touches = std::ranges::any_of(chest, [&](const Position& at) { return Touches(at, place.at); });
			const bool way_out = std::ranges::contains(place.asks.needs, chest_number, &QuestNeed::number);
			// The steps of one door. Another door beside it is as good as the first.
			if (place.kind == PlaceStep::Kind::Door && touches && !way_out && (ways.empty() || ways.front()->at == place.at)) {
				ways.push_back(&place);
			}
		});
		if (ways.empty()) {
			return std::nullopt;
		}
		if (ways.size() > 1 || asksForMoreThanNumbers(*ways.front())) {
			return StepDoor{.needs = {}, .on_map = std::nullopt, .asks_more = true};
		}
		std::vector<NumberTest> needs = TestsOf(ways.front()->asks.needs);
		// It lets everybody in.
		if (needs.empty()) {
			return std::nullopt;
		}
		return StepDoor{.needs = std::move(needs), .on_map = std::nullopt, .asks_more = false};
	}

	bool IsDeclared(const QuestFileSet& quests, const std::string& script, const ScriptBranch& branch) {
		bool declared = false;
		visitSteps<ScriptStep>(quests, [&](const ScriptStep& step) {
			const auto is_said = [&](const NumberAssignment& set) {
				return std::ranges::any_of(step.sets, [&](const QuestNumberValue& said) {
					return said.first == set.first && (!set.second || said.second == *set.second);
				});
			};
			declared |= !branch.sets.empty() && ScriptPath(step) == script && std::ranges::all_of(branch.sets, is_said);
		});
		return declared;
	}

	void RemoveOwned(QuestPlaces& places, const QuestFileSet& quests) {
		visitSteps<PlaceStep>(quests, [&](const PlaceStep& place) {
			if (place.kind == PlaceStep::Kind::Door) {
				std::erase_if(places.doors, [&](const QuestPlaces::Door& door) { return door.at == place.at; });
			}
			if (place.kind == PlaceStep::Kind::Door || place.kind == PlaceStep::Kind::Chest) {
				std::erase_if(places.marked, [&](const QuestPlaces::Marked& marked) {
					return marked.at == place.at && marked.item == place.item;
				});
			}
		});
	}

} // namespace rme::quest
