//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/quest_form.h"

#include "quest/answer_titles.h"
#include "quest/npc_dialogue.h"
#include "quest/quest_edits.h"

#include <algorithm>
#include <format>
#include <iterator>
#include <limits>
#include <ranges>
#include <string_view>

namespace rme::quest {

	namespace {

		using Kind = QuestNode::Kind;
		using Money = std::optional<int64_t>;

		/// Of gold and of experience.
		constexpr int64_t MOST_AT_ONCE = std::numeric_limits<int32_t>::max();
		constexpr int64_t HIGHEST_LEVEL = std::numeric_limits<uint16_t>::max();
		constexpr int64_t LAST_EFFECT = std::numeric_limits<uint8_t>::max();

		Money moneyField(int64_t money) {
			return money == 0 ? std::nullopt : Money(money);
		}

		ItemId itemField(uint32_t id) {
			return {.id = id == 0 ? std::nullopt : std::optional(id)};
		}

		FormField field(FieldId id, std::string label, std::string hint, FieldValue value) {
			return {.id = id, .label = std::move(label), .hint = std::move(hint), .value = std::move(value), .largest = 0, .longest = 0};
		}
		FormField numberField(FieldId id, std::string label, std::string hint, Money value, int64_t largest) {
			FormField made = field(id, std::move(label), std::move(hint), value);
			made.largest = largest;
			return made;
		}
		FormField textField(FieldId id, std::string label, std::string hint, FieldValue value, size_t longest) {
			FormField made = field(id, std::move(label), std::move(hint), std::move(value));
			made.longest = longest;
			return made;
		}

		FormField needsField(const std::vector<QuestNeed>& needs) {
			return field(FieldId::Needs, "Quest numbers", "Every number must be in its range. One that was never set is 0", needs);
		}
		FormField setsField(const std::vector<QuestNumberValue>& sets) {
			return field(FieldId::Sets, "Sets", "New values for quest numbers", sets);
		}

		FormField addsField(const std::vector<QuestNumberValue>& adds) {
			return field(FieldId::Adds, "Counts up", "Quest numbers that grow by an amount", adds);
		}

		std::vector<ItemId> itemFields(const std::vector<uint32_t>& ids) {
			std::vector<ItemId> items;
			std::ranges::transform(ids, std::back_inserter(items), itemField);
			return items;
		}

		FormGroup asksGroup(const QuestAsks& asks, const QuestDoes& does) {
			return {
				.title = "Asks for",
				.fields = {
					needsField(asks.needs),
					numberField(FieldId::Level, "Level", "At least this level", asks.level, HIGHEST_LEVEL),
					field(FieldId::Premium, "Premium", "Only with a premium account", asks.premium),
					field(FieldId::Has, "Has", "Items the player must carry, and keeps", asks.has),
					field(
						FieldId::Wears,
						"Wears",
						"Items the player must have on, each in its own slot, and keeps",
						itemFields(asks.wears)
					),
					field(FieldId::Takes, "Takes", "Items the player must carry, and loses", does.takes),
					numberField(
						FieldId::TakesMoney,
						"Takes gold",
						"Gold the player must have, and loses",
						moneyField(does.takes_money),
						MOST_AT_ONCE
					),
				},
			};
		}

		FormGroup doesGroup(const QuestDoes& does, FormField says) {
			return {
				.title = "Does",
				.fields = {
					std::move(says),
					setsField(does.sets),
					addsField(does.adds),
					field(FieldId::Gives, "Gives", "Items for the player", does.gives),
					numberField(FieldId::GivesMoney, "Gives gold", "", moneyField(does.gives_money), MOST_AT_ONCE),
					numberField(
						FieldId::GivesExperience,
						"Gives experience",
						"Experience points for the player",
						moneyField(does.gives_experience),
						MOST_AT_ONCE
					),
					field(
						FieldId::GivesOutfit,
						"Gives outfit",
						"The player gets both, whatever their sex. An addon also gives the outfit",
						does.gives_outfit
					),
					numberField(FieldId::Effect, "Effect", "A magic effect, by its number", does.effect, LAST_EFFECT),
				},
			};
		}

		std::vector<FormGroup> formOf(const QuestAnswer& answer) {
			FormGroup does = doesGroup(
				answer.does,
				textField(
					FieldId::Says,
					"Says",
					"One text after the other. %N is the name of the player, %T the time",
					answer.does.says,
					LONGEST_SPOKEN_TEXT
				)
			);
			return {
				{.title = "The player says",
				 .fields
				 = {field(
						FieldId::Words,
						"Words",
						"One of them must be said. \"ring\" also fits \"rings\", \"ring$\" does not",
						answer.words
					),
					field(FieldId::After, "Answers", "Only as an answer to this question", Question{answer.after})}},
				asksGroup(answer.asks, answer.does),
				std::move(does),
				{.title = "Then",
				 .fields
				 = {field(
						FieldId::Asks,
						"Asks",
						"Opens a question with this name, which other answers can answer",
						answer.asks_question.value_or("")
					),
					field(FieldId::Ends, "Ends the talk", "", answer.ends),
					field(FieldId::Teleport, "Brings to", "Brings the player there and ends the talk", answer.does.teleport)}},
			};
		}

		std::vector<FormGroup> formOf(const std::string& name, const QuestTalk& talk) {
			return {{
				.title = "Talk",
				.fields
				= {field(FieldId::Name, "Name", "What the step is called in this window", name),
				   field(FieldId::Npc, "NPC", "Who the player talks to", talk.npc)},
			}};
		}

		std::vector<FormGroup> formOf(const std::string& name, const ScriptStep& script) {
			return {
				{.title = "A script does this step",
				 .fields
				 = {field(FieldId::Name, "Name", "What the step is called in this window", name),
					field(FieldId::Script, "Script", "Below the data folder, such as scripts/actions/map/rake.lua", script.file)}},
				{.title = "Asks for", .fields = {needsField(script.needs)}},
				{.title = "Does", .fields = {setsField(script.sets)}},
			};
		}

		std::string_view titleOf(PlaceStep::Kind kind) {
			switch (kind) {
				case PlaceStep::Kind::Use:
					return "Use a thing";
				case PlaceStep::Kind::Chest:
					return "Open a chest";
				case PlaceStep::Kind::Door:
					return "Go through a door";
				default:
					return "Step on a tile";
			}
		}

		std::vector<FormGroup> formOf(const std::string& name, const PlaceStep& step) {
			using PlaceKind = PlaceStep::Kind;
			FormGroup where{
				.title = std::string(titleOf(step.kind)),
				.fields = {
					field(FieldId::Name, "Name", "What the step is called in this window", name),
					field(FieldId::At, "Place", "", step.at == Position() ? std::nullopt : std::optional(step.at)),
				},
			};
			if (step.kind != PlaceKind::Walk) {
				const std::string label = step.kind == PlaceKind::Use ? "Thing" : step.kind == PlaceKind::Chest ? "Chest" : "Closed door";
				where.fields.push_back(field(FieldId::Thing, label, "It must lie on this tile itself", itemField(step.item)));
			}
			if (step.kind == PlaceKind::Use) {
				where.fields.push_back(field(
					FieldId::Tool,
					"With",
					"This item is used on the thing. Without one the thing itself is used",
					itemField(step.tool.value_or(0))
				));
			}
			if (step.kind == PlaceKind::Chest) {
				where.fields.push_back(
					field(FieldId::Once, "Once", "The chest opens while this number is 0, and then it is 1", NumberName{step.once})
				);
			}
			FormGroup does = doesGroup(
				step.does,
				textField(
					FieldId::Says,
					"Says",
					"One text for this player",
					step.does.says.empty() ? "" : step.does.says.front(),
					LONGEST_SPOKEN_TEXT
				)
			);
			does.fields.push_back(field(FieldId::Drops, "Drops", "Items that fall on the map", step.does.drops));
			if (step.kind != PlaceKind::Door) {
				does.fields.push_back(field(FieldId::Teleport, "Brings to", "Brings the player there", step.does.teleport));
			}
			const QuestOtherwise otherwise = step.otherwise.value_or(QuestOtherwise());
			return {
				std::move(where),
				asksGroup(step.asks, step.does),
				std::move(does),
				{.title = "When no step here fits",
				 .fields
				 = {textField(FieldId::OtherwiseSays, "Says", "", otherwise.says.value_or(""), LONGEST_SPOKEN_TEXT),
					field(FieldId::OtherwiseTeleport, "Brings to", "", otherwise.teleport)}},
			};
		}

		std::vector<FormGroup> formOf(const QuestLog& log) {
			return {{
				.title = "Quest log",
				.fields = {
					field(
						FieldId::Starts,
						"Listed",
						"From when on the player sees the quest in the log",
						log.starts ? std::vector{*log.starts} : std::vector<QuestNumberValue>()
					),
					field(FieldId::OneCompletes, "Completed", "With any one of its missions", log.one_completes),
				},
			}};
		}

		std::vector<FormGroup> formOf(const QuestMission& mission) {
			return {{
				.title = "Mission",
				.fields
				= {textField(FieldId::Name, "Name", "", mission.name, LONGEST_MISSION_NAME),
				   field(FieldId::Number, "Quest number", "The mission follows this number", NumberName{mission.number}),
				   textField(
					   FieldId::LogTexts,
					   "Texts",
					   "What the log says from each value on. With the last one the mission is completed. {name} shows the value of a "
					   "quest number",
					   mission.texts,
					   LONGEST_LOG_TEXT
				   )},
			}};
		}

		const QuestTalk* talkAt(const QuestFile& quest, uint32_t step) {
			return step < quest.steps.size() ? std::get_if<QuestTalk>(&quest.steps[step].what) : nullptr;
		}

		void setAsksOrDoes(QuestAsks& asks, QuestDoes& does, FieldId id, FieldValue& value) {
			switch (id) {
				case FieldId::Needs:
					asks.needs = std::get<std::vector<QuestNeed>>(std::move(value));
					break;
				case FieldId::Level:
					asks.level = std::get<Money>(value);
					break;
				case FieldId::Premium:
					asks.premium = std::get<bool>(value);
					break;
				case FieldId::Has:
					asks.has = std::get<std::vector<QuestItem>>(std::move(value));
					break;
				case FieldId::Wears:
					asks.wears.clear();
					for (const ItemId& item : std::get<std::vector<ItemId>>(value)) {
						asks.wears.push_back(item.id.value_or(0));
					}
					break;
				case FieldId::Takes:
					does.takes = std::get<std::vector<QuestItem>>(std::move(value));
					break;
				case FieldId::TakesMoney:
					does.takes_money = std::get<Money>(value).value_or(0);
					break;
				case FieldId::Gives:
					does.gives = std::get<std::vector<QuestItem>>(std::move(value));
					break;
				case FieldId::GivesMoney:
					does.gives_money = std::get<Money>(value).value_or(0);
					break;
				case FieldId::GivesExperience:
					does.gives_experience = std::get<Money>(value).value_or(0);
					break;
				case FieldId::GivesOutfit:
					does.gives_outfit = std::get<std::optional<QuestOutfit>>(std::move(value));
					break;
				case FieldId::Drops:
					does.drops = std::get<std::vector<QuestDrop>>(std::move(value));
					break;
				case FieldId::Says:
					if (auto* one = std::get_if<std::string>(&value)) {
						does.says = one->empty() ? std::vector<std::string>() : std::vector{std::move(*one)};
					} else {
						does.says = std::get<std::vector<std::string>>(std::move(value));
					}
					break;
				case FieldId::Effect:
					does.effect = std::get<Money>(value);
					break;
				case FieldId::Sets:
					does.sets = std::get<std::vector<QuestNumberValue>>(std::move(value));
					break;
				case FieldId::Adds:
					does.adds = std::get<std::vector<QuestNumberValue>>(std::move(value));
					break;
				case FieldId::Teleport:
					does.teleport = std::get<std::optional<Position>>(value);
					break;
				default:
					break;
			}
		}

		void setAnswerField(QuestAnswer& answer, FieldId id, FieldValue& value) {
			switch (id) {
				case FieldId::Words:
					answer.words = std::get<std::vector<std::string>>(std::move(value));
					break;
				case FieldId::After:
					answer.after = std::get<Question>(std::move(value)).name;
					break;
				case FieldId::Ends:
					answer.ends = std::get<bool>(value);
					break;
				default:
					setAsksOrDoes(answer.asks, answer.does, id, value);
					break;
			}
		}

		void setPlaceField(PlaceStep& step, FieldId id, FieldValue& value) {
			switch (id) {
				case FieldId::At:
					step.at = std::get<std::optional<Position>>(value).value_or(Position());
					break;
				case FieldId::Thing:
					step.item = std::get<ItemId>(value).id.value_or(0);
					break;
				case FieldId::Tool:
					step.tool = std::get<ItemId>(value).id;
					break;
				case FieldId::Once:
					step.once = std::get<NumberName>(value).number;
					break;
				case FieldId::OtherwiseSays:
				case FieldId::OtherwiseTeleport: {
					QuestOtherwise otherwise = step.otherwise.value_or(QuestOtherwise());
					if (id == FieldId::OtherwiseTeleport) {
						otherwise.teleport = std::get<std::optional<Position>>(value);
					} else {
						auto& text = std::get<std::string>(value);
						otherwise.says = text.empty() ? std::nullopt : std::optional(std::move(text));
					}
					step.otherwise = otherwise == QuestOtherwise() ? std::nullopt : std::optional(std::move(otherwise));
					break;
				}
				default:
					setAsksOrDoes(step.asks, step.does, id, value);
					break;
			}
		}

		void setStepField(QuestStep& step, FieldId id, FieldValue& value) {
			if (id == FieldId::Name) {
				step.name = std::get<std::string>(std::move(value));
			} else if (auto* talk = std::get_if<QuestTalk>(&step.what)) {
				talk->npc = std::get<std::string>(std::move(value));
			} else if (auto* place = std::get_if<PlaceStep>(&step.what)) {
				setPlaceField(*place, id, value);
			} else {
				auto& script = std::get<ScriptStep>(step.what);
				if (id == FieldId::Script) {
					script.file = std::get<std::string>(std::move(value));
				} else if (id == FieldId::Needs) {
					script.needs = std::get<std::vector<QuestNeed>>(std::move(value));
				} else {
					script.sets = std::get<std::vector<QuestNumberValue>>(std::move(value));
				}
			}
		}

		void setMissionField(QuestMission& mission, FieldId id, FieldValue& value) {
			if (id == FieldId::Name) {
				mission.name = std::get<std::string>(std::move(value));
			} else if (id == FieldId::Number) {
				mission.number = std::get<NumberName>(value).number.value_or(0);
			} else {
				mission.texts = std::get<std::map<int64_t, std::string>>(std::move(value));
			}
		}

		template <typename Row>
		std::optional<uint32_t> firstUnused(
			std::span<const QuestNumber> numbers,
			std::span<const Row> rows,
			uint32_t Row::* number,
			std::span<const uint32_t> taken = {}
		) {
			const auto unused = std::ranges::find_if(numbers, [&](const QuestNumber& one) {
				return !std::ranges::contains(rows, one.number, number) && !std::ranges::contains(taken, one.number);
			});
			return unused == numbers.end() ? std::nullopt : std::optional(unused->number);
		}

		std::string nameOr(const std::string& name, std::string_view otherwise) {
			return name.empty() ? std::string(otherwise) : name;
		}

	} // namespace

	std::vector<FormGroup> FormOf(const QuestFile& quest, const QuestNode& node) {
		switch (node.kind) {
			case Kind::Quest:
				return {{
					.title = "Quest",
					.fields
					= {textField(FieldId::Name, "Name", "The quest log shows it too", quest.name, quest.log ? LONGEST_LOG_NAME : 0)},
				}};
			case Kind::Numbers:
				return {};
			case Kind::Step: {
				const QuestStep& step = quest.steps.at(node.index);
				return std::visit([&](const auto& what) { return formOf(step.name, what); }, step.what);
			}
			case Kind::Answer:
				return formOf(std::get<QuestTalk>(quest.steps.at(node.index).what).answers.at(node.answer));
			case Kind::Log:
				return formOf(quest.log.value());
			case Kind::Mission:
				return formOf(quest.log.value().missions.at(node.index));
		}
		return {};
	}

	QuestFile WithField(QuestFile quest, const QuestNode& node, FieldId id, FieldValue value) {
		switch (node.kind) {
			case Kind::Quest:
				quest.name = std::get<std::string>(std::move(value));
				break;
			case Kind::Numbers:
				break;
			case Kind::Step:
				setStepField(quest.steps.at(node.index), id, value);
				break;
			case Kind::Answer:
				if (id == FieldId::Asks) {
					return WithQuestionNamed(std::move(quest), node.index, node.answer, std::get<std::string>(std::move(value)));
				}
				setAnswerField(std::get<QuestTalk>(quest.steps.at(node.index).what).answers.at(node.answer), id, value);
				break;
			case Kind::Log:
				if (id == FieldId::OneCompletes) {
					quest.log.value().one_completes = std::get<bool>(value);
				} else {
					const auto& starts = std::get<std::vector<QuestNumberValue>>(value);
					quest.log.value().starts = starts.empty() ? std::nullopt : std::optional(starts.front());
				}
				break;
			case Kind::Mission:
				setMissionField(quest.log.value().missions.at(node.index), id, value);
				break;
		}
		return quest;
	}

	bool IsTakenWhenFinished(FieldId id) {
		return id == FieldId::Asks;
	}

	std::vector<std::string> QuestionsOf(const QuestFile& quest, uint32_t step) {
		std::vector<std::string> questions;
		const QuestTalk* talk = talkAt(quest, step);
		for (uint32_t i = 0; talk && i < quest.steps.size(); ++i) {
			const QuestTalk* other = talkAt(quest, i);
			if (!other || !SameName(other->npc, talk->npc)) {
				continue;
			}
			for (const QuestAnswer& answer : other->answers) {
				if (answer.asks_question && !std::ranges::contains(questions, *answer.asks_question)) {
					questions.push_back(*answer.asks_question);
				}
			}
		}
		return questions;
	}

	std::optional<uint32_t> FirstUnused(std::span<const QuestNumber> numbers, std::span<const QuestNeed> rows) {
		return firstUnused(numbers, rows, &QuestNeed::number);
	}

	std::optional<uint32_t>
	FirstUnused(std::span<const QuestNumber> numbers, std::span<const QuestNumberValue> rows, std::span<const uint32_t> taken) {
		return firstUnused(numbers, rows, &QuestNumberValue::first, taken);
	}

	std::vector<uint32_t> NumbersTaken(const QuestFile& quest, const QuestNode& node, FieldId id) {
		if (id != FieldId::Sets && id != FieldId::Adds) {
			return {};
		}
		const FieldId other = id == FieldId::Sets ? FieldId::Adds : FieldId::Sets;
		std::vector<uint32_t> taken;
		for (const FormGroup& group : FormOf(quest, node)) {
			for (const FormField& field : group.fields) {
				if (field.id == other) {
					taken.append_range(std::get<std::vector<QuestNumberValue>>(field.value) | std::views::keys);
				} else if (field.id == FieldId::Once) {
					if (const auto own = std::get<NumberName>(field.value).number) {
						taken.push_back(*own);
					}
				}
			}
		}
		return taken;
	}

	std::string DetailsOf(const QuestItem& item) {
		std::string details;
		const auto add = [&](const std::string& one) { details += (details.empty() ? "" : ", ") + one; };
		if (item.key) {
			add(std::format("key {}", *item.key));
		}
		if (item.charges) {
			add(std::format("{} charges", *item.charges));
		}
		if (item.fluid) {
			add(*item.fluid);
		}
		if (item.text) {
			add("a text");
		}
		if (!item.inside.empty()) {
			add(std::format("{} inside", item.inside.size()));
		}
		return details;
	}

	std::string NodeTitle(const QuestFile& quest, const QuestNode& node, const ServerItems& items) {
		switch (node.kind) {
			case Kind::Quest:
				return nameOr(quest.name, "(no name)");
			case Kind::Numbers:
				return "Quest numbers";
			case Kind::Step:
				return nameOr(quest.steps.at(node.index).name, "(no name)");
			case Kind::Answer:
				return AnswerTitle(quest, node.index, node.answer, items);
			case Kind::Log:
				return "Quest log";
			case Kind::Mission:
				return nameOr(quest.log.value().missions.at(node.index).name, "(no name)");
		}
		return {};
	}

} // namespace rme::quest
