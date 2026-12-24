//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_QUEST_NAMES_H_
#define RME_QUEST_QUEST_NAMES_H_

#include "editor/persistence/save_guard.h"
#include "quest/quest_graph.h"

#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// Keeps the names and corrections the user gives to quests in <data>/editor/quests.json.
namespace rme::quest {

	class QuestNames {
	public:
		/// A missing file is an empty one. The error says what is wrong with the file, and in which line when that is known.
		[[nodiscard]] static std::expected<QuestNames, std::string> Load(const std::filesystem::path& file);

		[[nodiscard]] Corrections forMap(std::string_view map_file_name) const;

		/// `quest` holds every number of the quest, as in Quest::numbers. An empty name takes the name away.
		void nameQuest(std::span<const uint32_t> quest, std::string name);
		void hideQuest(std::span<const uint32_t> quest, bool hidden);
		/// Makes one quest of those that hold these two numbers.
		void joinQuests(uint32_t a, uint32_t b);
		/// Makes a quest of its own of some numbers of a quest. The others stay together.
		void takeApart(std::span<const uint32_t> quest, std::span<const uint32_t> numbers);

		/// `row` holds every number of the row, as in QuestRow::numbers.
		void nameRow(std::span<const uint32_t> row, std::string name);
		/// The name of the first one stays, or that of the second when the first has none.
		void joinRows(std::span<const uint32_t> a, std::span<const uint32_t> b);
		/// Back to one row per number.
		void splitRow(std::span<const uint32_t> row);

		/// Says which door the chest is behind. Without a door it takes back what was said before.
		void linkDoor(std::string_view map_file_name, const Position& chest, std::optional<Position> door);

		enum class SaveResult : uint8_t {
			Saved,
			/// The file is not the one that was read or written last. Nothing was written.
			ChangedByOthers,
			Failed,
		};
		[[nodiscard]] SaveResult save(bool overwrite_changes = false);

	private:
		/// An entry of the file.
		template <typename T>
		struct Entry {
			T value;
			/// The fields this editor does not know, as a JSON object, or empty.
			std::string others;
		};
		using QuestEntry = Entry<Corrections::QuestName>;
		using RowEntry = Entry<Corrections::Row>;
		using DoorEntry = Entry<Corrections::DoorLink>;

		void read(std::string_view text);
		[[nodiscard]] std::string write() const;
		void sort();

		void editQuest(std::span<const uint32_t> quest, const std::function<void(Corrections::QuestName&)>& change);
		void addTogether(std::vector<uint32_t> numbers);
		void addApart(std::vector<uint32_t> numbers);
		/// Takes out the entries that hold one of the numbers and returns them as one without a name, with these numbers.
		[[nodiscard]] RowEntry takeRow(std::span<const uint32_t> numbers);

		std::filesystem::path file_;
		FileStamp stamp_;
		std::vector<QuestEntry> quests_;
		std::vector<RowEntry> rows_;
		/// No number is in two lists. The same holds for apart_.
		std::vector<std::vector<uint32_t>> together_;
		std::vector<std::vector<uint32_t>> apart_;
		std::map<std::string, std::vector<DoorEntry>, std::less<>> doors_;
		std::string others_;
	};

} // namespace rme::quest

#endif // RME_QUEST_QUEST_NAMES_H_
