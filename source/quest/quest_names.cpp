//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/quest_names.h"

#include "util/json.h"

#include <algorithm>
#include <exception>
#include <format>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace fs = std::filesystem;

namespace rme::quest {

	namespace {

		/// Keeps the order of the fields, so unknown ones stay where they were.
		using Json = json::ordered_json;
		using Numbers = std::vector<uint32_t>;

		constexpr uint32_t FORMAT_VERSION = 1;
		constexpr uint32_t LARGEST_COORDINATE = 0xFFFF;

		/// Takes a field out of an object. What is left at the end are the fields nobody knows.
		std::optional<Json> takeField(Json& object, const char* name) {
			const auto found = object.find(name);
			if (found == object.end()) {
				return std::nullopt;
			}
			Json value = std::move(*found);
			object.erase(found);
			return value;
		}

		void require(bool met, const std::string& where, std::string_view what) {
			if (!met) {
				throw std::runtime_error(std::format("{} should be {}", where, what));
			}
		}

		uint32_t numberFrom(const std::optional<Json>& value, const std::string& where, uint32_t largest = UINT32_MAX) {
			require(
				value && value->is_number_unsigned() && value->get<uint64_t>() <= largest,
				where,
				std::format("a number from 0 to {}", largest)
			);
			return value->get<uint32_t>();
		}

		std::string textFrom(const std::optional<Json>& value, const std::string& where) {
			require(!value || value->is_string(), where, "a text");
			return value ? value->get<std::string>() : std::string();
		}

		bool flagFrom(const std::optional<Json>& value, const std::string& where) {
			require(!value || value->is_boolean(), where, "true or false");
			return value && value->get<bool>();
		}

		/// Calls `read(entry, where)` for every entry of a list. A list that is not there is empty.
		template <typename Read>
		void readList(const std::optional<Json>& list, const std::string& where, Read read) {
			require(!list || list->is_array(), where, "a list");
			for (size_t i = 0; list && i < list->size(); ++i) {
				read((*list)[i], std::format("{}[{}]", where, i));
			}
		}

		/// The same for entries with fields.
		template <typename Read>
		void readObjects(const std::optional<Json>& list, const std::string& where, Read read) {
			readList(list, where, [&](Json entry, const std::string& at) {
				require(entry.is_object(), at, "an object");
				read(entry, at);
			});
		}

		Numbers numbersFrom(const std::optional<Json>& list, const std::string& where) {
			Numbers numbers;
			readList(list, where, [&](const Json& number, const std::string& at) { numbers.push_back(numberFrom(number, at)); });
			return numbers;
		}

		Position positionFrom(const std::optional<Json>& value, const std::string& where) {
			require(value && value->is_array() && value->size() == 3, where, "a place of three numbers");
			const auto axis
				= [&](size_t i) { return static_cast<int>(numberFrom((*value)[i], std::format("{}[{}]", where, i), LARGEST_COORDINATE)); };
			return {axis(0), axis(1), axis(2)};
		}

		std::string othersOf(const Json& object) {
			return object.empty() ? std::string() : object.dump();
		}

		void addOthers(Json& object, const std::string& others) {
			if (!others.empty()) {
				object.update(Json::parse(others));
			}
		}

		Json toJson(const Position& position) {
			return Json::array({position.x, position.y, position.z});
		}

		Numbers sorted(Numbers numbers) {
			std::ranges::sort(numbers);
			const auto repeated = std::ranges::unique(numbers);
			numbers.erase(repeated.begin(), repeated.end());
			return numbers;
		}

		Numbers without(Numbers numbers, std::span<const uint32_t> taken) {
			std::erase_if(numbers, [&](uint32_t number) { return std::ranges::contains(taken, number); });
			return numbers;
		}

		bool shareNumber(std::span<const uint32_t> a, std::span<const uint32_t> b) {
			return std::ranges::find_first_of(a, b) != a.end();
		}

		/// Writes a file beside it first, so a full disk cannot leave half a file.
		bool writeFile(const fs::path& file, std::string_view text) {
			std::error_code ec;
			// Only the folder "editor" is made. A server folder that is gone stays gone.
			fs::create_directory(file.parent_path(), ec);
			if (ec) {
				return false;
			}
			fs::path beside = file;
			beside += ".tmp";
			std::ofstream out(beside, std::ios::binary | std::ios::trunc);
			out << text;
			out.close();
			if (out) {
				fs::rename(beside, file, ec);
				if (!ec) {
					return true;
				}
			}
			fs::remove(beside, ec);
			return false;
		}

	} // namespace

	std::expected<QuestNames, std::string> QuestNames::Load(const fs::path& file) {
		QuestNames names;
		names.stamp_ = StampFile(file);
		names.file_ = names.stamp_.path;
		if (!names.stamp_.existed) {
			return names;
		}
		std::error_code ec;
		std::ifstream in;
		if (fs::is_regular_file(names.file_, ec)) {
			in.open(names.file_, std::ios::binary);
		}
		if (!in.is_open()) {
			return std::unexpected("The file cannot be opened.");
		}
		std::string text;
		try {
			text.assign(std::istreambuf_iterator<char>(in), {});
			names.read(text);
		} catch (const Json::parse_error& error) {
			const size_t before = std::min(error.byte > 0 ? error.byte - 1 : 0, text.size());
			const auto line = 1 + std::ranges::count(std::string_view(text).substr(0, before), '\n');
			return std::unexpected(std::format("The file is damaged at line {}.", line));
		} catch (const std::exception& error) {
			return std::unexpected(std::string(error.what()));
		}
		return names;
	}

	void QuestNames::read(std::string_view text) {
		Json root = Json::parse(text);
		require(root.is_object(), "The file", "an object");
		const uint32_t version = numberFrom(takeField(root, "version"), "version");
		if (version > FORMAT_VERSION) {
			throw std::runtime_error("The file was written by a newer editor.");
		}
		readObjects(takeField(root, "quests"), "quests", [&](Json& entry, const std::string& where) {
			Corrections::QuestName quest;
			quest.number = numberFrom(takeField(entry, "number"), where + ".number");
			quest.name = textFrom(takeField(entry, "name"), where + ".name");
			quest.hidden = flagFrom(takeField(entry, "hidden"), where + ".hidden");
			quests_.push_back({.value = std::move(quest), .others = othersOf(entry)});
		});
		readObjects(takeField(root, "rows"), "rows", [&](Json& entry, const std::string& where) {
			Corrections::Row row;
			row.numbers = sorted(numbersFrom(takeField(entry, "numbers"), where + ".numbers"));
			row.name = textFrom(takeField(entry, "name"), where + ".name");
			rows_.push_back({.value = std::move(row), .others = othersOf(entry)});
		});
		readList(takeField(root, "together"), "together", [&](const Json& list, const std::string& where) {
			addTogether(numbersFrom(list, where));
		});
		readList(takeField(root, "apart"), "apart", [&](const Json& list, const std::string& where) {
			addApart(numbersFrom(list, where));
		});
		if (const std::optional<Json> maps = takeField(root, "doors")) {
			require(maps->is_object(), "doors", "an object");
			for (const auto& [map, links] : maps->items()) {
				readObjects(links, "doors." + map, [&](Json& entry, const std::string& where) {
					Corrections::DoorLink link;
					link.door = positionFrom(takeField(entry, "door"), where + ".door");
					link.chest = positionFrom(takeField(entry, "chest"), where + ".chest");
					doors_[map].push_back({.value = link, .others = othersOf(entry)});
				});
			}
		}
		others_ = othersOf(root);
	}

	void QuestNames::sort() {
		std::ranges::stable_sort(quests_, {}, [](const QuestEntry& entry) { return entry.value.number; });
		std::ranges::stable_sort(rows_, {}, [](const RowEntry& entry) -> const Numbers& { return entry.value.numbers; });
		std::ranges::sort(together_);
		std::ranges::sort(apart_);
		for (auto& [map, links] : doors_) {
			std::ranges::stable_sort(links, [](const DoorEntry& a, const DoorEntry& b) {
				return a.value.door == b.value.door ? a.value.chest < b.value.chest : a.value.door < b.value.door;
			});
		}
	}

	std::string QuestNames::write() const {
		Json root;
		root["version"] = FORMAT_VERSION;
		Json& quests = root["quests"] = Json::array();
		for (const auto& [quest, others] : quests_) {
			Json& entry = quests.emplace_back(Json{{"number", quest.number}, {"name", quest.name}, {"hidden", quest.hidden}});
			addOthers(entry, others);
		}
		Json& rows = root["rows"] = Json::array();
		for (const auto& [row, others] : rows_) {
			Json& entry = rows.emplace_back(Json{{"numbers", row.numbers}, {"name", row.name}});
			addOthers(entry, others);
		}
		root["together"] = together_;
		root["apart"] = apart_;
		Json& maps = root["doors"] = Json::object();
		for (const auto& [map, links] : doors_) {
			Json& list = maps[map] = Json::array();
			for (const auto& [link, others] : links) {
				Json& entry = list.emplace_back(Json{{"door", toJson(link.door)}, {"chest", toJson(link.chest)}});
				addOthers(entry, others);
			}
		}
		addOthers(root, others_);
		return root.dump(1, '\t', false, Json::error_handler_t::replace) + '\n';
	}

	QuestNames::SaveResult QuestNames::save(bool overwrite_changes) {
		if (!overwrite_changes && !FilesChangedSince({&stamp_, 1}, {&file_, 1}).empty()) {
			return SaveResult::ChangedByOthers;
		}
		sort();
		if (!writeFile(file_, write())) {
			return SaveResult::Failed;
		}
		stamp_ = StampFile(file_);
		return SaveResult::Saved;
	}

	Corrections QuestNames::forMap(std::string_view map_file_name) const {
		Corrections corrections;
		for (const QuestEntry& entry : quests_) {
			corrections.quests.push_back(entry.value);
		}
		for (const RowEntry& entry : rows_) {
			corrections.rows.push_back(entry.value);
		}
		corrections.together = together_;
		corrections.apart = apart_;
		if (const auto links = doors_.find(map_file_name); links != doors_.end()) {
			for (const DoorEntry& entry : links->second) {
				corrections.doors.push_back(entry.value);
			}
		}
		return corrections;
	}

	void QuestNames::nameQuest(std::span<const uint32_t> quest, std::string name) {
		editQuest(quest, [&](Corrections::QuestName& entry) { entry.name = std::move(name); });
	}

	void QuestNames::hideQuest(std::span<const uint32_t> quest, bool hidden) {
		editQuest(quest, [&](Corrections::QuestName& entry) { entry.hidden = hidden; });
	}

	void QuestNames::editQuest(std::span<const uint32_t> quest, const std::function<void(Corrections::QuestName&)>& change) {
		if (quest.empty()) {
			return;
		}
		// Joined quests can have several entries. The one with the lowest number counts, see BuildQuestBook.
		size_t counting = quests_.size();
		size_t entries = 0;
		for (size_t i = 0; i < quests_.size(); ++i) {
			if (std::ranges::contains(quest, quests_[i].value.number)) {
				++entries;
				if (counting == quests_.size() || quests_[i].value.number < quests_[counting].value.number) {
					counting = i;
				}
			}
		}
		if (entries == 0) {
			quests_.push_back({.value = {.number = std::ranges::min(quest), .name = {}}, .others = {}});
			entries = 1;
		}
		QuestEntry& entry = quests_[counting];
		change(entry.value);
		// An empty entry still hides the others of a joined quest.
		if (entries == 1 && entry.value.name.empty() && !entry.value.hidden && entry.others.empty()) {
			quests_.erase(quests_.begin() + static_cast<std::ptrdiff_t>(counting));
		}
	}

	void QuestNames::addTogether(std::vector<uint32_t> numbers) {
		std::erase_if(together_, [&](const Numbers& list) {
			const bool same_quest = shareNumber(list, numbers);
			if (same_quest) {
				numbers.append_range(list);
			}
			return same_quest;
		});
		numbers = sorted(std::move(numbers));
		if (numbers.size() > 1) {
			together_.push_back(std::move(numbers));
		}
	}

	void QuestNames::addApart(std::vector<uint32_t> numbers) {
		for (Numbers& list : apart_) {
			list = without(std::move(list), numbers);
		}
		apart_.push_back(sorted(std::move(numbers)));
		std::erase_if(apart_, [](const Numbers& list) { return list.empty(); });
	}

	void QuestNames::joinQuests(uint32_t a, uint32_t b) {
		const auto listOf = [&](uint32_t number) {
			return std::ranges::find_if(apart_, [&](const Numbers& list) { return std::ranges::contains(list, number); });
		};
		const auto first = listOf(a);
		const auto second = listOf(b);
		if (first == apart_.end() || second == apart_.end()) {
			addTogether({a, b});
			return;
		}
		// Both were taken out by hand: they are one part now, instead of two that are put together again.
		if (first != second) {
			Numbers both = *first;
			both.append_range(*second);
			addApart(std::move(both));
		}
	}

	void QuestNames::takeApart(std::span<const uint32_t> quest, std::span<const uint32_t> numbers) {
		Numbers rest = without(Numbers(quest.begin(), quest.end()), numbers);
		if (numbers.empty() || rest.empty()) {
			return;
		}
		// Lists of joined numbers would bring them back. What they held together besides stays together.
		const size_t cut = std::erase_if(together_, [&](const Numbers& list) {
			const bool holds = shareNumber(list, numbers);
			if (holds) {
				rest.append_range(without(list, numbers));
			}
			return holds;
		});
		if (cut > 0) {
			addTogether(std::move(rest));
		}
		addApart(Numbers(numbers.begin(), numbers.end()));
	}

	QuestNames::RowEntry QuestNames::takeRow(std::span<const uint32_t> numbers) {
		RowEntry row;
		row.value.numbers.assign(numbers.begin(), numbers.end());
		std::erase_if(rows_, [&](const RowEntry& entry) {
			if (!shareNumber(entry.value.numbers, numbers)) {
				return false;
			}
			row.value.numbers.append_range(entry.value.numbers);
			Json others = entry.others.empty() ? Json::object() : Json::parse(entry.others);
			addOthers(others, row.others);
			row.others = othersOf(others);
			return true;
		});
		row.value.numbers = sorted(std::move(row.value.numbers));
		return row;
	}

	void QuestNames::nameRow(std::span<const uint32_t> row, std::string name) {
		RowEntry entry = takeRow(row);
		entry.value.name = std::move(name);
		if (entry.value.numbers.size() > 1 || !entry.value.name.empty() || !entry.others.empty()) {
			rows_.push_back(std::move(entry));
		}
	}

	void QuestNames::joinRows(std::span<const uint32_t> a, std::span<const uint32_t> b) {
		const auto nameOf = [&](std::span<const uint32_t> row) {
			const auto entry = std::ranges::find_if(rows_, [&](const RowEntry& one) { return shareNumber(one.value.numbers, row); });
			return entry == rows_.end() ? std::string() : entry->value.name;
		};
		std::string name = nameOf(a);
		if (name.empty()) {
			name = nameOf(b);
		}
		Numbers both(a.begin(), a.end());
		both.append_range(b);
		nameRow(both, std::move(name));
	}

	void QuestNames::splitRow(std::span<const uint32_t> row) {
		for (auto entry = rows_.begin(); entry != rows_.end();) {
			const bool split = shareNumber(entry->value.numbers, row);
			if (split) {
				// Numbers this version does not have stay as they are.
				entry->value.numbers = without(std::move(entry->value.numbers), row);
			}
			const size_t left = entry->value.numbers.size();
			const bool says_nothing = left == 0 || (left == 1 && entry->value.name.empty() && entry->others.empty());
			entry = split && says_nothing ? rows_.erase(entry) : std::next(entry);
		}
	}

	void QuestNames::linkDoor(std::string_view map_file_name, const Position& chest, std::optional<Position> door) {
		auto links = doors_.find(map_file_name);
		if (links == doors_.end()) {
			links = doors_.emplace(std::string(map_file_name), std::vector<DoorEntry>()).first;
		}
		DoorEntry entry;
		std::erase_if(links->second, [&](const DoorEntry& old) {
			const bool same_chest = old.value.chest == chest;
			if (same_chest) {
				entry.others = old.others;
			}
			return same_chest;
		});
		if (door) {
			entry.value = {.door = *door, .chest = chest};
			links->second.push_back(std::move(entry));
		} else if (links->second.empty()) {
			doors_.erase(links);
		}
	}

} // namespace rme::quest
