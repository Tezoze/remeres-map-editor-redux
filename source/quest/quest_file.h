//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_QUEST_FILE_H_
#define RME_QUEST_QUEST_FILE_H_

#include "map/position.h"
#include "quest/lua_reader.h"

#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

// One quest file of a TFS-RUST server. The rules are those of its quest_files/parse.rs and table.rs.
namespace rme::quest {

	struct QuestItem {
		uint32_t line = 0;
		uint32_t id = 0;
		int64_t count = 1;
		/// The number of a key.
		std::optional<uint32_t> key;
		std::optional<uint32_t> charges;
		/// A name such as "water", or a number.
		std::optional<std::string> fluid;
		std::optional<std::string> text;
		std::vector<QuestItem> inside;
	};

	/// The quest number lies between the two. One that was never set is 0.
	struct QuestNeed {
		uint32_t number = 0;
		int64_t min = 0;
		/// INT32_MAX: no upper end.
		int64_t max = 0;
		bool operator==(const QuestNeed&) const = default;
	};

	using QuestNumberValue = std::pair<uint32_t, int64_t>;

	/// What a player must have. What is taken is also asked for, and stands in QuestDoes only.
	struct QuestAsks {
		std::vector<QuestNeed> needs;
		std::optional<int64_t> level;
		bool premium = false;
		std::vector<QuestItem> has;
	};

	struct QuestDrop {
		QuestItem item;
		Position at;
	};

	struct QuestDoes {
		std::vector<QuestItem> takes;
		int64_t takes_money = 0;
		std::vector<QuestItem> gives;
		int64_t gives_money = 0;
		std::vector<QuestDrop> drops;
		std::vector<QuestNumberValue> sets;
		std::vector<std::string> says;
		std::optional<int64_t> effect;
		std::optional<Position> teleport;
	};

	struct QuestAnswer {
		uint32_t line = 0;
		std::vector<std::string> words;
		/// It answers this question.
		std::optional<std::string> after;
		/// It opens this one.
		std::optional<std::string> asks_question;
		bool ends = false;
		QuestAsks asks;
		QuestDoes does;
	};

	struct QuestTalk {
		std::string npc;
		std::vector<QuestAnswer> answers;
	};

	/// For a player for whom no step at the place fits.
	struct QuestOtherwise {
		std::optional<std::string> says;
		std::optional<Position> teleport;
	};

	/// Something at a place of the map.
	struct PlaceStep {
		enum class Kind : uint8_t { Use, Chest, Door, Walk };
		Kind kind = Kind::Use;
		Position at;
		/// The thing at the place; 0 for Walk.
		uint32_t item = 0;
		/// Used on the thing.
		std::optional<uint32_t> tool;
		/// The number of a chest: it opens while this is 0, and then it is 1.
		std::optional<uint32_t> once;
		QuestAsks asks;
		QuestDoes does;
		std::optional<QuestOtherwise> otherwise;
	};

	/// A script does this step. The file only says what it needs and sets.
	struct ScriptStep {
		std::string file;
		std::vector<QuestNeed> needs;
		std::vector<QuestNumberValue> sets;
	};

	struct QuestStep {
		uint32_t line = 0;
		std::string name;
		std::variant<QuestTalk, PlaceStep, ScriptStep> what;
	};

	struct QuestNumber {
		uint32_t line = 0;
		std::string name;
		uint32_t number = 0;
	};

	struct QuestMission {
		uint32_t line = 0;
		std::string name;
		uint32_t number = 0;
		/// The text for each value.
		std::map<int64_t, std::string> texts;
	};

	struct QuestLog {
		uint32_t line = 0;
		/// The quest is listed from this value of this number on.
		QuestNumberValue starts;
		std::vector<QuestMission> missions;
	};

	struct QuestFile {
		/// Index into the list of files it comes with.
		uint32_t file = 0;
		std::string name;
		/// Those of the quest itself.
		std::vector<QuestNumber> numbers;
		/// Numbers of others that it only looks at.
		std::vector<QuestNumber> uses;
		std::vector<QuestStep> steps;
		std::optional<QuestLog> log;
	};

	/// The quest, or every mistake in the file. The server leaves out a quest with a mistake.
	[[nodiscard]] std::expected<QuestFile, std::vector<ReadError>> ReadQuestFile(std::string_view text);

	/// Nothing when the text is no valid UTF-8.
	[[nodiscard]] std::optional<size_t> CharacterCount(std::string_view text);

} // namespace rme::quest

#endif // RME_QUEST_QUEST_FILE_H_
