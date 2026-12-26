//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_QUEST_ALIKE_H_
#define RME_QUEST_QUEST_ALIKE_H_

#include "quest/npc_answer.h"
#include "quest/quest_graph.h"

#include <cstdint>
#include <map>
#include <set>

// Which states of a player nothing in a quest can tell apart, so that counting comes to an end.
namespace rme::quest {

	/// Add everything first that looks at the player or changes something.
	class AlikeStates {
	public:
		void add(const NpcRule& rule);
		void add(const Step& step);

		/// The same for all states that are alike: a number above every value it is compared with is one more than the highest of
		/// them, and an item is counted up to what everything together can use. A number or an item that is used in any other way
		/// stays as it is.
		[[nodiscard]] PlayState alike(PlayState state) const;

	private:
		struct ItemUse {
			/// By everything that takes it.
			int64_t taken = 0;
			/// The highest count that something asks for.
			int64_t asked = 0;
		};
		std::map<uint32_t, int64_t> highest_;
		std::set<uint32_t> exact_numbers_;
		std::map<uint32_t, ItemUse> items_;
		std::set<uint32_t> exact_items_;
		/// An item that is known only while they talk is compared or taken.
		bool all_items_exact_ = false;

		void addTest(const Expr& left, const Expr& right);
		void addAction(const NpcAction& action);
		void compareNumber(uint32_t number, int64_t value);
		void askForItem(uint32_t item, int64_t count);
		/// Every number and item in it counts exactly.
		void useExactly(const Expr& expr);
	};

} // namespace rme::quest

#endif // RME_QUEST_QUEST_ALIKE_H_
