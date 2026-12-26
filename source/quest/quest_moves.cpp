//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/quest_moves.h"

#include "quest/npc_links.h"
#include "quest/quest_file_steps.h"
#include "quest/quest_values.h"

#include <algorithm>
#include <deque>
#include <format>
#include <optional>
#include <ranges>
#include <span>
#include <string_view>
#include <utility>

namespace rme::quest {

	int64_t ValueOf(uint32_t number, const PlayState& state, const Given& given, int64_t not_set) {
		if (const auto known = state.numbers.find(number); known != state.numbers.end()) {
			return known->second;
		}
		const auto first = given.numbers.find(number);
		return first != given.numbers.end() ? first->second : not_set;
	}

	namespace {

		/// With more results than this, a chance tries only those that can matter.
		constexpr int64_t MOST_RESULTS = 20;
		constexpr size_t MOST_GIVEN = 64;
		/// A conversation can go round for ever. The largest one of the known servers needs 12000 answers, 11 phrases and,
		/// with all others of its quest, 120000 answers.
		constexpr size_t MOST_ANSWERS = 50'000;
		constexpr size_t MOST_ANSWERS_OF_A_QUEST = 1'000'000;
		constexpr size_t MOST_PHRASES = 40;
		/// What nearly every NPC answers to.
		constexpr std::string_view COMMON_GREETING = "hi";

		int64_t countOf(uint32_t item, const PlayState& state) {
			const auto known = state.items.find(item);
			return known == state.items.end() ? 0 : known->second;
		}

		void addItem(PlayState& state, uint32_t item, int64_t count) {
			const int64_t now = std::max<int64_t>(countOf(item, state) + count, 0);
			if (now == 0) {
				state.items.erase(item);
			} else {
				state.items[item] = now;
			}
		}

		/// For a talk, a door or a quest file: a number that was never set is 0.
		bool allHold(const std::vector<NumberTest>& needs, const PlayState& state, const Given& given) {
			return std::ranges::all_of(needs, [&](const NumberTest& need) {
				return Holds(ValueOf(need.number, state, given, NOT_SET_FOR_NPCS), need.compare, need.value);
			});
		}

		std::string lowerCase(std::string text) {
			std::ranges::transform(text, text.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
			return text;
		}

		std::optional<int64_t> literal(const Expr& expr) {
			return expr.kind == Expr::Kind::Literal ? std::optional(expr.first) : std::nullopt;
		}

		/// A value that makes the test true.
		int64_t valueFor(Compare compare, int64_t value) {
			switch (compare) {
				case Compare::Equal:
				case Compare::LessEqual:
				case Compare::GreaterEqual:
					break;
				case Compare::NotEqual:
				case Compare::Greater:
					return value + 1;
				case Compare::Less:
					return value - 1;
			}
			return value;
		}

		void addOnce(auto& list, auto value) {
			if (!std::ranges::contains(list, value)) {
				list.push_back(std::move(value));
			}
		}

		bool isGreeting(const NpcRule& rule) {
			return std::ranges::any_of(rule.when, [](const Condition& condition) {
				return condition.kind == Condition::Kind::Situation && condition.texts.front() == "address";
			});
		}

		bool isTalk(const NpcRule& rule) {
			return std::ranges::none_of(rule.when, [](const Condition& condition) {
				return condition.kind == Condition::Kind::Situation && condition.texts.front() != "default";
			});
		}

		/// What a player says for a rule: the first word of each of its lists, with this number where it wants one.
		std::string phraseOf(const NpcRule& rule, int64_t number) {
			std::string phrase;
			for (const Condition& condition : rule.when) {
				std::string part;
				if (condition.kind == Condition::Kind::Words && !condition.texts.empty()) {
					part = lowerCase(condition.texts.front());
					if (part.ends_with('$')) {
						part.pop_back();
					}
				} else if (condition.kind == Condition::Kind::Capture) {
					part = std::format("{}", number);
				}
				if (!part.empty()) {
					phrase += phrase.empty() ? part : " " + part;
				}
			}
			return phrase;
		}

		/// The phrases for a rule: more than one when it compares the number a player says.
		void addPhrases(const NpcRule& rule, std::vector<std::string>& to) {
			std::vector<int64_t> numbers;
			for (const Condition& condition : rule.when) {
				const auto value = condition.kind == Condition::Kind::Test ? literal(condition.right) : std::nullopt;
				if (value && condition.left.kind == Expr::Kind::Capture) {
					addOnce(numbers, valueFor(condition.compare, *value));
				}
			}
			if (numbers.empty()) {
				numbers.push_back(1);
			}
			for (const int64_t number : numbers) {
				if (std::string phrase = phraseOf(rule, number); !phrase.empty()) {
					addOnce(to, std::move(phrase));
				}
			}
		}

	} // namespace

	/// The conversations with the NPCs of a quest.
	class MoveFinder::Talks {
	public:
		Talks(const QuestBook& book, const Quest& quest, std::stop_token stop) :
			book_(book), quest_(quest), stop_(std::move(stop)), numbers_(quest.numbers.begin(), quest.numbers.end()) {
			std::map<uint32_t, std::map<uint32_t, uint32_t>> steps;
			for (const uint32_t step : quest.steps) {
				if (const auto* answer = std::get_if<AnswerRef>(&book.steps[step].from)) {
					for (const auto& [npc, rule] : answer->at) {
						steps[npc][rule] = step;
					}
				}
			}
			for (auto& [npc, rules] : steps) {
				speakers_.push_back(prepare(book.npcs.npcs[npc], std::move(rules)));
			}
		}

		void find(const PlayState& state, const Given& given, std::vector<Move>& moves) {
			for (size_t i = 0; i < speakers_.size(); ++i) {
				for (const Move& move : movesOf(i, state, given, std::nullopt)) {
					moves.push_back(startingFrom(state, move));
				}
			}
		}

		/// Adds the moves of an open talk that lead to something new.
		void goOn(const OpenTalk& talk, const PlayState& state, const Given& given, std::vector<Move>& moves) {
			for (const Move& known : movesOf(talk.speaker, state, given, talk.session)) {
				Move move = startingFrom(state, known);
				if (!isKnown(move.step, move.after, moves)) {
					move.goes_on = true;
					moves.push_back(std::move(move));
				}
			}
		}

		/// Every rule of these NPCs, also those that are no step.
		void addTo(AlikeStates& states) const {
			for (const Speaker& speaker : speakers_) {
				for (const NpcRule& rule : speaker.npc->rules) {
					states.add(rule);
				}
			}
		}

		[[nodiscard]] bool isComplete() const {
			return complete_;
		}
		[[nodiscard]] bool isExhausted() const {
			return all_answers_ >= MOST_ANSWERS_OF_A_QUEST;
		}

	private:
		struct Speaker {
			const NpcScript* npc = nullptr;
			std::map<uint32_t, uint32_t> steps;
			std::vector<std::string> greetings;
			/// A quest file speaks for the NPC, but its own rules, and so its greeting, cannot be read.
			bool greeting_is_unread = false;
			std::vector<std::string> words;
			/// Every quest number its rules read or change.
			std::set<uint32_t> reads;
			/// Numbers a chance may be compared with.
			std::set<int64_t> compared;
		};

		/// All a conversation depends on.
		struct Key {
			size_t speaker = 0;
			std::vector<int64_t> numbers;
			std::map<uint32_t, int64_t> items;
			PlayerFacts facts;
			/// Of an open talk, else it begins with a greeting.
			std::optional<Session> session;
			auto operator<=>(const Key&) const = default;
		};

		/// A conversation so far.
		struct Talk {
			Session session;
			PlayState state;
			std::vector<std::string> said;
			std::vector<int64_t> chances;
			std::vector<NumberChange> numbers;
			std::vector<ItemChange> items;
			bool certain = true;
			bool ended = false;
		};

		/// What a search of a conversation goes by, and what it found.
		struct Search {
			const Speaker& speaker;
			const Given& given;
			const Talk& start;
			/// The NPC has sent the player away once.
			bool again = false;
			std::vector<Move>& moves;
		};

		const QuestBook& book_;
		const Quest& quest_;
		std::stop_token stop_;
		std::set<uint32_t> numbers_;
		std::vector<Speaker> speakers_;
		/// Tried in this conversation, and in all.
		size_t answers_ = 0;
		size_t all_answers_ = 0;
		bool complete_ = true;
		std::map<Key, std::vector<Move>> known_;

		const std::vector<Move>&
		movesOf(size_t speaker, const PlayState& state, const Given& given, const std::optional<Session>& session) {
			Key key{.speaker = speaker, .numbers = {}, .items = state.items, .facts = given.facts, .session = session};
			for (const uint32_t number : speakers_[speaker].reads) {
				key.numbers.push_back(ValueOf(number, state, given, NOT_SET_FOR_NPCS));
			}
			auto known = known_.find(key);
			if (known == known_.end()) {
				Talk talk;
				talk.state = state;
				std::vector<Move> found;
				answers_ = 0;
				const Search search{.speaker = speakers_[speaker], .given = given, .start = talk, .moves = found};
				if (session) {
					talk.session = *session;
					listen(search, talk);
				} else {
					greet(search);
				}
				known = known_.emplace(std::move(key), std::move(found)).first;
			}
			return known->second;
		}

		/// The same move in a state that differs only in what the conversation does not ask.
		[[nodiscard]] Move startingFrom(const PlayState& state, Move move) const {
			move.after = state;
			for (const NumberChange& change : move.numbers) {
				move.after.numbers[change.number] = change.after;
			}
			for (const ItemChange& change : move.items) {
				if (quest_.items.contains(change.item)) {
					addItem(move.after, change.item, change.count);
				}
			}
			return move;
		}

		static Speaker prepare(const NpcScript& npc, std::map<uint32_t, uint32_t> steps) {
			Speaker speaker;
			speaker.npc = &npc;
			speaker.steps = std::move(steps);
			const auto keys = std::views::keys(speaker.steps);
			for (const uint32_t rule : RulesOnTheWay(npc, std::set<uint32_t>(keys.begin(), keys.end()))) {
				if (isTalk(npc.rules[rule])) {
					addPhrases(npc.rules[rule], speaker.words);
				}
			}
			addOnce(speaker.words, std::string("yes"));
			addOnce(speaker.words, std::string("no"));
			for (const NpcRule& rule : npc.rules) {
				if (isGreeting(rule)) {
					addPhrases(rule, speaker.greetings);
				}
				readRule(rule, speaker);
			}
			speaker.greeting_is_unread = speaker.greetings.empty() && !npc.unreadable.empty()
				&& std::ranges::any_of(npc.rules, [](const NpcRule& rule) { return rule.of_file.has_value(); });
			return speaker;
		}

		static void readRule(const NpcRule& rule, Speaker& speaker) {
			const auto read = [&](const Expr& expr) {
				if (expr.kind == Expr::Kind::QuestValue) {
					speaker.reads.insert(static_cast<uint32_t>(expr.first));
				}
			};
			for (const Condition& condition : rule.when) {
				if (condition.kind != Condition::Kind::Test) {
					continue;
				}
				VisitExpr(condition.left, read);
				VisitExpr(condition.right, read);
				const auto value = literal(condition.right);
				const bool chance = condition.left.kind == Expr::Kind::Random
					|| (condition.left.kind == Expr::Kind::Session && condition.left.var != SessionVar::Topic);
				if (value && chance) {
					speaker.compared.insert({*value - 1, *value, *value + 1});
				}
			}
			for (const NpcAction& action : rule.actions) {
				VisitExpr(action.target, read);
				VisitExpr(action.value, read);
				if (const auto number = literal(action.target); number && action.kind == NpcAction::Kind::SetQuestValue) {
					speaker.reads.insert(static_cast<uint32_t>(*number));
				}
			}
		}

		static std::vector<int64_t> resultsOf(const Speaker& speaker, int64_t low, int64_t high) {
			if (high < low) {
				return {low};
			}
			if (high - low < MOST_RESULTS) {
				return std::ranges::to<std::vector>(std::views::iota(low, high + 1));
			}
			std::set<int64_t> results{low, high};
			for (const int64_t value : speaker.compared) {
				if (value >= low && value <= high) {
					results.insert(value);
				}
			}
			return std::ranges::to<std::vector>(results);
		}

		/// Whether one more answer may be tried.
		bool mayGoOn() {
			if (stop_.stop_requested() || answers_ >= MOST_ANSWERS || isExhausted()) {
				complete_ = false;
				return false;
			}
			++answers_;
			++all_answers_;
			return true;
		}

		/// Says something, with every result of every chance. Calls `next` with the conversation after each answer and its rule.
		void
		say(const Speaker& speaker, const Given& given, const Talk& talk, Situation situation, const std::string& text, const auto& next) {
			std::vector<std::vector<int64_t>> open(1);
			while (!open.empty() && mayGoOn()) {
				std::vector<int64_t> results = std::move(open.back());
				open.pop_back();
				size_t used = 0;
				std::optional<std::pair<int64_t, int64_t>> asked;
				const Unknowns unknowns{
					.chance =
						[&](int64_t low, int64_t high) {
							if (used < results.size()) {
								return results[used++];
							}
							asked = asked.value_or(std::pair(low, high));
							return low;
						},
					.outside_number = [&](uint32_t number) { return ValueOf(number, talk.state, given, NOT_SET_FOR_NPCS); },
				};
				const TalkWorld world{.state = talk.state, .quest_items = quest_.items, .facts = given.facts, .unknowns = unknowns};
				const auto answer = ChooseAnswer(*speaker.npc, situation, text, talk.session, world);
				std::optional<AnswerEffect> effect;
				if (answer && !asked) {
					effect = RunAnswer(*speaker.npc, *answer, talk.session, world);
				}
				if (asked) {
					for (const int64_t result : resultsOf(speaker, asked->first, asked->second) | std::views::reverse) {
						open.push_back(results);
						open.back().push_back(result);
					}
				} else if (effect) {
					Talk after = talk;
					after.said.push_back(text);
					after.chances.append_range(results);
					after.certain &= answer->certain;
					follow(speaker, static_cast<uint32_t>(answer->rule), std::move(*effect), after);
					next(after, static_cast<uint32_t>(answer->rule));
				}
			}
		}

		/// Takes over what an answer did.
		void follow(const Speaker& speaker, uint32_t rule, AnswerEffect effect, Talk& talk) const {
			if (!speaker.steps.contains(rule)) {
				// Items of the quest come from its steps only, or a shop would make them pointless.
				std::erase_if(effect.items, [&](const ItemChange& change) {
					return change.count > 0 && quest_.items.contains(change.item);
				});
				for (auto& [item, count] : effect.state.items) {
					count = std::min(count, countOf(item, talk.state));
				}
				std::erase_if(effect.state.items, [](const auto& item) { return item.second == 0; });
			}
			talk.session = effect.session;
			talk.state = std::move(effect.state);
			talk.numbers.append_range(effect.numbers);
			talk.items.append_range(effect.items);
			talk.ended = effect.ended;
		}

		[[nodiscard]] bool changesQuest(const Talk& before, const Talk& after, const Given& given) const {
			return before.state.items != after.state.items || std::ranges::any_of(numbers_, [&](uint32_t number) {
					   return ValueOf(number, before.state, given, NOT_SET_FOR_NPCS)
						   != ValueOf(number, after.state, given, NOT_SET_FOR_NPCS);
				   });
		}

		/// Greets the NPC and searches the conversation, nearest first.
		void greet(const Search& search) {
			if (search.speaker.greeting_is_unread) {
				Talk begun = search.start;
				begun.said.emplace_back(COMMON_GREETING);
				listen(search, begun);
			}
			for (const std::string& greeting : search.speaker.greetings) {
				std::vector<Talk> begun;
				say(search.speaker, search.given, search.start, Situation::Address, greeting, [&](const Talk& after, uint32_t rule) {
					hear(search, search.start, after, rule, begun);
				});
				for (const Talk& first : begun) {
					listen(search, first);
				}
			}
		}

		/// Searches on from a point of the conversation.
		void listen(const Search& search, const Talk& first) {
			std::set<Session> seen{first.session};
			std::deque<Talk> open{first};
			while (!open.empty()) {
				const Talk talk = std::move(open.front());
				open.pop_front();
				for (const std::string& text : search.speaker.words) {
					std::vector<Talk> heard;
					say(search.speaker, search.given, talk, Situation::Default, text, [&](const Talk& after, uint32_t rule) {
						hear(search, talk, after, rule, heard);
					});
					for (Talk& next : heard) {
						if (!seen.insert(next.session).second) {
							continue;
						}
						if (next.said.size() < MOST_PHRASES) {
							open.push_back(std::move(next));
						} else {
							complete_ = false;
						}
					}
				}
			}
		}

		/// Takes in one answer: a step that changes the quest is a move, anything else may lead on.
		void hear(const Search& search, const Talk& before, const Talk& after, uint32_t rule, std::vector<Talk>& to) {
			const auto step = search.speaker.steps.find(rule);
			if (step != search.speaker.steps.end()) {
				if (changesQuest(before, after, search.given)) {
					addMove(step->second, search.speaker, after, search.moves);
					return;
				}
				if (book_.steps[step->second].counts_always) {
					Talk same = after;
					same.state = before.state;
					addMove(step->second, search.speaker, same, search.moves);
				}
			}
			if (!after.ended) {
				to.push_back(after);
			} else if (!search.again && after.state.numbers != search.start.state.numbers) {
				// Sent away, but something is different now: the player comes back.
				Talk back = after;
				back.session = {};
				back.ended = false;
				greet({.speaker = search.speaker, .given = search.given, .start = back, .again = true, .moves = search.moves});
			}
		}

		static bool isKnown(uint32_t step, const PlayState& after, const std::vector<Move>& moves) {
			return std::ranges::any_of(moves, [&](const Move& move) { return move.step == step && move.after == after; });
		}

		/// Keeps the first way to each result of a step.
		void addMove(uint32_t step, const Speaker& speaker, const Talk& talk, std::vector<Move>& moves) const {
			if (isKnown(step, talk.state, moves)) {
				return;
			}
			Move move;
			move.step = step;
			move.said = talk.said;
			move.chances = talk.chances;
			move.numbers = talk.numbers;
			std::erase_if(move.numbers, [](const NumberChange& change) { return change.before == change.after; });
			move.items = talk.items;
			move.after = talk.state;
			move.certain = talk.certain && book_.steps[step].certain;
			if (!talk.ended) {
				move.talk = OpenTalk{.speaker = static_cast<size_t>(&speaker - speakers_.data()), .session = talk.session};
			}
			moves.push_back(std::move(move));
		}
	};

	MoveFinder::MoveFinder(const QuestBook& book, const Quest& quest, std::stop_token stop) :
		book_(book), quest_(quest), talks_(std::make_unique<Talks>(book, quest, std::move(stop))) {
		talks_->addTo(alike_);
		std::map<uint32_t, std::vector<RuleFacts>> facts;
		for (const uint32_t index : quest.steps) {
			const Step& step = book.steps[index];
			alike_.add(step);
			std::set<uint32_t>& numbers = numbers_[index];
			numbers.insert_range(step.sets | std::views::transform(&NumberAssignment::first));
			numbers.insert_range(step.needs | std::views::transform(&NumberTest::number));
			if (step.door) {
				numbers.insert_range(step.door->needs | std::views::transform(&NumberTest::number));
			}
			if (const auto* file = std::get_if<FileRef>(&step.from)) {
				before_[index] = placesBefore(file->at);
				for (const FilePlace& other : before_[index]) {
					alike_.add(other.step);
					numbers.insert_range(other.step.needs | std::views::transform(&NumberTest::number));
				}
			}
			if (const auto* answer = std::get_if<AnswerRef>(&step.from)) {
				for (const auto& [npc, rule] : answer->at) {
					const auto [known, added] = facts.try_emplace(npc);
					if (added) {
						known->second = FactsOfRules(book.npcs.npcs[npc]);
					}
					numbers.insert_range(known->second[rule].asks);
				}
			}
		}
	}

	MoveFinder::~MoveFinder() = default;

	std::vector<Move> MoveFinder::find(const PlayState& state, const Given& given, const std::optional<OpenTalk>& talk) {
		std::vector<Move> moves;
		talks_->find(state, given, moves);
		for (const uint32_t step : quest_.steps) {
			if (std::holds_alternative<BranchRef>(book_.steps[step].from)) {
				useBranch(step, state, given, moves);
			} else if (std::holds_alternative<ChestRef>(book_.steps[step].from)) {
				openChest(step, state, given, moves);
			} else if (std::holds_alternative<FileRef>(book_.steps[step].from)) {
				useFile(step, state, given, moves);
			}
		}
		if (talk) {
			talks_->goOn(*talk, state, given, moves);
		}
		return moves;
	}

	bool MoveFinder::isComplete() const {
		return talks_->isComplete();
	}

	bool MoveFinder::isExhausted() const {
		return talks_->isExhausted();
	}

	const std::set<uint32_t>& MoveFinder::numbersOf(uint32_t step) const {
		return numbers_.at(step);
	}

	PlayState MoveFinder::alike(PlayState state) const {
		return alike_.alike(std::move(state));
	}

	bool MoveFinder::canBeWalked(uint32_t step) const {
		const Step& one = book_.steps[step];
		if (IsLeftToScript(book_.quest_files, one)) {
			return false;
		}
		return !std::holds_alternative<BranchRef>(one.from)
			|| std::ranges::all_of(one.sets, [](const NumberAssignment& set) { return set.second.has_value(); });
	}

	bool MoveFinder::leavesOnlyAMark(uint32_t step) const {
		const Step& one = book_.steps[step];
		return std::holds_alternative<AnswerRef>(one.from) && !one.sets.empty() && one.gives.empty()
			&& std::ranges::all_of(one.sets, [&](const NumberAssignment& set) {
				   return std::ranges::count_if(numbers_, [&](const auto& entry) { return entry.second.contains(set.first); }) == 1;
			   });
	}

	void MoveFinder::useBranch(uint32_t step, const PlayState& state, const Given& given, std::vector<Move>& moves) const {
		const Step& one = book_.steps[step];
		const ScriptBranch& branch = book_.scripts.branches[std::get<BranchRef>(one.from).branch];
		const bool triggered = branch.triggers.empty() || std::ranges::any_of(branch.triggers, [&](const ScriptTrigger& trigger) {
								   return trigger.kind != ScriptTrigger::Kind::ItemId || hasItem(trigger.id, 1, state);
							   });
		const bool possible = canBeWalked(step) && triggered
			&& std::ranges::all_of(
								  one.needs,
								  [&](const NumberTest& need) {
									  return Holds(ValueOf(need.number, state, given, NOT_SET_FOR_SCRIPTS), need.compare, need.value);
								  }
			)
			&& std::ranges::all_of(one.needs_items, [&](const ChestItem& need) { return hasItem(need.item, need.count, state); });
		if (!possible) {
			return;
		}
		Move move = moveOf(step, state, given, NOT_SET_FOR_SCRIPTS);
		if (move.after != state) {
			moves.push_back(std::move(move));
		}
	}

	bool MoveFinder::hasItem(uint32_t item, int64_t count, const PlayState& state) const {
		return !quest_.items.contains(item) || countOf(item, state) >= count;
	}

	Move MoveFinder::moveOf(uint32_t step, const PlayState& state, const Given& given, int64_t not_set) const {
		const Step& one = book_.steps[step];
		Move move;
		move.step = step;
		move.after = state;
		move.certain = one.isCertain();
		const auto set = [&](uint32_t number, int64_t value) {
			const int64_t before = ValueOf(number, move.after, given, not_set);
			if (before != value) {
				move.numbers.push_back({.number = number, .before = std::max<int64_t>(before, 0), .after = value});
				move.after.numbers[number] = value;
			}
		};
		for (const auto& [number, value] : one.sets) {
			if (value) {
				set(number, *value);
			}
		}
		for (const auto& [number, amount] : one.adds) {
			set(number, std::min(ValueOf(number, move.after, given, NOT_SET_FOR_NPCS) + amount, HIGHEST_QUEST_VALUE));
		}
		const auto change = [&](uint32_t item, int64_t count) {
			move.items.push_back({.item = item, .count = count});
			if (quest_.items.contains(item)) {
				addItem(move.after, item, count);
			}
		};
		for (const ChestItem& item : one.takes) {
			change(item.item, -item.count);
		}
		for (const ChestItem& item : one.gives) {
			change(item.item, item.count);
		}
		return move;
	}

	std::vector<MoveFinder::FilePlace> MoveFinder::placesBefore(const QuestStepRef& at) const {
		const std::vector<QuestFile>& quests = book_.quest_files.quests;
		std::vector<FilePlace> places;
		const auto* own = std::get_if<PlaceStep>(&quests[at.quest].steps[at.step].what);
		for (uint32_t quest = 0; own && quest <= at.quest; ++quest) {
			const size_t end = quest == at.quest ? at.step : quests[quest].steps.size();
			for (uint32_t index = 0; index < end; ++index) {
				const QuestStep& step = quests[quest].steps[index];
				const auto* other = std::get_if<PlaceStep>(&step.what);
				const bool same = other && other->at == own->at && other->item == own->item && other->tool == own->tool
					&& (other->kind == PlaceStep::Kind::Walk) == (own->kind == PlaceStep::Kind::Walk);
				if (same) {
					places.push_back({.place = other, .step = StepAtPlace({.quest = quest, .step = index}, step, *other)});
				}
			}
		}
		return places;
	}

	bool MoveFinder::fits(const PlaceStep& place, const Step& step, const PlayState& state, const Given& given) const {
		return given.facts.level >= place.asks.level.value_or(0) && (given.facts.premium || !place.asks.premium)
			&& allHold(step.needs, state, given)
			&& std::ranges::all_of(step.needs_items, [&](const ChestItem& need) { return hasItem(need.item, need.count, state); });
	}

	void MoveFinder::useFile(uint32_t step, const PlayState& state, const Given& given, std::vector<Move>& moves) const {
		const Step& one = book_.steps[step];
		const QuestStepRef& at = std::get<FileRef>(one.from).at;
		if (const auto* place = std::get_if<PlaceStep>(&book_.quest_files.quests[at.quest].steps[at.step].what)) {
			// Of several steps at one place the first that fits is done.
			const bool taken = std::ranges::any_of(before_.at(step), [&](const FilePlace& other) {
				return fits(*other.place, other.step, state, given);
			});
			if (taken || !fits(*place, one, state, given) || (one.door && !allHold(one.door->needs, state, given))) {
				return;
			}
		} else if (!allHold(one.needs, state, given)) {
			return;
		}
		Move move = moveOf(step, state, given, NOT_SET_FOR_NPCS);
		if (one.counts_always || move.after != state) {
			moves.push_back(std::move(move));
		}
	}

	void MoveFinder::openChest(uint32_t step, const PlayState& state, const Given& given, std::vector<Move>& moves) const {
		const Step& one = book_.steps[step];
		const uint32_t number = one.sets.front().first;
		if (ValueOf(number, state, given, NOT_SET_FOR_SCRIPTS) != NOT_SET_FOR_SCRIPTS) {
			return;
		}
		if (one.door && !allHold(one.door->needs, state, given)) {
			return;
		}
		Move move;
		move.step = step;
		move.after = state;
		move.certain = one.isCertain();
		move.numbers.push_back({.number = number, .before = 0, .after = 1});
		move.after.numbers[number] = 1;
		for (const ChestItem& item : one.gives) {
			move.items.push_back({.item = item.item, .count = item.count});
			if (quest_.items.contains(item.item)) {
				addItem(move.after, item.item, item.count);
			}
		}
		moves.push_back(std::move(move));
	}

	namespace {

		/// Values worth giving, for each number, and the kinds of player worth trying.
		struct Wishes {
			std::map<uint32_t, std::vector<int64_t>> numbers;
			std::vector<PlayerFacts> facts{PlayerFacts()};

			void want(const NumberTest& test, int64_t not_set) {
				if (const int64_t value = valueFor(test.compare, test.value); value != not_set) {
					addOnce(numbers[test.number], value);
				}
			}
		};

		std::vector<PlayerFacts> playersFor(const NpcScript& npc) {
			std::set<std::string> asked;
			for (const NpcRule& rule : npc.rules) {
				for (const Condition& condition : rule.when) {
					if (condition.kind == Condition::Kind::Property) {
						asked.insert(condition.texts.front());
					}
				}
			}
			const auto any = [&](std::initializer_list<const char*> names) {
				return std::ranges::any_of(names, [&](const char* name) { return asked.contains(name); });
			};
			std::vector<Vocation> vocations{Vocation::Knight};
			if (any({"knight", "paladin", "sorcerer", "druid"})) {
				vocations = {Vocation::Knight, Vocation::Paladin, Vocation::Sorcerer, Vocation::Druid};
			}
			std::vector<PlayerFacts> players;
			for (const Vocation vocation : vocations) {
				for (const bool male : any({"male", "female"}) ? std::vector<bool>{true, false} : std::vector<bool>{true}) {
					for (const bool promoted : any({"promoted"}) ? std::vector<bool>{true, false} : std::vector<bool>{true}) {
						PlayerFacts player;
						player.vocation = vocation;
						player.male = male;
						player.promoted = promoted;
						players.push_back(player);
					}
				}
			}
			return players;
		}

		/// Every combination of the values, or no value, and the players. The numbers in `first` change most often.
		void combine(const Wishes& wishes, const std::set<uint32_t>& first, std::vector<Given>& to) {
			std::vector<std::pair<uint32_t, std::vector<int64_t>>> numbers(wishes.numbers.begin(), wishes.numbers.end());
			std::ranges::stable_partition(numbers, [&](const auto& number) { return !first.contains(number.first); });
			std::vector<size_t> chosen(numbers.size(), 0);
			while (to.size() < MOST_GIVEN) {
				for (const PlayerFacts& player : wishes.facts) {
					Given given{.numbers = {}, .facts = player};
					for (size_t i = 0; i < numbers.size(); ++i) {
						if (chosen[i] > 0) {
							given.numbers[numbers[i].first] = numbers[i].second[chosen[i] - 1];
						}
					}
					if (given != Given() && to.size() < MOST_GIVEN) {
						to.push_back(std::move(given));
					}
				}
				size_t at = numbers.size();
				while (at > 0 && ++chosen[at - 1] > numbers[at - 1].second.size()) {
					chosen[--at] = 0;
				}
				if (at == 0) {
					return;
				}
			}
		}

	} // namespace

	std::vector<Given> MoveFinder::givenFor(uint32_t step) const {
		std::set<uint32_t> changed;
		for (const uint32_t other : quest_.steps) {
			changed.insert_range(book_.steps[other].sets | std::views::transform(&NumberAssignment::first));
		}
		const auto isFixed = [&](const NumberTest& test) { return !changed.contains(test.number); };
		const auto holdsFromTheStart = [](const NumberTest& test) { return Holds(NOT_SET_FOR_NPCS, test.compare, test.value); };
		std::vector<Given> given;
		const Step& one = book_.steps[step];
		if (const auto* answer = std::get_if<AnswerRef>(&one.from)) {
			for (const auto& [npc, rule] : answer->at) {
				Wishes wishes;
				const std::vector<RuleFacts> facts = FactsOfRules(book_.npcs.npcs[npc]);
				for (size_t i = 0; i < facts.size(); ++i) {
					const bool of_file = book_.npcs.npcs[npc].rules[i].of_file.has_value();
					for (const NumberTest& test : facts[i].needs | std::views::filter(isFixed)) {
						if (!of_file || !holdsFromTheStart(test)) {
							wishes.want(test, NOT_SET_FOR_NPCS);
						}
					}
				}
				wishes.facts = playersFor(book_.npcs.npcs[npc]);
				combine(wishes, numbersOf(step), given);
			}
			return given;
		}
		Wishes wishes;
		const bool of_file = std::holds_alternative<FileRef>(one.from);
		for (const NumberTest& test : one.needs | std::views::filter(isFixed)) {
			if (!of_file || !holdsFromTheStart(test)) {
				wishes.want(test, of_file ? NOT_SET_FOR_NPCS : NOT_SET_FOR_SCRIPTS);
			}
		}
		if (one.door) {
			for (const NumberTest& test : one.door->needs | std::views::filter(isFixed)) {
				wishes.want(test, NOT_SET_FOR_NPCS);
			}
		}
		combine(wishes, numbersOf(step), given);
		return given;
	}

} // namespace rme::quest
