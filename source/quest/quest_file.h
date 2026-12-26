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

	// In characters. The 8.60 client shows this much of the log and cuts off the rest without a word.
	inline constexpr size_t LONGEST_LOG_NAME = 49;
	inline constexpr size_t LONGEST_LOG_TEXT = 199;
	/// The server adds this to the name of a mission.
	inline constexpr size_t LONGEST_MISSION_NAME = LONGEST_LOG_NAME - std::string_view(" (completed)").size();
	/// The server drops a longer text without a word.
	inline constexpr size_t LONGEST_SPOKEN_TEXT = 255;

	/// Of a quest number. Counting stops there.
	inline constexpr int64_t HIGHEST_QUEST_VALUE = INT32_MAX;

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
		bool operator==(const QuestItem&) const = default;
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
		/// Items the player must have on. The server knows the slot of each.
		std::vector<uint32_t> wears;
		bool operator==(const QuestAsks&) const = default;
	};

	struct QuestDrop {
		QuestItem item;
		Position at;
		bool operator==(const QuestDrop&) const = default;
	};

	/// The player gets every outfit in `looks`, whatever their sex.
	struct QuestOutfit {
		uint32_t line = 0;
		/// One or two.
		std::vector<uint32_t> looks;
		/// 1 or 2. Without it only the outfit.
		std::optional<int64_t> addon;
		bool operator==(const QuestOutfit&) const = default;
	};

	struct QuestDoes {
		std::vector<QuestItem> takes;
		int64_t takes_money = 0;
		std::vector<QuestItem> gives;
		int64_t gives_money = 0;
		int64_t gives_experience = 0;
		std::optional<QuestOutfit> gives_outfit;
		std::vector<QuestDrop> drops;
		std::vector<QuestNumberValue> sets;
		/// How much a number grows. It stops at INT32_MAX.
		std::vector<QuestNumberValue> adds;
		std::vector<std::string> says;
		std::optional<int64_t> effect;
		std::optional<Position> teleport;
		bool operator==(const QuestDoes&) const = default;
	};

	struct QuestAnswer {
		uint32_t line = 0;
		/// The comments that move with it, each with its "--".
		std::vector<std::string> comments;
		std::vector<std::string> words;
		/// It answers this question.
		std::optional<std::string> after;
		/// It opens this one.
		std::optional<std::string> asks_question;
		bool ends = false;
		QuestAsks asks;
		QuestDoes does;
		bool operator==(const QuestAnswer&) const = default;
	};

	struct QuestTalk {
		std::string npc;
		std::vector<QuestAnswer> answers;
		bool operator==(const QuestTalk&) const = default;
	};

	/// For a player for whom no step at the place fits.
	struct QuestOtherwise {
		std::optional<std::string> says;
		std::optional<Position> teleport;
		bool operator==(const QuestOtherwise&) const = default;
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
		bool operator==(const PlaceStep&) const = default;
	};

	/// A script does this step. The file only says what it needs and sets.
	struct ScriptStep {
		std::string file;
		std::vector<QuestNeed> needs;
		std::vector<QuestNumberValue> sets;
		bool operator==(const ScriptStep&) const = default;
	};

	struct QuestStep {
		uint32_t line = 0;
		/// The comments that move with it, each with its "--".
		std::vector<std::string> comments;
		std::string name;
		std::variant<QuestTalk, PlaceStep, ScriptStep> what;
		bool operator==(const QuestStep&) const = default;
	};

	struct QuestNumber {
		uint32_t line = 0;
		std::string name;
		uint32_t number = 0;
		bool operator==(const QuestNumber&) const = default;
	};

	struct QuestMission {
		uint32_t line = 0;
		/// The comments that move with it, each with its "--".
		std::vector<std::string> comments;
		std::string name;
		uint32_t number = 0;
		/// The text for each value. For the {name}s in them see log_text.h.
		std::map<int64_t, std::string> texts;
		bool operator==(const QuestMission&) const = default;
	};

	struct QuestLog {
		uint32_t line = 0;
		/// The quest is listed from this value of this number on. Without it, as soon as one of its missions is.
		std::optional<QuestNumberValue> starts;
		/// Any one mission completes the quest, else only all of them.
		bool one_completes = false;
		std::vector<QuestMission> missions;
		bool operator==(const QuestLog&) const = default;
	};

	struct QuestFile {
		/// Index into the list of files it comes with.
		uint32_t file = 0;
		/// Everything before `return`: its comments. The line ends are "\n".
		std::string head;
		/// The lines of comments that would be lost when the file is written again.
		std::vector<uint32_t> lost_comments;
		std::string name;
		/// Those of the quest itself.
		std::vector<QuestNumber> numbers;
		/// Numbers of others that it only looks at.
		std::vector<QuestNumber> uses;
		std::vector<QuestStep> steps;
		std::optional<QuestLog> log;
		bool operator==(const QuestFile&) const = default;
	};

	/// The quest, or every mistake in the file. The server leaves out a quest with a mistake.
	[[nodiscard]] std::expected<QuestFile, std::vector<ReadError>> ReadQuestFile(std::string_view text);

	/// The quest without its places in the file, to compare it with another one.
	[[nodiscard]] QuestFile WithoutLines(QuestFile quest);

	/// Nothing when the text is no valid UTF-8.
	[[nodiscard]] std::optional<size_t> CharacterCount(std::string_view text);

} // namespace rme::quest

#endif // RME_QUEST_QUEST_FILE_H_
