//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_QUEST_FORM_H_
#define RME_QUEST_QUEST_FORM_H_

#include "quest/quest_file.h"
#include "quest/quest_file_writer.h"
#include "quest/worn_items.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

// The fields of the parts of a quest, for a window that shows and changes them.
namespace rme::quest {

	enum class FieldId : uint8_t {
		Name,
		Npc,
		Words,
		After,
		Asks,
		Ends,
		Needs,
		Level,
		Premium,
		Has,
		Wears,
		Takes,
		TakesMoney,
		Gives,
		GivesMoney,
		GivesExperience,
		GivesOutfit,
		Drops,
		Says,
		Effect,
		Sets,
		Adds,
		Teleport,
		At,
		Thing,
		Tool,
		Once,
		OtherwiseSays,
		OtherwiseTeleport,
		Script,
		Starts,
		OneCompletes,
		Number,
		LogTexts,
	};

	/// One of the numbers of the quest.
	struct NumberName {
		std::optional<uint32_t> number;
		bool operator==(const NumberName&) const = default;
	};
	struct ItemId {
		std::optional<uint32_t> id;
		bool operator==(const ItemId&) const = default;
	};
	/// The question that an answer answers.
	struct Question {
		std::optional<std::string> name;
		bool operator==(const Question&) const = default;
	};

	/// An empty text is a field that is not there.
	using FieldValue = std::variant<
		std::string,
		std::vector<std::string>,
		std::optional<int64_t>,
		bool,
		std::optional<Position>,
		NumberName,
		ItemId,
		Question,
		std::vector<QuestNeed>,
		std::vector<QuestNumberValue>,
		std::vector<QuestItem>,
		std::vector<ItemId>,
		std::optional<QuestOutfit>,
		std::vector<QuestDrop>,
		std::map<int64_t, std::string>>;

	struct FormField {
		FieldId id = FieldId::Name;
		std::string label;
		std::string hint;
		FieldValue value;
		/// Of a number.
		int64_t largest = 0;
		/// Characters that one text can have. 0: nobody counts.
		size_t longest = 0;
	};
	struct FormGroup {
		std::string title;
		std::vector<FormField> fields;
	};

	/// Empty for the numbers of the quest, which are no fields.
	[[nodiscard]] std::vector<FormGroup> FormOf(const QuestFile& quest, const QuestNode& node);
	/// The value must have the type that FormOf gives this field. Naming a question also names it in its answers.
	[[nodiscard]] QuestFile WithField(QuestFile quest, const QuestNode& node, FieldId id, FieldValue value);
	/// Whether a field counts only when it is finished, not while somebody types in it: the first half of a name could be
	/// the name of another question.
	[[nodiscard]] bool IsTakenWhenFinished(FieldId id);
	/// What the NPC of a talk asks, in the order of the file.
	[[nodiscard]] std::vector<std::string> QuestionsOf(const QuestFile& quest, uint32_t step);
	/// The first of `numbers` that no row has yet. A second row with the same one is a mistake.
	[[nodiscard]] std::optional<uint32_t> FirstUnused(std::span<const QuestNumber> numbers, std::span<const QuestNeed> rows);
	/// So too, and not one of `taken`.
	[[nodiscard]] std::optional<uint32_t>
	FirstUnused(std::span<const QuestNumber> numbers, std::span<const QuestNumberValue> rows, std::span<const uint32_t> taken);
	/// The numbers that this field must not have, as they stand in another one: a number is set or counted, not both.
	[[nodiscard]] std::vector<uint32_t> NumbersTaken(const QuestFile& quest, const QuestNode& node, FieldId id);
	/// What is special about an item, such as "key 3001, 2 inside". Empty for most.
	[[nodiscard]] std::string DetailsOf(const QuestItem& item);
	/// The line of a part in a tree. The items give their names to the title of an answer, see AnswerTitle.
	[[nodiscard]] std::string NodeTitle(const QuestFile& quest, const QuestNode& node, const ServerItems& items);

} // namespace rme::quest

#endif // RME_QUEST_QUEST_FORM_H_
