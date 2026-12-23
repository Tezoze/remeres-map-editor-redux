//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_GAME_SERVER_NUMBERS_H_
#define RME_GAME_SERVER_NUMBERS_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

class Item;

// The numbers for doors, keys and quests that only an item of a TFS-RUST map has.

enum class ServerNumber : uint8_t {
	KeyNumber,
	KeyholeNumber,
	DoorLevel,
	QuestNumber,
	QuestValue,
	ChestQuestNumber,
};

inline constexpr size_t kServerNumberCount = 6;

struct ServerNumberInfo {
	const std::string* key; // the name of the attribute
	const char* label;
	const char* help; // what the server does with it
};

/// The server reads the number of a chest, but none of its scripts asks for it.
inline constexpr const char* kChestQuestNote
	= "The server's scripts do not use this number.\nA quest chest needs the action ID 1000 + quest number.";

[[nodiscard]] const ServerNumberInfo& InfoOf(ServerNumber number);

/// The numbers an item has. A number of 0 that is in the file counts as well.
struct ServerNumbers {
	std::array<std::optional<uint16_t>, kServerNumberCount> values;

	[[nodiscard]] const std::optional<uint16_t>& operator[](ServerNumber number) const {
		return values[std::to_underlying(number)];
	}
	[[nodiscard]] bool empty() const {
		return *this == ServerNumbers{};
	}
	/// Does one of them decide who can pass a door?
	[[nodiscard]] bool closesDoor() const;

	bool operator==(const ServerNumbers&) const = default;
};

[[nodiscard]] ServerNumbers ServerNumbersOf(const Item& item);

/// The numbers a window offers for the item: those its kind can use and those it already has.
[[nodiscard]] std::vector<ServerNumber> OfferedServerNumbers(const Item& item);

/// Calls visit(name, number, value) for each one. Only a quest has a value.
template <typename Visit>
void ForEachServerNumber(const ServerNumbers& numbers, Visit visit) {
	constexpr std::optional<uint16_t> kNoValue;
	const auto show = [&](std::string_view name, ServerNumber number) {
		if (numbers[number]) {
			visit(name, *numbers[number], kNoValue);
		}
	};
	show("Key", ServerNumber::KeyNumber);
	show("Keyhole", ServerNumber::KeyholeNumber);
	show("Level", ServerNumber::DoorLevel);
	if (numbers[ServerNumber::QuestNumber] || numbers[ServerNumber::QuestValue]) {
		// The server takes a missing number as 0.
		visit(std::string_view("Quest"), numbers[ServerNumber::QuestNumber].value_or(0), numbers[ServerNumber::QuestValue]);
	}
	show("Chest quest", ServerNumber::ChestQuestNumber);
}

/// For example "Keyhole 4501, Quest 311, value 1".
[[nodiscard]] std::string DescribeServerNumbers(const ServerNumbers& numbers);

#endif // RME_GAME_SERVER_NUMBERS_H_
