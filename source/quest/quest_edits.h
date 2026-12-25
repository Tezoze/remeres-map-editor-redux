//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_QUEST_EDITS_H_
#define RME_QUEST_QUEST_EDITS_H_

#include "quest/quest_file.h"
#include "quest/quest_file_writer.h"

#include <cstdint>
#include <expected>
#include <string>

// Changes to the parts of a quest. Each gives a new quest and touches nothing else.
namespace rme::quest {

	enum class StepKind : uint8_t { Talk, Use, Chest, Door, Walk, Script };

	/// The new part gets the index `at`, or the last one when there are fewer.
	[[nodiscard]] QuestFile WithStep(QuestFile quest, uint32_t at, StepKind kind);
	/// The step must be a talk.
	[[nodiscard]] QuestFile WithAnswer(QuestFile quest, uint32_t step, uint32_t at);
	[[nodiscard]] QuestFile WithLog(QuestFile quest);
	/// The quest must have a log.
	[[nodiscard]] QuestFile WithMission(QuestFile quest, uint32_t at);
	/// Without this step, answer, mission or log.
	[[nodiscard]] QuestFile Without(QuestFile quest, const QuestNode& node);
	/// How many neighbours a step, answer or mission has, with itself. 0 for the other parts.
	[[nodiscard]] uint32_t CountBeside(const QuestFile& quest, const QuestNode& node);
	/// Where the part is after moving it by `by` places among its neighbours. It stops at the ends.
	[[nodiscard]] QuestNode PlaceAfterMove(const QuestFile& quest, const QuestNode& node, int by);
	[[nodiscard]] QuestFile Moved(QuestFile quest, const QuestNode& node, int by);

	/// The part itself, or the nearest one when it is not there: a neighbour, or what it would stand in.
	[[nodiscard]] QuestNode NearestNode(const QuestFile& quest, const QuestNode& node);

	/// The error is a sentence for the user.
	using Edited = std::expected<QuestFile, std::string>;
	/// `own`: it belongs to the quest, which may set it. Else the quest only looks at it.
	[[nodiscard]] Edited WithNumber(QuestFile quest, std::string name, uint32_t number, bool own);
	[[nodiscard]] Edited WithNumberNamed(QuestFile quest, uint32_t number, std::string name);
	/// Everywhere in the quest.
	[[nodiscard]] Edited WithNumberChanged(QuestFile quest, uint32_t number, uint32_t to);
	[[nodiscard]] QuestFile WithNumberOwned(QuestFile quest, uint32_t number, bool own);
	/// For a new number, until the user gives it a better one.
	[[nodiscard]] std::string UnusedNumberName(const QuestFile& quest);
	/// Only one that nothing uses.
	[[nodiscard]] Edited WithoutNumber(QuestFile quest, uint32_t number);

	/// Names the question of an answer, and with it the answers to it, unless another answer still asks it by the old name.
	/// An empty name takes the question away.
	[[nodiscard]] QuestFile WithQuestionNamed(QuestFile quest, uint32_t step, uint32_t answer, std::string name);

} // namespace rme::quest

#endif // RME_QUEST_QUEST_EDITS_H_
