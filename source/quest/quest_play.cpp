//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/quest_play.h"

#include "quest/quest_values.h"

#include <algorithm>
#include <iterator>
#include <utility>
#include <variant>

namespace rme::quest {

	bool Missing::empty() const {
		return numbers.empty() && items.empty() && too_many.empty() && door.empty() && !door_asks_more && !script;
	}

	QuestPlay::QuestPlay(const QuestBook& book, const Quest& quest, Given given) :
		book_(book), quest_(quest), given_(std::move(given)), finder_(std::make_unique<MoveFinder>(book, quest)) {
		findPossible();
	}

	const std::vector<Move>& QuestPlay::possible() const {
		return possible_;
	}

	bool QuestPlay::isComplete() const {
		return finder_->isComplete();
	}

	void QuestPlay::make(size_t index) {
		const Move& move = possible_[index];
		made_.push_back({.state = std::move(state_), .talk = std::move(talk_), .step = move.step});
		++times_[move.step];
		state_ = move.after;
		talk_ = move.talk;
		findPossible();
	}

	bool QuestPlay::undo() {
		if (made_.empty()) {
			return false;
		}
		Before last = std::move(made_.back());
		made_.pop_back();
		--times_[last.step];
		state_ = std::move(last.state);
		talk_ = std::move(last.talk);
		findPossible();
		return true;
	}

	void QuestPlay::restart() {
		made_.clear();
		times_.clear();
		state_ = {};
		talk_.reset();
		findPossible();
	}

	const PlayState& QuestPlay::state() const {
		return state_;
	}

	const Given& QuestPlay::given() const {
		return given_;
	}

	size_t QuestPlay::movesMade() const {
		return made_.size();
	}

	uint32_t QuestPlay::timesDone(uint32_t step) const {
		const auto times = times_.find(step);
		return times == times_.end() ? 0 : times->second;
	}

	void QuestPlay::findPossible() {
		std::vector<Move> moves = finder_->find(state_, given_, talk_);
		if (finder_->isExhausted()) {
			// Its limits are made for one search, and a game can go on for as long as somebody likes.
			finder_ = std::make_unique<MoveFinder>(book_, quest_);
			moves = finder_->find(state_, given_, talk_);
		}
		possible_.clear();
		for (Move& move : moves) {
			const bool known
				= std::ranges::any_of(possible_, [&](const Move& other) { return other.step == move.step && other.after == move.after; });
			if (!known) {
				possible_.push_back(std::move(move));
			}
		}
	}

	Missing QuestPlay::missingFor(uint32_t index) const {
		const Step& step = book_.steps[index];
		// Of an item that has nothing to do with the quest the player has as many as needed.
		const auto has = [&](uint32_t item, int64_t count) {
			const auto known = state_.items.find(item);
			return !quest_.items.contains(item) || (known != state_.items.end() && known->second >= count);
		};
		Missing missing;
		for (const Need& need : NeedsOf(step)) {
			const int64_t now = ValueOf(need.test.number, state_, given_, need.not_set);
			if (Holds(now, need.test.compare, need.test.value)) {
				continue;
			}
			(need.door ? missing.door : missing.numbers).push_back({.test = need.test, .now = now});
		}
		for (const ChestItem& item : step.needs_items) {
			if (!has(item.item, item.count)) {
				missing.items.push_back(item);
			}
		}
		std::ranges::copy_if(step.lacks_items, std::back_inserter(missing.too_many), [&](uint32_t item) { return has(item, 1); });
		if (const auto* from = std::get_if<BranchRef>(&step.from)) {
			// The item that is used.
			const std::vector<ScriptTrigger>& triggers = book_.scripts.branches[from->branch].triggers;
			const bool triggered = triggers.empty() || std::ranges::any_of(triggers, [&](const ScriptTrigger& trigger) {
									   return trigger.kind != ScriptTrigger::Kind::ItemId || has(trigger.id, 1);
								   });
			if (!triggered && !std::ranges::contains(missing.items, triggers.front().id, &ChestItem::item)) {
				missing.items.push_back({.item = triggers.front().id, .count = 1});
			}
		}
		missing.door_asks_more = step.door && step.door->asks_more;
		missing.script = !step.certain || !finder_->canBeWalked(index);
		return missing;
	}

	std::vector<Given> StartsOf(const QuestWalks& walks) {
		std::vector<Given> starts{Given()};
		for (const Walk& walk : walks.walks) {
			if (!std::ranges::contains(starts, walk.given)) {
				starts.push_back(walk.given);
			}
		}
		return starts;
	}

} // namespace rme::quest
