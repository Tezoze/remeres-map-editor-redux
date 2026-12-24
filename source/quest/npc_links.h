//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_NPC_LINKS_H_
#define RME_QUEST_NPC_LINKS_H_

#include "quest/npc_dialogue.h"
#include "quest/quest_scripts.h"

#include <cstdint>
#include <set>
#include <vector>

// What each rule of an NPC has to do with quests, and which rule leads to which.
// One rule leads to another when it sets the topic the other asks for.
namespace rme::quest {

	struct RuleFacts {
		/// Its own tests of a quest value with a plain number.
		std::vector<NumberTest> needs;
		/// Those of the rules that lead to it, when every way there asks them.
		std::vector<NumberTest> needs_before;
		/// Every quest number asked by it, or by a rule that leads to it.
		std::set<uint32_t> asks;
		/// Without a value: it depends on something.
		std::vector<NumberAssignment> sets;
		/// Items it needs, and every item it counts for whatever reason.
		std::vector<ChestItem> needs_items;
		std::set<uint32_t> asks_items;
		/// Items a player must have too few of, such as one that got lost.
		std::vector<uint32_t> lacks_items;
		std::vector<ChestItem> gives;
		std::vector<ChestItem> takes;
		/// It answers the first words a player says.
		bool greeting = false;
		/// False: a condition or an action cannot be read.
		bool certain = true;
	};

	/// One for each rule.
	[[nodiscard]] std::vector<RuleFacts> FactsOfRules(const NpcScript& npc);

	/// Whether a rule gives the answer of the rule before it, to other words and under the same conditions.
	[[nodiscard]] bool IsOtherWording(const NpcScript& npc, uint32_t rule);

	/// These rules, those that lead to them, and those that set another value of the conversation one of them asks for.
	[[nodiscard]] std::set<uint32_t> RulesOnTheWay(const NpcScript& npc, std::set<uint32_t> rules);

} // namespace rme::quest

#endif // RME_QUEST_NPC_LINKS_H_
