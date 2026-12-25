//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_QUEST_MISSIONS_H_
#define RME_QUEST_QUEST_MISSIONS_H_

#include "quest/quest_graph.h"

#include <cstdint>
#include <map>

// Which steps of a quest belong to which mission of its quest log.
namespace rme::quest {

	/// For each step of the quest that belongs to a mission, its index into QuestLog::missions. Empty without a quest log.
	/// What a step sets counts before what it needs. One that says nothing about a mission follows the steps before it.
	[[nodiscard]] std::map<uint32_t, uint32_t> MissionsOfSteps(const QuestBook& book, const Quest& quest);

} // namespace rme::quest

#endif // RME_QUEST_QUEST_MISSIONS_H_
