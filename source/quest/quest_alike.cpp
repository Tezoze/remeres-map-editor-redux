//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/quest_alike.h"

#include <algorithm>

namespace rme::quest {

	namespace {

		bool isLiteral(const Expr& expr) {
			return expr.kind == Expr::Kind::Literal;
		}

		bool isNumber(const Expr& expr, int64_t number) {
			return expr.kind == Expr::Kind::QuestValue && expr.first == number;
		}

		/// "the number plus a fixed amount"
		bool countsUp(const Expr& value, int64_t number) {
			if (value.kind != Expr::Kind::Binary || value.op != Operator::Plus || value.parts.size() != 2) {
				return false;
			}
			const Expr& left = value.parts[0];
			const Expr& right = value.parts[1];
			return (isNumber(left, number) && isLiteral(right) && right.first > 0)
				|| (isNumber(right, number) && isLiteral(left) && left.first > 0);
		}

		bool countsFixedItem(const Expr& expr) {
			return expr.kind == Expr::Kind::Count && expr.parts.size() == 1 && isLiteral(expr.parts.front());
		}

	} // namespace

	void AlikeStates::add(const NpcRule& rule) {
		for (const Condition& condition : rule.when) {
			if (condition.kind == Condition::Kind::Test) {
				addTest(condition.left, condition.right);
			}
		}
		for (const NpcAction& action : rule.actions) {
			addAction(action);
		}
	}

	void AlikeStates::add(const Step& step) {
		for (const NumberTest& need : step.needs) {
			compareNumber(need.number, need.value);
		}
		if (step.door) {
			for (const NumberTest& need : step.door->needs) {
				compareNumber(need.number, need.value);
			}
		}
		for (const ChestItem& item : step.needs_items) {
			askForItem(item.item, item.count);
		}
		for (const ChestItem& item : step.takes) {
			items_[item.item].taken += item.count;
		}
	}

	PlayState AlikeStates::alike(PlayState state) const {
		for (auto& [number, value] : state.numbers) {
			if (!exact_numbers_.contains(number)) {
				const auto highest = highest_.find(number);
				value = std::min(value, (highest == highest_.end() ? 0 : highest->second) + 1);
			}
		}
		for (auto& [item, count] : state.items) {
			if (!all_items_exact_ && !exact_items_.contains(item)) {
				const auto use = items_.find(item);
				count = std::min(count, (use == items_.end() ? 0 : use->second.taken + use->second.asked) + 1);
			}
		}
		return state;
	}

	void AlikeStates::addTest(const Expr& left, const Expr& right) {
		const Expr& fixed = isLiteral(left) ? left : right;
		const Expr& other = isLiteral(left) ? right : left;
		if (isLiteral(fixed) && other.kind == Expr::Kind::QuestValue) {
			compareNumber(static_cast<uint32_t>(other.first), fixed.first);
		} else if (isLiteral(fixed) && countsFixedItem(other)) {
			askForItem(static_cast<uint32_t>(other.parts.front().first), fixed.first);
		} else {
			useExactly(left);
			useExactly(right);
		}
	}

	void AlikeStates::addAction(const NpcAction& action) {
		if (action.kind == NpcAction::Kind::SetQuestValue && isLiteral(action.target) && countsUp(action.value, action.target.first)) {
			return;
		}
		useExactly(action.target);
		useExactly(action.value);
		if (action.kind != NpcAction::Kind::Delete) {
			return;
		}
		if (!isLiteral(action.target)) {
			all_items_exact_ = true;
		} else if (const auto item = static_cast<uint32_t>(action.target.first); isLiteral(action.value)) {
			items_[item].taken += action.value.first;
		} else {
			exact_items_.insert(item);
		}
	}

	void AlikeStates::compareNumber(uint32_t number, int64_t value) {
		int64_t& highest = highest_[number];
		highest = std::max(highest, value);
	}

	void AlikeStates::askForItem(uint32_t item, int64_t count) {
		int64_t& asked = items_[item].asked;
		asked = std::max(asked, count);
	}

	void AlikeStates::useExactly(const Expr& expr) {
		VisitExpr(expr, [&](const Expr& part) {
			if (part.kind == Expr::Kind::QuestValue) {
				exact_numbers_.insert(static_cast<uint32_t>(part.first));
			} else if (countsFixedItem(part)) {
				exact_items_.insert(static_cast<uint32_t>(part.parts.front().first));
			} else if (part.kind == Expr::Kind::Count) {
				all_items_exact_ = true;
			}
		});
	}

} // namespace rme::quest
