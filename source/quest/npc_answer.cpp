//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/npc_answer.h"

#include <algorithm>
#include <utility>

namespace rme::quest {

	namespace {

		/// Of an item that is no quest item, and of money.
		constexpr int64_t PLENTY = 1'000'000;
		constexpr int64_t HEALTHY_HP = 1000;
		/// The server cuts every number a player says.
		constexpr int64_t LARGEST_SPOKEN_NUMBER = 500;

		bool isDigit(char c) {
			return c >= '0' && c <= '9';
		}

		bool isLetter(char c) {
			return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
		}

		bool isWordPart(char c) {
			return isDigit(c) || isLetter(c);
		}

		bool sameLetter(char a, char b) {
			const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; };
			return lower(a) == lower(b);
		}

		/// Calls `accept` with the start of every word until it returns true.
		std::optional<size_t> findWordStart(std::string_view text, const auto& accept) {
			for (size_t i = 0; i < text.size(); ++i) {
				if (isWordPart(text[i]) && (i == 0 || !isWordPart(text[i - 1])) && accept(i)) {
					return i;
				}
			}
			return std::nullopt;
		}

		int64_t numberAt(std::string_view text, size_t at) {
			int64_t number = 0;
			while (at < text.size() && isDigit(text[at]) && number < LARGEST_SPOKEN_NUMBER) {
				number = number * 10 + (text[at++] - '0');
			}
			return std::min(number, LARGEST_SPOKEN_NUMBER);
		}

		bool compares(int64_t left, Compare compare, int64_t right) {
			switch (compare) {
				case Compare::Equal:
					return left == right;
				case Compare::NotEqual:
					return left != right;
				case Compare::Less:
					return left < right;
				case Compare::LessEqual:
					return left <= right;
				case Compare::Greater:
					return left > right;
				case Compare::GreaterEqual:
					return left >= right;
			}
			return false;
		}

		int64_t& sessionValue(Session& session, SessionVar var) {
			switch (var) {
				case SessionVar::Price:
					return session.price;
				case SessionVar::Amount:
					return session.amount;
				case SessionVar::Type:
					return session.type;
				case SessionVar::Data:
					return session.data;
				case SessionVar::Topic:
					break;
			}
			return session.topic;
		}

		/// Works out expressions. Nothing comes back for what cannot be read.
		class Evaluator {
		public:
			Evaluator(const TalkWorld& world, const PlayState& state, const Session& session, const std::array<int64_t, 2>& captures) :
				world_(world), state_(state), session_(session), captures_(captures) {}

			[[nodiscard]] std::optional<int64_t> value(const Expr& expr) const {
				switch (expr.kind) {
					case Expr::Kind::Literal:
					case Expr::Kind::Discounted:
						return expr.first;
					case Expr::Kind::Session: {
						Session session = session_;
						return sessionValue(session, expr.var);
					}
					case Expr::Kind::Capture:
						return expr.first == 1 || expr.first == 2 ? std::optional(captures_[static_cast<size_t>(expr.first - 1)])
																  : std::nullopt;
					case Expr::Kind::QuestValue:
						return number(static_cast<uint32_t>(expr.first));
					case Expr::Kind::Count:
						return count(expr);
					case Expr::Kind::CountMoney:
						return PLENTY;
					case Expr::Kind::Level:
						return world_.facts.level;
					case Expr::Kind::MagicLevel:
						return world_.facts.magic_level;
					case Expr::Kind::Hp:
						return HEALTHY_HP;
					case Expr::Kind::Random:
						return world_.unknowns.chance(expr.first, expr.second);
					case Expr::Kind::Binary:
						return binary(expr);
					case Expr::Kind::SessionText:
					case Expr::Kind::Burning:
					case Expr::Kind::Poison:
					case Expr::Kind::SpellKnown:
					case Expr::Kind::SpellLevel:
						return 0;
					case Expr::Kind::Unknown:
						break;
				}
				return std::nullopt;
			}

			[[nodiscard]] std::optional<bool> test(const Condition& condition) const {
				const auto left = value(condition.left);
				const auto right = value(condition.right);
				if (!left || !right) {
					return std::nullopt;
				}
				// Of an ordinary item the player has exactly the number asked for.
				if (condition.compare == Compare::Equal && (isPlenty(condition.left) || isPlenty(condition.right))) {
					return true;
				}
				return compares(*left, condition.compare, *right);
			}

			[[nodiscard]] int64_t number(uint32_t number) const {
				const auto known = state_.numbers.find(number);
				return known != state_.numbers.end() ? known->second : world_.unknowns.outside_number(number);
			}

		private:
			const TalkWorld& world_;
			const PlayState& state_;
			const Session& session_;
			const std::array<int64_t, 2>& captures_;

			[[nodiscard]] std::optional<int64_t> count(const Expr& expr) const {
				const auto item = value(expr.parts.front());
				if (!item) {
					return std::nullopt;
				}
				if (!world_.quest_items.contains(static_cast<uint32_t>(*item))) {
					return PLENTY;
				}
				const auto known = state_.items.find(static_cast<uint32_t>(*item));
				return known != state_.items.end() ? known->second : 0;
			}

			[[nodiscard]] bool isPlenty(const Expr& expr) const {
				return expr.kind == Expr::Kind::Count && count(expr) == PLENTY;
			}

			[[nodiscard]] std::optional<int64_t> binary(const Expr& expr) const {
				const auto left = value(expr.parts[0]);
				const auto right = value(expr.parts[1]);
				if (!left || !right) {
					return std::nullopt;
				}
				switch (expr.op) {
					case Operator::Plus:
						return *left + *right;
					case Operator::Minus:
						return *left - *right;
					case Operator::Times:
						return *left * *right;
					case Operator::Compare:
						return compares(*left, expr.compare, *right) ? 1 : 0;
				}
				return std::nullopt;
			}
		};

		bool hasProperty(std::string_view name, Situation situation, const PlayerFacts& facts) {
			static constexpr std::pair<std::string_view, Vocation> VOCATIONS[] = {
				{"knight", Vocation::Knight},
				{"paladin", Vocation::Paladin},
				{"sorcerer", Vocation::Sorcerer},
				{"druid", Vocation::Druid},
			};
			for (const auto& [vocation_name, vocation] : VOCATIONS) {
				if (name == vocation_name) {
					return facts.vocation == vocation;
				}
			}
			if (name == "address") {
				return situation == Situation::Address;
			}
			if (name == "male" || name == "female") {
				return facts.male == (name == "male");
			}
			// The rest ("busy", "vanish", "pvpenforced", "nonpvp", "pzblock") is never true for this player.
			return (name == "premium" && facts.premium) || (name == "promoted" && facts.promoted);
		}

		/// Whether one rule fits what was said.
		class RuleMatch {
		public:
			enum class Result : uint8_t { No, Yes, YesAndSelected };

			std::array<int64_t, 2> captures{-1, -1};
			/// The result only holds if every unreadable condition is met.
			bool guessed = false;

			Result match(const NpcRule& rule, Situation situation, std::string_view text, const Session& session, const TalkWorld& world) {
				const Evaluator evaluator(world, world.state, session, captures);
				size_t at = 0;
				for (const Condition& condition : rule.when) {
					if (condition.kind == Condition::Kind::Select) {
						return Result::YesAndSelected;
					}
					const auto met = meets(condition, situation, text, at, evaluator, world.facts);
					guessed |= !met;
					if (met && !*met) {
						return Result::No;
					}
				}
				return Result::Yes;
			}

		private:
			std::optional<bool> meets(
				const Condition& condition,
				Situation situation,
				std::string_view text,
				size_t& at,
				const Evaluator& evaluator,
				const PlayerFacts& facts
			) {
				switch (condition.kind) {
					case Condition::Kind::Situation:
						return condition.texts.front() == (situation == Situation::Address ? "address" : "default");
					case Condition::Kind::Words:
						return findWords(condition, text, at);
					case Condition::Kind::Capture:
						return capture(condition, text, at);
					case Condition::Kind::Property:
						return hasProperty(condition.texts.front(), situation, facts);
					case Condition::Kind::Test:
						return evaluator.test(condition);
					case Condition::Kind::Select:
					case Condition::Kind::Custom:
					case Condition::Kind::Unknown:
						break;
				}
				return std::nullopt;
			}

			static bool findWords(const Condition& condition, std::string_view text, size_t& at) {
				for (const std::string& pattern : condition.texts) {
					if (const auto found = FindWord(pattern, text.substr(at))) {
						at = std::min(at + *found + pattern.size(), text.size());
						return true;
					}
				}
				return false;
			}

			bool capture(const Condition& condition, std::string_view text, size_t& at) {
				const auto found = FindNumber(condition.slot, text.substr(at));
				if (!found) {
					return false;
				}
				at += *found;
				if (condition.slot <= captures.size()) {
					captures[condition.slot - 1] = numberAt(text, at);
				}
				// The server moves on by one character only.
				++at;
				return true;
			}
		};

		bool isReadable(const Expr& expr) {
			return expr.kind != Expr::Kind::Unknown && std::ranges::all_of(expr.parts, isReadable);
		}

		bool isReadable(const NpcAction& action) {
			using Kind = NpcAction::Kind;
			switch (action.kind) {
				case Kind::Unknown:
					return false;
				case Kind::Other:
					return action.name != "custom";
				case Kind::Set:
				case Kind::CreateMoney:
				case Kind::DeleteMoney:
					return isReadable(action.value);
				case Kind::Create:
				case Kind::Delete:
				case Kind::SetQuestValue:
					return isReadable(action.target) && isReadable(action.value);
				default:
					return true;
			}
		}

		void changeItem(AnswerEffect& effect, const NpcAction& action, const Evaluator& evaluator, const std::set<uint32_t>& quest_items) {
			const auto item = evaluator.value(action.target);
			const auto amount = evaluator.value(action.value);
			if (!item || !amount) {
				return;
			}
			const auto id = static_cast<uint32_t>(*item);
			const int64_t count = std::max<int64_t>(*amount, 1);
			const bool take = action.kind == NpcAction::Kind::Delete;
			if (quest_items.contains(id)) {
				int64_t& has = effect.state.items[id];
				const bool enough = !take || has >= count;
				if (enough) {
					has += take ? -count : count;
				}
				if (has == 0) {
					effect.state.items.erase(id);
				}
				if (!enough) {
					return;
				}
			}
			effect.items.push_back({.item = id, .count = take ? -count : count});
		}

		void runAction(AnswerEffect& effect, const NpcAction& action, const std::array<int64_t, 2>& captures, const TalkWorld& world) {
			const Evaluator evaluator(world, effect.state, effect.session, captures);
			switch (action.kind) {
				case NpcAction::Kind::Say:
					effect.said.push_back(action.text);
					break;
				case NpcAction::Kind::Set:
					if (const auto value = evaluator.value(action.value)) {
						sessionValue(effect.session, action.var) = *value;
					}
					break;
				case NpcAction::Kind::Idle:
					effect.ended = true;
					break;
				case NpcAction::Kind::Create:
				case NpcAction::Kind::Delete:
					changeItem(effect, action, evaluator, world.quest_items);
					break;
				case NpcAction::Kind::SetQuestValue: {
					const auto number = evaluator.value(action.target);
					const auto value = evaluator.value(action.value);
					if (number && value) {
						const auto id = static_cast<uint32_t>(*number);
						effect.numbers.push_back({.number = id, .before = evaluator.number(id), .after = *value});
						effect.state.numbers[id] = *value;
					}
					break;
				}
				default:
					break;
			}
		}

	} // namespace

	std::optional<size_t> FindWord(std::string_view pattern, std::string_view text) {
		const bool whole = pattern.ends_with('$');
		const std::string_view word = whole ? pattern.substr(0, pattern.size() - 1) : pattern;
		if (word.empty()) {
			return std::nullopt;
		}
		return findWordStart(text, [&](size_t at) {
			const std::string_view rest = text.substr(at);
			return rest.size() >= word.size() && std::ranges::equal(word, rest.substr(0, word.size()), sameLetter)
				&& (!whole || rest.size() == word.size() || !isWordPart(rest[word.size()]));
		});
	}

	std::optional<size_t> FindNumber(int nth, std::string_view text) {
		if (nth < 1) {
			return std::nullopt;
		}
		return findWordStart(text, [&](size_t at) {
			size_t end = at;
			while (end < text.size() && isDigit(text[end])) {
				++end;
			}
			const bool number = end > at && (end == text.size() || !isLetter(text[end]));
			return number && --nth == 0;
		});
	}

	std::optional<Answer>
	ChooseAnswer(const NpcScript& npc, Situation situation, std::string_view text, const Session& session, const TalkWorld& world) {
		// Two searches in one pass: unreadable conditions are not met in the first and met in the second. When both pick the
		// same rule, no unreadable condition can change the choice.
		struct Search {
			std::optional<Answer> best;
			size_t conditions = 0;
			bool done = false;

			void offer(const Answer& answer, size_t count, bool selected) {
				if (!done && (selected || !best || count > conditions)) {
					best = answer;
					conditions = count;
					done = selected;
				}
			}
		};
		Search sure;
		Search guess;
		for (size_t i = 0; i < npc.rules.size() && !sure.done; ++i) {
			RuleMatch match;
			const auto result = match.match(npc.rules[i], situation, text, session, world);
			if (result == RuleMatch::Result::No) {
				continue;
			}
			const Answer answer{.rule = i, .captures = match.captures};
			const bool selected = result == RuleMatch::Result::YesAndSelected;
			guess.offer(answer, npc.rules[i].when.size(), selected);
			if (!match.guessed) {
				sure.offer(answer, npc.rules[i].when.size(), selected);
			}
		}
		if (sure.best) {
			sure.best->certain = guess.best->rule == sure.best->rule
				&& std::ranges::all_of(EffectiveActions(npc, sure.best->rule), [](const NpcAction* action) { return isReadable(*action); });
		}
		return sure.best;
	}

	std::vector<const NpcAction*> EffectiveActions(const NpcScript& npc, size_t rule) {
		std::vector<const NpcAction*> actions;
		for (bool again = true; again;) {
			again = false;
			for (const NpcAction& action : npc.rules[rule].actions) {
				if (action.kind == NpcAction::Kind::RepeatPrevious) {
					again = rule > 0;
					break;
				}
				actions.push_back(&action);
			}
			rule -= again ? 1 : 0;
		}
		return actions;
	}

	AnswerEffect RunAnswer(const NpcScript& npc, const Answer& answer, const Session& session, const TalkWorld& world) {
		AnswerEffect effect;
		effect.session = session;
		effect.session.topic = 0;
		effect.state = world.state;
		for (const NpcAction* action : EffectiveActions(npc, answer.rule)) {
			runAction(effect, *action, answer.captures, world);
		}
		return effect;
	}

} // namespace rme::quest
