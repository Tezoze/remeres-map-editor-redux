//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/script_condition.h"

#include <algorithm>
#include <array>
#include <string_view>
#include <utility>

namespace rme::quest {

	namespace {

		using Tokens = std::span<const LuaToken>;

		/// Something with methods, such as "creature:getPlayer()".
		bool isReceiver(Tokens tokens) {
			return !tokens.empty() && std::ranges::all_of(tokens, [](const LuaToken& token) {
				const bool name = token.kind == LuaToken::Kind::Name && token.text != "and" && token.text != "or" && token.text != "not";
				return name || IsCode(token, ".") || IsCode(token, ":") || IsCode(token, "(") || IsCode(token, ")");
			});
		}

		std::optional<Compare> comparison(const LuaToken& token) {
			static constexpr std::array<std::pair<std::string_view, Compare>, 6> SYMBOLS{{
				{"==", Compare::Equal},
				{"~=", Compare::NotEqual},
				{"<", Compare::Less},
				{"<=", Compare::LessEqual},
				{">", Compare::Greater},
				{">=", Compare::GreaterEqual},
			}};
			const auto found = std::ranges::find_if(SYMBOLS, [&](const auto& symbol) { return IsCode(token, symbol.first); });
			return found == SYMBOLS.end() ? std::nullopt : std::optional(found->second);
		}

		/// The parts between the top "and"s. Nothing when there is an "or" among them.
		std::optional<std::vector<Tokens>> partsOf(Tokens tokens) {
			std::vector<Tokens> parts;
			size_t begin = 0;
			int depth = 0;
			for (size_t i = 0; i < tokens.size(); ++i) {
				if (IsCode(tokens[i], "(") || IsCode(tokens[i], "{") || IsCode(tokens[i], "[")) {
					++depth;
				} else if (IsCode(tokens[i], ")") || IsCode(tokens[i], "}") || IsCode(tokens[i], "]")) {
					--depth;
				} else if (depth == 0 && IsCode(tokens[i], "or")) {
					return std::nullopt;
				} else if (depth == 0 && IsCode(tokens[i], "and")) {
					parts.push_back(tokens.subspan(begin, i - begin));
					begin = i + 1;
				}
			}
			parts.push_back(tokens.subspan(begin));
			return parts;
		}

		/// `… COMPARE number` at the end of a part.
		struct Test {
			Tokens left;
			Compare compare;
			int64_t value;
		};

		std::optional<Test> testOf(Tokens part) {
			if (part.size() < 3) {
				return std::nullopt;
			}
			size_t at = part.size() - 1;
			const auto number = IntegerOf(part[at]);
			if (!number) {
				return std::nullopt;
			}
			at -= IsCode(part[at - 1], "-") ? 1 : 0;
			const auto compare = at > 0 ? comparison(part[at - 1]) : std::nullopt;
			if (!compare) {
				return std::nullopt;
			}
			const bool negative = IsCode(part[at], "-");
			return Test{.left = part.first(at - 1), .compare = *compare, .value = negative ? -*number : *number};
		}

		/// The number in `RECEIVER:method(N)` that fills all of `tokens`.
		std::optional<uint32_t> methodArgument(Tokens tokens, std::string_view method) {
			if (tokens.size() < 6) {
				return std::nullopt;
			}
			const size_t at = tokens.size() - 5;
			const auto number = IntegerOf(tokens[tokens.size() - 2]);
			// The quest values and items of another player are not those of this one.
			const bool fits
				= Follows(tokens, at, {":", method, "("}) && IsCode(tokens.back(), ")") && number && !IsCode(tokens.front(), "target");
			return fits && isReceiver(tokens.first(at)) ? std::optional(static_cast<uint32_t>(*number)) : std::nullopt;
		}

		bool readNumberTest(const Test& test, ScriptCondition& to) {
			if (const auto number = methodArgument(test.left, "getStorageValue")) {
				to.needs.push_back({.number = *number, .compare = test.compare, .value = test.value});
				return true;
			}
			// math.max(X:getStorageValue(N), 0): not set is -1 in a script and counts as 0 here.
			const bool capped = Follows(test.left, 0, {"math", ".", "max", "("}) && test.left.size() > 7
				&& Follows(test.left, test.left.size() - 3, {",", "0", ")"});
			const auto number = capped ? methodArgument(test.left.subspan(4, test.left.size() - 7), "getStorageValue") : std::nullopt;
			if (!number) {
				return false;
			}
			NumberTest need{.number = *number, .compare = test.compare, .value = test.value};
			if (test.value == 0 && test.compare == Compare::NotEqual) {
				need.compare = Compare::Greater;
			} else if (test.value == 0 && test.compare == Compare::Equal) {
				need.compare = Compare::LessEqual;
			}
			to.needs.push_back(need);
			return true;
		}

		bool readItemCount(const Test& test, ScriptCondition& to) {
			const auto item = methodArgument(test.left, "getItemCount");
			if (!item) {
				return false;
			}
			const int64_t count = test.value + (test.compare == Compare::Greater ? 1 : 0);
			const bool at_least
				= test.compare == Compare::Greater || test.compare == Compare::GreaterEqual || test.compare == Compare::Equal;
			if (!at_least || count < 1) {
				return false;
			}
			to.needs_items.push_back({.item = *item, .count = count});
			return true;
		}

		bool readIdOrPlace(const Test& test, ScriptCondition& to) {
			if (test.compare != Compare::Equal || test.value < 0) {
				return false;
			}
			const auto is = [&](std::initializer_list<std::string_view> texts) {
				return test.left.size() == texts.size() && Follows(test.left, 0, texts);
			};
			const auto id = static_cast<uint32_t>(test.value);
			if (is({"target", ":", "getId", "(", ")"})) {
				to.targets.push_back(id);
			} else if (is({"item", ":", "getId", "(", ")"})) {
				to.item_ids.push_back(id);
			} else if (is({"item", ":", "getActionId", "(", ")"})) {
				to.action_ids.push_back(id);
			} else if (is({"toPosition", ".", "x"}) || is({"fromPosition", ".", "x"})) {
				to.x = static_cast<int>(id);
			} else if (is({"toPosition", ".", "y"}) || is({"fromPosition", ".", "y"})) {
				to.y = static_cast<int>(id);
			} else if (is({"toPosition", ".", "z"}) || is({"fromPosition", ".", "z"})) {
				to.z = static_cast<int>(id);
			} else {
				return false;
			}
			to.of_target |= IsCode(test.left.front(), "toPosition");
			to.of_start |= IsCode(test.left.front(), "fromPosition");
			return true;
		}

		/// Something that says nothing about a quest.
		bool meansNothing(Tokens part) {
			if (Follows(part, 0, {"Game", ".", "isItemInPosition", "("})) {
				return IsCode(part.back(), ")")
					&& std::ranges::none_of(part, [](const LuaToken& token) { return comparison(token).has_value(); });
			}
			if (IsCode(part.front(), "not")) {
				part = part.subspan(1);
			}
			if (part.size() < 5) {
				return false;
			}
			const size_t at = part.size() - 4;
			const bool known = Follows(part, at, {":", "isItem", "(", ")"}) || Follows(part, at, {":", "isPlayer", "(", ")"})
				|| Follows(part, at, {":", "isCreature", "(", ")"}) || Follows(part, at, {":", "isPremium", "(", ")"});
			return known && isReceiver(part.first(at));
		}

		/// Something has one of the ids and also one of the others, which cannot be.
		bool differ(const std::vector<uint32_t>& ids, const std::vector<uint32_t>& others) {
			return std::ranges::any_of(ids, [&](uint32_t id) {
				return std::ranges::any_of(others, [&](uint32_t other) { return id != other; });
			});
		}

		bool neverBoth(const NumberTest& a, const NumberTest& b) {
			if (a.number != b.number) {
				return false;
			}
			if (a.compare == Compare::Equal) {
				return !Holds(a.value, b.compare, b.value);
			}
			if (b.compare == Compare::Equal) {
				return !Holds(b.value, a.compare, a.value);
			}
			const auto isBelow = [](Compare compare) { return compare == Compare::Less || compare == Compare::LessEqual; };
			const auto isAbove = [](Compare compare) { return compare == Compare::Greater || compare == Compare::GreaterEqual; };
			const auto apart = [](const NumberTest& below, const NumberTest& above) {
				const bool touch = below.compare == Compare::LessEqual && above.compare == Compare::GreaterEqual;
				return below.value < above.value || (below.value == above.value && !touch);
			};
			return (isBelow(a.compare) && isAbove(b.compare) && apart(a, b)) || (isAbove(a.compare) && isBelow(b.compare) && apart(b, a));
		}

		bool readPart(Tokens part, ScriptCondition& to) {
			if (part.empty()) {
				return false;
			}
			const auto test = testOf(part);
			return meansNothing(part) || (test && (readNumberTest(*test, to) || readItemCount(*test, to) || readIdOrPlace(*test, to)));
		}

	} // namespace

	void ScriptCondition::add(const ScriptCondition& other) {
		needs.append_range(other.needs);
		needs_items.append_range(other.needs_items);
		targets.append_range(other.targets);
		item_ids.append_range(other.item_ids);
		action_ids.append_range(other.action_ids);
		x = other.x ? other.x : x;
		y = other.y ? other.y : y;
		z = other.z ? other.z : z;
		of_target |= other.of_target;
		of_start |= other.of_start;
		asks_number |= other.asks_number;
		computed_number |= other.computed_number;
		certain &= other.certain;
		separable &= other.separable;
	}

	std::optional<Position> ScriptCondition::position() const {
		return x && y && z ? std::optional(Position(*x, *y, *z)) : std::nullopt;
	}

	bool ScriptCondition::alwaysTrue() const {
		return certain && needs.empty() && needs_items.empty() && targets.empty() && item_ids.empty() && action_ids.empty() && !x && !y
			&& !z;
	}

	bool ScriptCondition::excludes(const ScriptCondition& other) const {
		const bool same_place = !(of_target || other.of_target) || !(of_start || other.of_start);
		const bool elsewhere = (x && other.x && x != other.x) || (y && other.y && y != other.y) || (z && other.z && z != other.z);
		return differ(targets, other.targets) || differ(item_ids, other.item_ids) || differ(action_ids, other.action_ids)
			|| (same_place && elsewhere) || std::ranges::any_of(needs, [&](const NumberTest& test) {
				   return std::ranges::any_of(other.needs, [&](const NumberTest& other_test) { return neverBoth(test, other_test); });
			   });
	}

	std::optional<NumberTest> ScriptCondition::opposite() const {
		const bool one_test = certain && needs.size() == 1 && needs_items.empty() && targets.empty() && item_ids.empty()
			&& action_ids.empty() && !x && !y && !z;
		if (!one_test) {
			return std::nullopt;
		}
		NumberTest test = needs.front();
		test.compare = Opposite(test.compare);
		return test;
	}

	ScriptCondition ReadScriptCondition(std::span<const LuaToken> tokens) {
		ScriptCondition condition;
		size_t asked = 0;
		for (size_t i = 1; i + 2 < tokens.size(); ++i) {
			if (IsCode(tokens[i], "getStorageValue") && IsCode(tokens[i - 1], ":")) {
				++asked;
				condition.computed_number |= tokens[i + 2].kind != LuaToken::Kind::Number;
			}
		}
		condition.asks_number = asked > 0 && !condition.computed_number;
		condition.separable = asked < 2 || std::ranges::none_of(tokens, [](const LuaToken& token) { return IsCode(token, "or"); });
		const auto parts = partsOf(tokens);
		condition.certain = parts.has_value();
		for (const Tokens part : parts.value_or(std::vector<Tokens>())) {
			condition.certain &= readPart(part, condition);
		}
		return condition;
	}

} // namespace rme::quest
