//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/quest_edits.h"

#include "quest/log_text.h"
#include "quest/npc_dialogue.h"

#include <algorithm>
#include <format>
#include <functional>
#include <optional>
#include <ranges>
#include <string_view>
#include <utility>
#include <variant>

namespace rme::quest {

	namespace {

		using Kind = QuestNode::Kind;

		template <typename T>
		void insertAt(std::vector<T>& list, uint32_t at, T value) {
			list.insert(list.begin() + std::min<ptrdiff_t>(at, std::ssize(list)), std::move(value));
		}

		uint32_t firstNumber(const QuestFile& quest) {
			return quest.numbers.empty() ? 0 : quest.numbers.front().number;
		}

		/// Calls `visit` with the list that the part stands in, and its index there.
		void withNeighbours(QuestFile& quest, const QuestNode& node, const auto& visit) {
			if (node.kind == Kind::Step && node.index < quest.steps.size()) {
				visit(quest.steps, node.index);
			} else if (node.kind == Kind::Answer && node.index < quest.steps.size()) {
				if (auto* talk = std::get_if<QuestTalk>(&quest.steps[node.index].what); talk && node.answer < talk->answers.size()) {
					visit(talk->answers, node.answer);
				}
			} else if (node.kind == Kind::Mission && quest.log && node.index < quest.log->missions.size()) {
				visit(quest.log->missions, node.index);
			}
		}

		/// Calls `visit` for every use of a quest number, with the step or nullptr for the log.
		void visitNumbers(QuestFile& quest, const std::function<void(uint32_t& number, const QuestStep* step)>& visit) {
			const auto visit_values = [&](std::vector<QuestNumberValue>& values, const QuestStep& step) {
				for (QuestNumberValue& value : values) {
					visit(value.first, &step);
				}
			};
			const auto visit_all = [&](std::vector<QuestNeed>& needs, std::vector<QuestNumberValue>& sets, const QuestStep& step) {
				for (QuestNeed& need : needs) {
					visit(need.number, &step);
				}
				visit_values(sets, step);
			};
			for (QuestStep& step : quest.steps) {
				if (auto* talk = std::get_if<QuestTalk>(&step.what)) {
					for (QuestAnswer& answer : talk->answers) {
						visit_all(answer.asks.needs, answer.does.sets, step);
						visit_values(answer.does.adds, step);
					}
				} else if (auto* place = std::get_if<PlaceStep>(&step.what)) {
					visit_all(place->asks.needs, place->does.sets, step);
					visit_values(place->does.adds, step);
					if (place->once) {
						visit(*place->once, &step);
					}
				} else {
					auto& script = std::get<ScriptStep>(step.what);
					visit_all(script.needs, script.sets, step);
				}
			}
			if (quest.log) {
				if (quest.log->starts) {
					visit(quest.log->starts->first, nullptr);
				}
				for (QuestMission& mission : quest.log->missions) {
					visit(mission.number, nullptr);
				}
			}
		}

		/// In `numbers` or `uses`, or nullptr. For a quest that may be changed, so may the number.
		auto findNumber(auto& quest, const auto& is_wanted) -> decltype(quest.numbers.data()) {
			for (auto* numbers : {&quest.numbers, &quest.uses}) {
				if (const auto found = std::ranges::find_if(*numbers, is_wanted); found != numbers->end()) {
					return &*found;
				}
			}
			return nullptr;
		}

		std::optional<std::string> whyNotThisName(const QuestFile& quest, const std::string& name) {
			if (name.find_first_not_of(" \t") == std::string::npos) {
				return "A number needs a name.";
			}
			if (findNumber(quest, [&](const QuestNumber& one) { return one.name == name; })) {
				return std::format("There is a number \"{}\" already.", name);
			}
			return std::nullopt;
		}

		std::optional<std::string> whyNotThisNumber(const QuestFile& quest, uint32_t number) {
			if (number == 0) {
				return "0 is no quest number.";
			}
			if (const QuestNumber* same = findNumber(quest, [&](const QuestNumber& one) { return one.number == number; })) {
				return std::format("{} is already the number \"{}\".", number, same->name);
			}
			return std::nullopt;
		}

		bool isInLogText(const QuestFile& quest, std::string_view name) {
			return quest.log && std::ranges::any_of(quest.log->missions, [&](const QuestMission& mission) {
					   return std::ranges::any_of(mission.texts | std::views::values, [&](const std::string& text) {
						   return std::ranges::contains(NamesInLogText(text), name);
					   });
				   });
		}

		QuestNumber* entryOf(QuestFile& quest, uint32_t number) {
			return findNumber(quest, [&](const QuestNumber& one) { return one.number == number; });
		}

	} // namespace

	QuestFile WithStep(QuestFile quest, uint32_t at, StepKind kind) {
		QuestStep step;
		if (kind == StepKind::Talk) {
			step.what = QuestTalk{.npc = {}, .answers = {QuestAnswer()}};
		} else if (kind == StepKind::Script) {
			step.what = ScriptStep();
		} else {
			PlaceStep place;
			place.kind = kind == StepKind::Use ? PlaceStep::Kind::Use
				: kind == StepKind::Chest      ? PlaceStep::Kind::Chest
				: kind == StepKind::Door       ? PlaceStep::Kind::Door
											   : PlaceStep::Kind::Walk;
			step.what = std::move(place);
		}
		insertAt(quest.steps, at, std::move(step));
		return quest;
	}

	QuestFile WithAnswer(QuestFile quest, uint32_t step, uint32_t at) {
		insertAt(std::get<QuestTalk>(quest.steps.at(step).what).answers, at, QuestAnswer());
		return quest;
	}

	QuestFile WithLog(QuestFile quest) {
		if (quest.log) {
			return quest;
		}
		quest.log.emplace();
		return WithMission(std::move(quest), 0);
	}

	QuestFile WithMission(QuestFile quest, uint32_t at) {
		QuestMission mission;
		mission.number = firstNumber(quest);
		mission.texts = {{1, ""}};
		insertAt(quest.log.value().missions, at, std::move(mission));
		return quest;
	}

	QuestFile Without(QuestFile quest, const QuestNode& node) {
		if (node.kind == Kind::Log) {
			quest.log.reset();
		}
		withNeighbours(quest, node, [](auto& list, uint32_t at) { list.erase(list.begin() + at); });
		return quest;
	}

	uint32_t CountBeside(const QuestFile& quest, const QuestNode& node) {
		switch (node.kind) {
			case Kind::Step:
				return static_cast<uint32_t>(quest.steps.size());
			case Kind::Answer: {
				const auto* talk = node.index < quest.steps.size() ? std::get_if<QuestTalk>(&quest.steps[node.index].what) : nullptr;
				return talk ? static_cast<uint32_t>(talk->answers.size()) : 0;
			}
			case Kind::Mission:
				return quest.log ? static_cast<uint32_t>(quest.log->missions.size()) : 0;
			default:
				return 0;
		}
	}

	QuestNode PlaceAfterMove(const QuestFile& quest, const QuestNode& node, int by) {
		const int64_t count = CountBeside(quest, node);
		if (count == 0) {
			return node;
		}
		QuestNode moved = node;
		uint32_t& at = node.kind == Kind::Answer ? moved.answer : moved.index;
		at = static_cast<uint32_t>(std::clamp<int64_t>(int64_t{at} + by, 0, count - 1));
		return moved;
	}

	QuestFile Moved(QuestFile quest, const QuestNode& node, int by) {
		const QuestNode moved = PlaceAfterMove(quest, node, by);
		const auto to = static_cast<ptrdiff_t>(node.kind == Kind::Answer ? moved.answer : moved.index);
		withNeighbours(quest, node, [to](auto& list, uint32_t at) {
			const auto from = static_cast<ptrdiff_t>(at);
			if (from < to) {
				std::rotate(list.begin() + from, list.begin() + from + 1, list.begin() + to + 1);
			} else {
				std::rotate(list.begin() + to, list.begin() + from, list.begin() + from + 1);
			}
		});
		return quest;
	}

	QuestNode NearestNode(const QuestFile& quest, const QuestNode& node) {
		switch (node.kind) {
			case Kind::Step:
			case Kind::Answer:
			case Kind::Mission: {
				if (CountBeside(quest, node) > 0) {
					return PlaceAfterMove(quest, node, 0);
				}
				if (node.kind == Kind::Answer) {
					return NearestNode(quest, {.kind = Kind::Step, .index = node.index});
				}
				return node.kind == Kind::Mission && quest.log ? QuestNode{.kind = Kind::Log} : QuestNode();
			}
			case Kind::Log:
				return quest.log ? node : QuestNode();
			default:
				return node;
		}
	}

	Edited WithNumber(QuestFile quest, std::string name, uint32_t number, bool own) {
		auto wrong = whyNotThisName(quest, name);
		if (!wrong) {
			wrong = whyNotThisNumber(quest, number);
		}
		if (wrong) {
			return std::unexpected(std::move(*wrong));
		}
		(own ? quest.numbers : quest.uses).push_back({.line = 0, .name = std::move(name), .number = number});
		return quest;
	}

	Edited WithNumberNamed(QuestFile quest, uint32_t number, std::string name) {
		QuestNumber* entry = entryOf(quest, number);
		if (!entry || entry->name == name) {
			return quest;
		}
		if (auto wrong = whyNotThisName(quest, name)) {
			return std::unexpected(std::move(*wrong));
		}
		if (isInLogText(quest, entry->name)) {
			if (name.contains('}')) {
				return std::unexpected("A name in a text of the log cannot have a \"}\".");
			}
			for (QuestMission& mission : quest.log->missions) {
				for (std::string& text : mission.texts | std::views::values) {
					text = WithNameInLogText(text, entry->name, name);
				}
			}
		}
		entry->name = std::move(name);
		return quest;
	}

	Edited WithNumberChanged(QuestFile quest, uint32_t number, uint32_t to) {
		QuestNumber* entry = entryOf(quest, number);
		if (!entry || number == to) {
			return quest;
		}
		if (auto wrong = whyNotThisNumber(quest, to)) {
			return std::unexpected(std::move(*wrong));
		}
		entry->number = to;
		visitNumbers(quest, [&](uint32_t& used, const QuestStep*) { used = used == number ? to : used; });
		return quest;
	}

	QuestFile WithNumberOwned(QuestFile quest, uint32_t number, bool own) {
		std::vector<QuestNumber>& from = own ? quest.uses : quest.numbers;
		std::vector<QuestNumber>& to = own ? quest.numbers : quest.uses;
		if (const auto entry = std::ranges::find(from, number, &QuestNumber::number); entry != from.end()) {
			to.push_back(std::move(*entry));
			from.erase(entry);
		}
		return quest;
	}

	std::string UnusedNumberName(const QuestFile& quest) {
		std::string name = "state";
		for (uint32_t i = 2; whyNotThisName(quest, name); ++i) {
			name = std::format("state {}", i);
		}
		return name;
	}

	Edited WithoutNumber(QuestFile quest, uint32_t number) {
		const QuestNumber* entry = entryOf(quest, number);
		if (!entry) {
			return quest;
		}
		std::string user;
		visitNumbers(quest, [&](uint32_t used, const QuestStep* step) {
			if (used == number && user.empty()) {
				user = step ? std::format("the step \"{}\"", step->name) : "the quest log";
			}
		});
		if (user.empty() && isInLogText(quest, entry->name)) {
			user = "the quest log";
		}
		if (!user.empty()) {
			return std::unexpected(std::format("\"{}\" is still used in {}.", entry->name, user));
		}
		std::erase_if(quest.numbers, [&](const QuestNumber& one) { return one.number == number; });
		std::erase_if(quest.uses, [&](const QuestNumber& one) { return one.number == number; });
		return quest;
	}

	QuestFile WithQuestionNamed(QuestFile quest, uint32_t step, uint32_t answer, std::string name) {
		auto& talk = std::get<QuestTalk>(quest.steps.at(step).what);
		std::optional<std::string>& question = talk.answers.at(answer).asks_question;
		const std::optional<std::string> old = question;
		question = name.empty() ? std::nullopt : std::optional(name);
		if (!old || name.empty()) {
			return quest;
		}
		std::vector<QuestAnswer*> answers;
		for (QuestStep& other : quest.steps) {
			if (auto* same = std::get_if<QuestTalk>(&other.what); same && SameName(same->npc, talk.npc)) {
				for (QuestAnswer& one : same->answers) {
					answers.push_back(&one);
				}
			}
		}
		if (std::ranges::none_of(answers, [&](const QuestAnswer* one) { return one->asks_question == old; })) {
			for (QuestAnswer* one : answers) {
				if (one->after == old) {
					one->after = name;
				}
			}
		}
		return quest;
	}

} // namespace rme::quest
