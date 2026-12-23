#ifndef RME_TOOLS_MAP_DIFF_COMPARE_LISTS_H_
#define RME_TOOLS_MAP_DIFF_COMPARE_LISTS_H_

#include "difference.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace rme::map_diff {

	template <typename Range, typename ToText>
	[[nodiscard]] std::string Joined(const Range& range, ToText to_text) {
		std::string joined;
		for (const auto& element : range) {
			joined += (joined.empty() ? "" : ", ") + to_text(element);
		}
		return joined.empty() ? std::string(kNone) : joined;
	}

	// Which element of one list became which element of the other. The numbers are places in the two lists.
	struct ListMatch {
		std::vector<std::pair<size_t, size_t>> changed; // similar, but not equal
		std::vector<size_t> lost;
		std::vector<size_t> added;
		bool reordered = false;
	};

	// Finds the smallest explanation: as many equal elements in the same order as possible, then as many similar ones.
	// What is left over is looked for at other places. Elements that are `similar` are the same thing with other values.
	template <typename Element, typename Similar>
	[[nodiscard]] ListMatch MatchLists(const std::vector<Element>& before, const std::vector<Element>& after, Similar similar) {
		ListMatch match;
		if (before == after) {
			return match;
		}
		if (std::is_permutation(before.begin(), before.end(), after.begin(), after.end())) {
			match.reordered = true;
			return match;
		}

		// best[i * width + j]: what the lists from i and from j on have in common. An equal pair outweighs all similar ones.
		constexpr uint64_t kEqual = uint64_t{1} << 32;
		constexpr uint64_t kSimilar = 1;
		const auto worth = [&](size_t i, size_t j) -> uint64_t {
			if (before[i] == after[j]) {
				return kEqual;
			}
			return similar(before[i], after[j]) ? kSimilar : 0;
		};
		const size_t width = after.size() + 1;
		std::vector<uint64_t> best((before.size() + 1) * width, 0);
		for (size_t i = before.size(); i-- > 0;) {
			for (size_t j = after.size(); j-- > 0;) {
				const uint64_t pair = worth(i, j);
				const uint64_t paired = pair == 0 ? 0 : pair + best[(i + 1) * width + j + 1];
				best[i * width + j] = std::max({best[(i + 1) * width + j], best[i * width + j + 1], paired});
			}
		}

		for (size_t i = 0, j = 0; i < before.size() || j < after.size();) {
			const bool both = i < before.size() && j < after.size();
			if (const uint64_t pair = both ? worth(i, j) : 0; pair != 0 && best[i * width + j] == pair + best[(i + 1) * width + j + 1]) {
				if (pair == kSimilar) {
					match.changed.emplace_back(i, j);
				}
				++i;
				++j;
			} else if (j == after.size() || (i < before.size() && best[i * width + j] == best[(i + 1) * width + j])) {
				match.lost.push_back(i++);
			} else {
				match.added.push_back(j++);
			}
		}

		for (const uint64_t wanted : {kEqual, kSimilar}) {
			std::erase_if(match.lost, [&](size_t i) {
				const auto found = std::ranges::find_if(match.added, [&](size_t j) { return worth(i, j) == wanted; });
				if (found == match.added.end()) {
					return false;
				}
				if (wanted == kSimilar) {
					match.changed.emplace_back(i, *found);
				}
				match.added.erase(found);
				match.reordered = true;
				return true;
			});
		}
		return match;
	}

	template <typename Key>
	using KeyedValues = std::vector<std::pair<Key, std::string>>;

	template <typename Key>
	void SortByKey(KeyedValues<Key>& values) {
		std::ranges::stable_sort(values, {}, &std::pair<Key, std::string>::first);
	}

	// Calls report(key, values before, values after) for every key whose values differ. Both lists are sorted by key.
	template <typename Key, typename Report>
	void CompareByKey(const KeyedValues<Key>& before, const KeyedValues<Key>& after, Report report) {
		const auto take = [](auto& place, const auto& end, const Key& key) {
			std::vector<std::string> values;
			for (; place != end && place->first == key; ++place) {
				values.push_back(place->second);
			}
			return values;
		};
		auto left = before.begin();
		auto right = after.begin();
		while (left != before.end() || right != after.end()) {
			const bool from_left = right == after.end() || (left != before.end() && left->first <= right->first);
			const Key key = from_left ? left->first : right->first;
			const std::vector<std::string> old_values = take(left, before.end(), key);
			const std::vector<std::string> new_values = take(right, after.end(), key);
			if (old_values != new_values) {
				report(key, old_values, new_values);
			}
		}
	}

} // namespace rme::map_diff

#endif
