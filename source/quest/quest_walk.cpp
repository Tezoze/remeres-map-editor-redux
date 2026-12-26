//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/quest_walk.h"

#include "quest/quest_values.h"

#include <algorithm>
#include <iterator>
#include <map>
#include <optional>
#include <ranges>
#include <tuple>
#include <utility>

namespace rme::quest {

	namespace {

		constexpr size_t MOST_MOVES = 500;
		constexpr size_t MOST_WALKS = 300;

		int64_t before(const PlayState& state, const Given& given, uint32_t number) {
			if (const auto known = state.numbers.find(number); known != state.numbers.end()) {
				return known->second;
			}
			const auto first = given.numbers.find(number);
			return first != given.numbers.end() ? first->second : 0;
		}

		/// It takes items of the quest and gives none.
		bool usesUp(const PlayState& before, const PlayState& after) {
			const auto count = [](const PlayState& state, uint32_t item) {
				const auto known = state.items.find(item);
				return known == state.items.end() ? 0 : known->second;
			};
			return before.items != after.items
				&& std::ranges::all_of(after.items, [&](const auto& item) { return item.second <= count(before, item.first); });
		}

		/// Lower comes first.
		using Rank = std::tuple<bool, bool, bool, bool, uint32_t, uint32_t>;

		/// Tries walks until every step is reached or nothing more helps.
		class WalkSearch {
		public:
			WalkSearch(const QuestBook& book, const Quest& quest, std::stop_token stop) :
				quest_(quest), stop_(std::move(stop)), finder_(book, quest, stop_), out_of_reach_(StepsOutOfReach(book, quest)) {}

			QuestWalks search() {
				if (auto first = attempt({}, {})) {
					keep(std::move(*first));
				}
				for (const uint32_t step : stepsToTry()) {
					if (isMissing(step) && !giveFirst(step)) {
						goAnotherWay(step);
					}
				}
				// A walk that was found late may lead to a step that was given up before.
				for (size_t known = 0; known != known_.size() && complete_;) {
					known = known_.size();
					for (const uint32_t step : stepsToTry()) {
						if (isMissing(step)) {
							goAnotherWay(step);
						}
					}
				}
				for (const uint32_t step : quest_.steps) {
					tryOtherResults(step);
				}
				return finish();
			}

		private:
			/// What a walk has: a step, or a step that gives a number this value by chance.
			struct Content {
				uint32_t step = 0;
				uint32_t number = 0;
				std::optional<int64_t> value = std::nullopt;
				/// The step changes nothing, and being possible is enough.
				bool in_passing = false;
				auto operator<=>(const Content&) const = default;
			};

			struct Kept {
				Walk walk;
				Avoid avoid;
				/// What no earlier walk had.
				std::set<Content> news;
			};

			const Quest& quest_;
			std::stop_token stop_;
			MoveFinder finder_;
			/// Looking for a way to these would only use up the attempts.
			std::set<uint32_t> out_of_reach_;
			std::vector<Kept> kept_;
			std::set<Content> known_;
			/// By any kept walk, also one that was dropped later.
			std::map<uint32_t, Move> offered_;
			/// The other ways that did not lead to a step.
			std::set<std::tuple<uint32_t, Given, Avoid>> failed_;
			size_t attempts_ = 0;
			bool complete_ = true;
			/// A walk was stopped. The search still goes on.
			bool walk_was_stopped_ = false;

			[[nodiscard]] bool isKnown(uint32_t step) const {
				return known_.contains({.step = step});
			}

			[[nodiscard]] bool isMissing(uint32_t step) const {
				return finder_.canBeWalked(step) && !isKnown(step) && !known_.contains({.step = step, .in_passing = true});
			}

			/// Those that were never offered come first: they need an attempt more than one that is possible aside from the walks.
			[[nodiscard]] std::vector<uint32_t> stepsToTry() const {
				std::vector<uint32_t> steps = quest_.steps;
				std::erase_if(steps, [&](uint32_t step) { return out_of_reach_.contains(step); });
				std::ranges::stable_partition(steps, [&](uint32_t step) { return !offered_.contains(step); });
				return steps;
			}

			static bool reaches(const Walk& walk, uint32_t step) {
				return walk.in_passing.contains(step) || std::ranges::contains(walk.moves, step, &WalkedMove::step);
			}

			/// Nothing when the search has to stop.
			std::optional<Kept> attempt(const Given& given, const Avoid& avoid) {
				if (attempts_ >= MOST_WALKS || finder_.isExhausted() || stop_.stop_requested()) {
					complete_ = false;
					return std::nullopt;
				}
				++attempts_;
				Kept made{.walk = WalkOnce(finder_, quest_, given, avoid, stop_), .avoid = avoid, .news = {}};
				walk_was_stopped_ |= made.walk.stopped;
				if (stop_.stop_requested()) {
					complete_ = false;
					return std::nullopt;
				}
				return made;
			}

			static std::set<Content> contentOf(const Walk& walk) {
				std::set<Content> content;
				for (const WalkedMove& move : walk.moves) {
					content.insert({.step = move.step});
					if (!move.chances.empty()) {
						for (const NumberChange& change : move.numbers) {
							content.insert({.step = move.step, .number = change.number, .value = change.after});
						}
					}
				}
				for (const uint32_t step : walk.in_passing) {
					content.insert({.step = step, .in_passing = true});
				}
				return content;
			}

			void keep(Kept made) {
				const std::set<Content> content = contentOf(made.walk);
				std::ranges::set_difference(content, known_, std::inserter(made.news, made.news.end()));
				known_.insert_range(content);
				offered_.merge(std::exchange(made.walk.offered, {}));
				// An earlier walk is of no use when this one has everything that was new in it.
				std::erase_if(kept_, [&](const Kept& earlier) { return std::ranges::includes(content, earlier.news); });
				kept_.push_back(std::move(made));
			}

			bool giveFirst(uint32_t step) {
				for (const Given& given : finder_.givenFor(step)) {
					auto made = attempt(given, {});
					if (!made) {
						return false;
					}
					if (reaches(made->walk, step)) {
						keep(std::move(*made));
						return true;
					}
				}
				return false;
			}

			/// Leaves out one earlier move that changed a number the step has to do with.
			void goAnotherWay(uint32_t step) {
				const std::set<uint32_t>& numbers = finder_.numbersOf(step);
				const std::vector<Kept> earlier = kept_;
				for (const Kept& start : earlier) {
					std::vector<Avoid> tries;
					std::set<uint32_t> steps;
					std::set<std::pair<uint32_t, std::vector<int64_t>>> results;
					for (const WalkedMove& move : start.walk.moves) {
						const bool matters = std::ranges::any_of(move.numbers, [&](const NumberChange& change) {
							return numbers.contains(change.number);
						});
						if (matters && steps.insert(move.step).second) {
							tries.push_back(start.avoid);
							tries.back().steps.insert(move.step);
						}
						if (matters && !move.chances.empty() && results.emplace(move.step, move.chances).second) {
							tries.push_back(start.avoid);
							tries.back().results.emplace(move.step, move.chances);
						}
					}
					for (const Avoid& avoid : tries) {
						if (failed_.contains({step, start.walk.given, avoid})) {
							continue;
						}
						auto made = attempt(start.walk.given, avoid);
						if (!made) {
							return;
						}
						if (reaches(made->walk, step)) {
							keep(std::move(*made));
							return;
						}
						failed_.emplace(step, start.walk.given, avoid);
					}
				}
			}

			/// Walks again for every value a chance in this step can give a number.
			void tryOtherResults(uint32_t step) {
				const auto byChance
					= [&](const WalkedMove& move) { return move.step == step && !move.chances.empty() && !move.numbers.empty(); };
				while (complete_) {
					const auto start
						= std::ranges::find_if(kept_, [&](const Kept& one) { return std::ranges::any_of(one.walk.moves, byChance); });
					if (start == kept_.end()) {
						return;
					}
					Avoid avoid = start->avoid;
					for (const Kept& one : kept_) {
						for (const WalkedMove& move : one.walk.moves | std::views::filter(byChance)) {
							avoid.results.emplace(step, move.chances);
						}
					}
					auto made = attempt(start->walk.given, avoid);
					const bool helps = made && std::ranges::any_of(contentOf(made->walk), [&](const Content& content) {
										   return content.step == step && !known_.contains(content);
									   });
					if (!helps) {
						return;
					}
					keep(std::move(*made));
				}
			}

			QuestWalks finish() {
				const auto rank = [](const Kept& one) {
					const bool plain = one.walk.given == Given() && one.avoid.steps.empty() && one.avoid.results.empty();
					return std::pair(!plain, MOST_MOVES - one.walk.moves.size());
				};
				std::ranges::stable_sort(kept_, {}, rank);
				QuestWalks result;
				std::erase_if(offered_, [&](const auto& offer) { return isKnown(offer.first); });
				result.also_possible = std::move(offered_);
				std::ranges::copy_if(quest_.steps, std::back_inserter(result.not_reached), [&](uint32_t step) {
					return isMissing(step) && !result.also_possible.contains(step);
				});
				for (const uint32_t step : result.not_reached) {
					if (out_of_reach_.contains(step)) {
						result.out_of_reach.insert(step);
					}
				}
				result.complete = complete_ && !walk_was_stopped_ && finder_.isComplete();
				for (Kept& one : kept_) {
					if (!result.walks.empty()) {
						const std::vector<WalkedMove>& first = result.walks.front().moves;
						const auto fork = std::ranges::mismatch(one.walk.moves, first, [](const WalkedMove& a, const WalkedMove& b) {
							return a.step == b.step && a.after == b.after;
						});
						one.walk.same_as_first = static_cast<size_t>(fork.in1 - one.walk.moves.begin());
					}
					result.walks.push_back(std::move(one.walk));
				}
				return result;
			}
		};

	} // namespace

	Walk WalkOnce(MoveFinder& finder, const Quest& quest, const Given& given, const Avoid& avoid, std::stop_token stop) {
		std::map<uint32_t, uint32_t> row_of;
		for (uint32_t row = 0; row < quest.rows.size(); ++row) {
			for (const uint32_t step : quest.rows[row].steps) {
				row_of[step] = row;
			}
		}
		const std::set<uint32_t> numbers(quest.numbers.begin(), quest.numbers.end());
		Walk walk{.given = given, .moves = {}, .offered = {}, .in_passing = {}};
		PlayState state;
		std::set<PlayState> seen{state};
		/// For steps that are done again: what is open belongs to it, as asking once more can be the way to another answer.
		std::set<std::pair<PlayState, std::optional<OpenTalk>>> alike{{finder.alike(state), std::nullopt}};
		std::set<uint32_t> done;
		std::optional<uint32_t> last_row;
		std::optional<OpenTalk> talk;
		while (walk.moves.size() < MOST_MOVES && !stop.stop_requested()) {
			std::vector<uint32_t> possible;
			std::optional<std::pair<Rank, Move>> best;
			for (Move& move : finder.find(state, given, talk)) {
				possible.push_back(move.step);
				walk.offered.try_emplace(move.step, move);
				if (move.after == state) {
					walk.in_passing.insert(move.step);
				}
				if (avoid.steps.contains(move.step) || avoid.results.contains({move.step, move.chances}) || seen.contains(move.after)) {
					continue;
				}
				// Like a state it had before, as after one more of a number that nobody looks at any more.
				if (done.contains(move.step) && !usesUp(state, move.after) && alike.contains({finder.alike(move.after), move.talk})) {
					continue;
				}
				const bool moves_on = std::ranges::any_of(move.numbers, [&](const NumberChange& change) {
					return numbers.contains(change.number) && before(state, given, change.number) != change.after;
				});
				const bool new_item
					= std::ranges::any_of(move.after.items, [&](const auto& item) { return !state.items.contains(item.first); });
				if (done.contains(move.step) && !moves_on && !new_item) {
					continue;
				}
				const bool goes_back = std::ranges::any_of(move.numbers, [&](const NumberChange& change) {
					return change.after < before(state, given, change.number);
				});
				const uint32_t lowest
					= move.numbers.empty() ? UINT32_MAX : std::ranges::min(move.numbers, {}, &NumberChange::number).number;
				const Rank rank{
					goes_back,
					finder.leavesOnlyAMark(move.step),
					done.contains(move.step),
					last_row != row_of.at(move.step),
					lowest,
					move.step
				};
				if (!best || rank < best->first) {
					best.emplace(rank, std::move(move));
				}
			}
			if (!best) {
				break;
			}
			std::ranges::sort(possible);
			possible.erase(std::ranges::unique(possible).begin(), possible.end());
			state = best->second.after;
			talk = best->second.talk;
			seen.insert(state);
			alike.emplace(finder.alike(state), talk);
			done.insert(best->second.step);
			last_row = row_of.at(best->second.step);
			walk.moves.push_back({std::move(best->second), std::move(possible)});
		}
		walk.stopped = walk.moves.size() == MOST_MOVES;
		return walk;
	}

	QuestWalks WalkQuest(const QuestBook& book, const Quest& quest, std::stop_token stop) {
		return WalkSearch(book, quest, std::move(stop)).search();
	}

} // namespace rme::quest
