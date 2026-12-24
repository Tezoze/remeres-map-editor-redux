//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/npc_links.h"

#include "quest/npc_answer.h"

#include <algorithm>
#include <iterator>
#include <map>
#include <optional>
#include <ranges>
#include <utility>

namespace rme::quest {

	namespace {

		std::optional<int64_t> literal(const Expr& expr) {
			return expr.kind == Expr::Kind::Literal ? std::optional(expr.first) : std::nullopt;
		}

		bool isTopic(const Expr& expr) {
			return expr.kind == Expr::Kind::Session && expr.var == SessionVar::Topic;
		}

		/// The topics a rule asks for with "=".
		std::vector<int64_t> topicsAsked(const NpcRule& rule) {
			std::vector<int64_t> topics;
			for (const Condition& condition : rule.when) {
				if (condition.kind == Condition::Kind::Test && condition.compare == Compare::Equal && isTopic(condition.left)) {
					if (const auto topic = literal(condition.right)) {
						topics.push_back(*topic);
					}
				}
			}
			return topics;
		}

		std::optional<int64_t> topicSet(const std::vector<const NpcAction*>& actions) {
			std::optional<int64_t> topic;
			for (const NpcAction* action : actions) {
				if (action->kind == NpcAction::Kind::Set && action->var == SessionVar::Topic) {
					topic = literal(action->value);
				}
			}
			return topic;
		}

		/// Works out the facts of all rules of one NPC together.
		class RuleFactsFinder {
		public:
			explicit RuleFactsFinder(const NpcScript& npc) : npc_(npc), facts_(npc.rules.size()) {
				for (uint32_t i = 0; i < npc.rules.size(); ++i) {
					rules_.push_back({.actions = EffectiveActions(npc, i), .topics = topicsAsked(npc.rules[i]), .next = std::nullopt});
					rules_.back().next = topicSet(rules_.back().actions);
				}
			}

			std::vector<RuleFacts> find() {
				for (size_t i = 0; i < facts_.size(); ++i) {
					readNumbers(npc_.rules[i], rules_[i], facts_[i]);
				}
				followAsks();
				followNeeds();
				const Types types = findTypes();
				for (size_t i = 0; i < facts_.size(); ++i) {
					readItems(npc_.rules[i], rules_[i], typesFor(types, rules_[i]), facts_[i]);
				}
				return std::move(facts_);
			}

		private:
			struct Rule {
				std::vector<const NpcAction*> actions;
				std::vector<int64_t> topics;
				/// The topic it sets.
				std::optional<int64_t> next;
			};
			/// The values the conversation may hold as `type` when a topic begins.
			using Types = std::map<int64_t, std::set<uint32_t>>;

			const NpcScript& npc_;
			std::vector<Rule> rules_;
			std::vector<RuleFacts> facts_;

			static void readNumbers(const NpcRule& rule, const Rule& links, RuleFacts& facts) {
				for (const Condition& condition : rule.when) {
					facts.certain &= IsReadable(condition);
					facts.greeting |= condition.kind == Condition::Kind::Situation && condition.texts.front() == "address";
					if (condition.kind != Condition::Kind::Test) {
						continue;
					}
					for (const Expr* side : {&condition.left, &condition.right}) {
						VisitExpr(*side, [&](const Expr& expr) {
							if (expr.kind == Expr::Kind::QuestValue) {
								facts.asks.insert(static_cast<uint32_t>(expr.first));
							}
						});
					}
					const auto value = literal(condition.right);
					if (condition.left.kind == Expr::Kind::QuestValue && value) {
						facts.needs.push_back(
							{.number = static_cast<uint32_t>(condition.left.first), .compare = condition.compare, .value = *value}
						);
					}
				}
				for (const NpcAction* action : links.actions) {
					facts.certain &= IsReadable(*action);
					if (action->kind != NpcAction::Kind::SetQuestValue) {
						continue;
					}
					if (const auto number = literal(action->target)) {
						facts.sets.emplace_back(static_cast<uint32_t>(*number), literal(action->value));
					} else {
						facts.certain = false;
					}
				}
			}

			void followAsks() {
				std::map<int64_t, std::set<uint32_t>> at_topic;
				for (bool again = true; again;) {
					again = false;
					for (size_t i = 0; i < facts_.size(); ++i) {
						for (const int64_t topic : rules_[i].topics) {
							facts_[i].asks.insert_range(at_topic[topic]);
						}
						if (rules_[i].next) {
							std::set<uint32_t>& known = at_topic[*rules_[i].next];
							const size_t before = known.size();
							known.insert_range(facts_[i].asks);
							again |= known.size() != before;
						}
					}
				}
			}

			void followNeeds() {
				// What holds when a topic begins, whichever rule set it. No entry: no way there found yet.
				using Holding = std::map<int64_t, std::vector<NumberTest>>;
				Holding at_topic;
				for (bool again = true; again;) {
					Holding next;
					for (size_t i = 0; i < facts_.size(); ++i) {
						const Rule& rule = rules_[i];
						const bool reached = std::ranges::all_of(rule.topics, [&](int64_t topic) { return at_topic.contains(topic); });
						if (!reached) {
							continue;
						}
						facts_[i].needs_before.clear();
						for (const int64_t topic : rule.topics) {
							addOnce(facts_[i].needs_before, at_topic.at(topic));
						}
						if (rule.next) {
							const auto [entry, first] = next.try_emplace(*rule.next, stillTrue(facts_[i]));
							if (!first) {
								std::erase_if(entry->second, [known = stillTrue(facts_[i])](const NumberTest& test) {
									return !std::ranges::contains(known, test);
								});
							}
						}
					}
					// Tests only ever drop out, so this ends. Their order may still change.
					again = !std::ranges::equal(next, at_topic, [](const auto& a, const auto& b) {
						return a.first == b.first && std::ranges::is_permutation(a.second, b.second);
					});
					at_topic = std::move(next);
				}
				for (RuleFacts& facts : facts_) {
					std::erase_if(facts.needs_before, [&](const NumberTest& test) { return std::ranges::contains(facts.needs, test); });
				}
			}

			static void addOnce(std::vector<NumberTest>& to, const std::vector<NumberTest>& tests) {
				std::ranges::copy_if(tests, std::back_inserter(to), [&](const NumberTest& test) {
					return !std::ranges::contains(to, test);
				});
			}

			/// The tests that hold after a rule has run.
			static std::vector<NumberTest> stillTrue(const RuleFacts& facts) {
				std::vector<NumberTest> tests = facts.needs_before;
				addOnce(tests, facts.needs);
				std::erase_if(tests, [&](const NumberTest& test) {
					return std::ranges::contains(facts.sets, test.number, &NumberAssignment::first);
				});
				return tests;
			}

			[[nodiscard]] Types findTypes() const {
				Types types;
				for (bool again = true; again;) {
					again = false;
					for (const Rule& rule : rules_) {
						if (!rule.next) {
							continue;
						}
						std::set<uint32_t> now = typesFor(types, rule);
						for (const NpcAction* action : rule.actions) {
							setType(*action, now);
						}
						std::set<uint32_t>& known = types[*rule.next];
						const size_t before = known.size();
						known.insert_range(now);
						again |= known.size() != before;
					}
				}
				return types;
			}

			static std::set<uint32_t> typesFor(const Types& types, const Rule& rule) {
				std::set<uint32_t> now;
				for (const int64_t topic : rule.topics) {
					if (const auto known = types.find(topic); known != types.end()) {
						now.insert_range(known->second);
					}
				}
				return now;
			}

			static void setType(const NpcAction& action, std::set<uint32_t>& types) {
				if (action.kind == NpcAction::Kind::Set && action.var == SessionVar::Type) {
					types.clear();
					if (const auto type = literal(action.value)) {
						types.insert(static_cast<uint32_t>(*type));
					}
				}
			}

			/// The items an expression may stand for.
			static std::set<uint32_t> itemsOf(const Expr& expr, const std::set<uint32_t>& types) {
				if (const auto item = literal(expr)) {
					return {static_cast<uint32_t>(*item)};
				}
				return expr.kind == Expr::Kind::Session && expr.var == SessionVar::Type ? types : std::set<uint32_t>();
			}

			static void readItems(const NpcRule& rule, const Rule& links, std::set<uint32_t> types, RuleFacts& facts) {
				for (const Condition& condition : rule.when) {
					if (condition.kind != Condition::Kind::Test) {
						continue;
					}
					for (const Expr* side : {&condition.left, &condition.right}) {
						VisitExpr(*side, [&](const Expr& expr) {
							if (expr.kind == Expr::Kind::Count) {
								facts.asks_items.insert_range(itemsOf(expr.parts.front(), types));
							}
						});
					}
					if (condition.left.kind == Expr::Kind::Count) {
						addNeeded(condition.compare, literal(condition.right), itemsOf(condition.left.parts.front(), types), facts);
					}
				}
				for (const NpcAction* action : links.actions) {
					setType(*action, types);
					const bool give = action->kind == NpcAction::Kind::Create;
					if (give || action->kind == NpcAction::Kind::Delete) {
						const int64_t count = std::max<int64_t>(literal(action->value).value_or(1), 1);
						for (const uint32_t item : itemsOf(action->target, types)) {
							(give ? facts.gives : facts.takes).push_back({.item = item, .count = count});
						}
					}
				}
			}

			static void addNeeded(Compare compare, std::optional<int64_t> count, const std::set<uint32_t>& items, RuleFacts& facts) {
				if (compare == Compare::Less || compare == Compare::LessEqual || (compare == Compare::Equal && count == 0)) {
					facts.lacks_items.append_range(items);
					return;
				}
				if (compare == Compare::NotEqual || !count) {
					return;
				}
				const int64_t needed = *count + (compare == Compare::Greater ? 1 : 0);
				for (const uint32_t item : items) {
					if (needed > 0) {
						facts.needs_items.push_back({.item = item, .count = needed});
					}
				}
			}
		};

		/// A test of a value the conversation remembers, other than its topic.
		struct SessionTest {
			SessionVar var;
			Compare compare;
			std::optional<int64_t> value;
		};

		/// Whether the action may make one of the tests true.
		bool mayMeet(const NpcAction& action, const std::vector<SessionTest>& tests) {
			if (action.kind != NpcAction::Kind::Set || action.var == SessionVar::Topic) {
				return false;
			}
			const auto value = literal(action.value);
			return std::ranges::any_of(tests, [&](const SessionTest& test) {
				return test.var == action.var && (!value || !test.value || Holds(*value, test.compare, *test.value));
			});
		}

	} // namespace

	std::vector<RuleFacts> FactsOfRules(const NpcScript& npc) {
		return RuleFactsFinder(npc).find();
	}

	bool IsOtherWording(const NpcScript& npc, uint32_t rule) {
		const std::vector<NpcAction>& actions = npc.rules[rule].actions;
		if (rule == 0 || actions.size() != 1 || actions.front().kind != NpcAction::Kind::RepeatPrevious) {
			return false;
		}
		const auto isNoWord = [](const Condition& condition) { return condition.kind != Condition::Kind::Words; };
		return std::ranges::equal(
			npc.rules[rule].when | std::views::filter(isNoWord),
			npc.rules[rule - 1].when | std::views::filter(isNoWord)
		);
	}

	std::set<uint32_t> RulesOnTheWay(const NpcScript& npc, std::set<uint32_t> rules) {
		std::set<int64_t> topics;
		std::vector<SessionTest> tests;
		const auto want = [&](const NpcRule& rule) {
			topics.insert_range(topicsAsked(rule));
			for (const Condition& condition : rule.when) {
				if (condition.kind == Condition::Kind::Test && condition.left.kind == Expr::Kind::Session && !isTopic(condition.left)) {
					tests.push_back({.var = condition.left.var, .compare = condition.compare, .value = literal(condition.right)});
				}
			}
		};
		for (const uint32_t rule : rules) {
			want(npc.rules[rule]);
		}
		for (bool again = true; again;) {
			again = false;
			for (uint32_t i = 0; i < npc.rules.size(); ++i) {
				if (rules.contains(i)) {
					continue;
				}
				const std::vector<const NpcAction*> actions = EffectiveActions(npc, i);
				const auto topic = topicSet(actions);
				const bool leads = (topic && topics.contains(*topic))
					|| std::ranges::any_of(actions, [&](const NpcAction* action) { return mayMeet(*action, tests); });
				if (leads) {
					rules.insert(i);
					want(npc.rules[i]);
					again = true;
				}
			}
		}
		return rules;
	}

} // namespace rme::quest
