//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/quest_talk.h"

#include <algorithm>
#include <iterator>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <variant>

namespace rme::quest {

	namespace {

		using ActionKind = NpcAction::Kind;

		void addItems(std::vector<ChestItem>& to, const std::vector<QuestItem>& items, int64_t times) {
			for (const QuestItem& item : items) {
				const int64_t count = std::min(item.count * times, MOST_OF_ONE_ITEM);
				const auto known = std::ranges::find(to, item.id, &ChestItem::item);
				if (known == to.end()) {
					to.push_back({.item = item.id, .count = count});
				} else {
					known->count = std::min(known->count + count, MOST_OF_ONE_ITEM);
				}
				addItems(to, item.inside, count);
			}
		}

		Expr literal(int64_t value) {
			Expr expr;
			expr.kind = Expr::Kind::Literal;
			expr.first = value;
			return expr;
		}

		Expr valueOf(Expr::Kind kind, int64_t first = 0) {
			Expr expr;
			expr.kind = kind;
			expr.first = first;
			return expr;
		}

		/// The value of a quest number plus an amount.
		Expr sumOf(uint32_t number, int64_t amount) {
			Expr sum;
			sum.kind = Expr::Kind::Binary;
			sum.op = Operator::Plus;
			sum.parts = {valueOf(Expr::Kind::QuestValue, number), literal(amount)};
			return sum;
		}

		Condition named(Condition::Kind kind, std::vector<std::string> texts = {}) {
			Condition condition;
			condition.kind = kind;
			condition.texts = std::move(texts);
			return condition;
		}

		Condition test(Expr left, Compare compare, int64_t right) {
			Condition condition;
			condition.kind = Condition::Kind::Test;
			condition.left = std::move(left);
			condition.compare = compare;
			condition.right = literal(right);
			return condition;
		}

		NpcAction action(ActionKind kind, std::string name, Expr target = {}, Expr value = {}) {
			NpcAction action;
			action.kind = kind;
			action.name = std::move(name);
			action.target = std::move(target);
			action.value = std::move(value);
			return action;
		}

		/// What the questions of an answer are called in the talk of its NPC.
		struct Topics {
			std::optional<int64_t> after;
			std::optional<int64_t> asks;
		};

		std::vector<Condition> conditionsOf(const QuestAnswer& answer, const Topics& topics) {
			std::vector<Condition> when{named(Condition::Kind::Situation, {"default"}), named(Condition::Kind::Words, answer.words)};
			if (topics.after) {
				when.push_back(test(valueOf(Expr::Kind::Session), Compare::Equal, *topics.after));
			}
			for (const NumberTest& need : TestsOf(answer.asks.needs)) {
				when.push_back(test(valueOf(Expr::Kind::QuestValue, need.number), need.compare, need.value));
			}
			if (answer.asks.level) {
				when.push_back(test(valueOf(Expr::Kind::Level), Compare::GreaterEqual, *answer.asks.level));
			}
			if (answer.asks.premium) {
				when.push_back(named(Condition::Kind::Property, {"premium"}));
			}
			if (answer.does.takes_money > 0) {
				when.push_back(test(valueOf(Expr::Kind::CountMoney), Compare::GreaterEqual, answer.does.takes_money));
			}
			for (const std::vector<ChestItem>& items : {KeptItems(answer.asks), AllItems(answer.does.takes)}) {
				for (const auto& [item, count] : items) {
					Expr counted = valueOf(Expr::Kind::Count);
					counted.parts.push_back(literal(item));
					when.push_back(test(std::move(counted), Compare::GreaterEqual, count));
				}
			}
			when.push_back(named(Condition::Kind::Select));
			return when;
		}

		/// Taking comes first and a teleport last, as on the server.
		std::vector<NpcAction> actionsOf(const QuestAnswer& answer, const Topics& topics) {
			const QuestDoes& does = answer.does;
			std::vector<NpcAction> actions;
			for (const auto& [item, count] : AllItems(does.takes)) {
				actions.push_back(action(ActionKind::Delete, "delete", literal(item), literal(count)));
			}
			if (does.takes_money > 0) {
				actions.push_back(action(ActionKind::DeleteMoney, "deleteMoney", {}, literal(does.takes_money)));
			}
			for (const auto& [item, count] : AllItems(does.gives)) {
				actions.push_back(action(ActionKind::Create, "create", literal(item), literal(count)));
			}
			if (does.gives_money > 0) {
				actions.push_back(action(ActionKind::CreateMoney, "createMoney", {}, literal(does.gives_money)));
			}
			if (does.gives_experience > 0) {
				actions.push_back(action(ActionKind::Other, "addExperience", {}, literal(does.gives_experience)));
			}
			if (does.gives_outfit) {
				actions.push_back(action(ActionKind::Other, "addOutfit"));
			}
			for (const std::string& text : does.says) {
				actions.push_back(action(ActionKind::Say, "say"));
				actions.back().text = text;
			}
			if (does.effect) {
				actions.push_back(action(ActionKind::Other, "effectOpp", {}, literal(*does.effect)));
			}
			for (const auto& [number, value] : does.sets) {
				actions.push_back(action(ActionKind::SetQuestValue, "setQuestValue", literal(number), literal(value)));
			}
			for (const auto& [number, amount] : does.adds) {
				actions.push_back(action(ActionKind::SetQuestValue, "setQuestValue", literal(number), sumOf(number, amount)));
			}
			if (topics.asks) {
				actions.push_back(action(ActionKind::Set, "set", {}, literal(*topics.asks)));
			}
			if (does.teleport) {
				actions.push_back(action(ActionKind::Teleport, "teleport"));
			}
			if (does.teleport || answer.ends) {
				actions.push_back(action(ActionKind::Idle, "idle"));
			}
			return actions;
		}

		/// The answers of all quests for one NPC.
		class Joiner {
		public:
			/// `first_file` is where the quest files begin in the list of the NPCs.
			explicit Joiner(uint32_t first_file) : first_file_(first_file) {}

			void add(const QuestFile& quest, const QuestAnswerRef& ref, const QuestAnswer& answer) {
				// In the order of the server: it names the question that is answered first.
				Topics topics;
				topics.after = topicOf(ref.at.quest, answer.after);
				topics.asks = topicOf(ref.at.quest, answer.asks_question);
				NpcRule rule;
				rule.where = {.file = first_file_ + quest.file, .place = {.begin = 0, .end = 0, .line = answer.line}};
				rule.when = conditionsOf(answer, topics);
				rule.actions = actionsOf(answer, topics);
				rule.of_file = ref;
				rules_.push_back(std::move(rule));
			}

			void putBefore(std::vector<NpcRule>& own) {
				own.insert(own.begin(), std::make_move_iterator(rules_.begin()), std::make_move_iterator(rules_.end()));
			}

		private:
			uint32_t first_file_;
			std::vector<NpcRule> rules_;
			/// The same name in two files is two questions.
			std::map<std::pair<uint32_t, std::string>, int64_t> questions_;

			std::optional<int64_t> topicOf(uint32_t quest, const std::optional<std::string>& question) {
				if (!question) {
					return std::nullopt;
				}
				const int64_t next = FIRST_QUESTION + static_cast<int64_t>(questions_.size());
				return questions_.try_emplace({quest, *question}, next).first->second;
			}
		};

	} // namespace

	std::vector<ChestItem> AllItems(const std::vector<QuestItem>& items) {
		std::vector<ChestItem> all;
		addItems(all, items, 1);
		return all;
	}

	std::vector<ChestItem> KeptItems(const QuestAsks& asks) {
		std::vector<ChestItem> kept = AllItems(asks.has);
		for (const uint32_t item : asks.wears) {
			if (!std::ranges::contains(kept, item, &ChestItem::item)) {
				kept.push_back({.item = item, .count = 1});
			}
		}
		return kept;
	}

	std::vector<NumberTest> TestsOf(const std::vector<QuestNeed>& needs) {
		std::vector<NumberTest> tests;
		for (const auto& [number, min, max] : needs) {
			if (min == max) {
				tests.push_back({.number = number, .compare = Compare::Equal, .value = min});
				continue;
			}
			if (min > 0) {
				tests.push_back({.number = number, .compare = Compare::GreaterEqual, .value = min});
			}
			if (max < std::numeric_limits<int32_t>::max()) {
				tests.push_back({.number = number, .compare = Compare::LessEqual, .value = max});
			}
		}
		return tests;
	}

	void JoinTalks(NpcSet& npcs, const QuestFileSet& quests) {
		const auto first_file = static_cast<uint32_t>(npcs.files.size());
		npcs.files.append_range(quests.files);
		std::map<uint32_t, Joiner> joiners;
		for (uint32_t quest = 0; quest < quests.quests.size(); ++quest) {
			const QuestFile& file = quests.quests[quest];
			for (uint32_t step = 0; step < file.steps.size(); ++step) {
				const auto* talk = std::get_if<QuestTalk>(&file.steps[step].what);
				// An NPC that cannot be read is no mistake of the quest. A note says that its answers are missing.
				const auto npc = talk ? FindNpc(npcs, talk->npc) : std::nullopt;
				if (!npc) {
					continue;
				}
				Joiner& joiner = joiners.try_emplace(*npc, first_file).first->second;
				for (uint32_t answer = 0; answer < talk->answers.size(); ++answer) {
					joiner.add(file, {.at = {.quest = quest, .step = step}, .answer = answer}, talk->answers[answer]);
				}
			}
		}
		for (auto& [npc, joiner] : joiners) {
			joiner.putBefore(npcs.npcs[npc].rules);
		}
	}

} // namespace rme::quest
