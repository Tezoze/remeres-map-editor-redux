//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_COMPARE_H_
#define RME_QUEST_COMPARE_H_

#include <cstdint>

namespace rme::quest {

	enum class Compare : uint8_t { Equal, NotEqual, Less, LessEqual, Greater, GreaterEqual };

	[[nodiscard]] constexpr bool Holds(int64_t left, Compare compare, int64_t right) noexcept {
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

	/// Holds exactly when the other one does not.
	[[nodiscard]] constexpr Compare Opposite(Compare compare) noexcept {
		switch (compare) {
			case Compare::Equal:
				return Compare::NotEqual;
			case Compare::NotEqual:
				return Compare::Equal;
			case Compare::Less:
				return Compare::GreaterEqual;
			case Compare::LessEqual:
				return Compare::Greater;
			case Compare::Greater:
				return Compare::LessEqual;
			case Compare::GreaterEqual:
				return Compare::Less;
		}
		return compare;
	}

} // namespace rme::quest

#endif // RME_QUEST_COMPARE_H_
