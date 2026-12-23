//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "app/main.h"

#include "game/server_numbers.h"

#include "game/item.h"

#include "item_definitions/core/item_definition_store.h"

#include <format>
#include <iterator>

const ServerNumberInfo& InfoOf(ServerNumber number) {
	static const std::array<ServerNumberInfo, kServerNumberCount> kInfos{{
		{&Item::ATTR_KEY_NUMBER, "Key number", "Fits every door with the same keyhole number.\nWithout it the action ID counts as the key number."},
		{&Item::ATTR_KEYHOLE_NUMBER, "Keyhole number", "The number a key needs to lock and unlock this door.\nWithout it no key fits."},
		{&Item::ATTR_DOOR_LEVEL, "Door level", "The level a player needs to pass a level door.\nWithout it nobody can open the door."},
		{&Item::ATTR_DOOR_QUEST_NUMBER, "Quest number", "A quest door opens when the player's storage with this number\nis the same as the quest value."},
		{&Item::ATTR_DOOR_QUEST_VALUE, "Quest value", "What the player's storage must be.\nA storage that was never set counts as 0."},
		{&Item::ATTR_CHEST_QUEST_NUMBER, "Chest quest number", kChestQuestNote},
	}};
	return kInfos[std::to_underlying(number)];
}

bool ServerNumbers::closesDoor() const {
	return (*this)[ServerNumber::KeyholeNumber].value_or(0) != 0 || (*this)[ServerNumber::DoorLevel].value_or(0) != 0
		|| (*this)[ServerNumber::QuestNumber].value_or(0) != 0;
}

ServerNumbers ServerNumbersOf(const Item& item) {
	ServerNumbers numbers;
	for (size_t i = 0; i < kServerNumberCount; ++i) {
		if (const int32_t* value = item.getIntegerAttribute(*InfoOf(static_cast<ServerNumber>(i)).key)) {
			numbers.values[i] = static_cast<uint16_t>(*value);
		}
	}
	return numbers;
}

std::vector<ServerNumber> OfferedServerNumbers(const Item& item) {
	const ItemDefinitionView definition = item.getDefinition();
	const ServerNumbers present = ServerNumbersOf(item);
	const auto usable = [&](ServerNumber number) {
		switch (number) {
			case ServerNumber::KeyNumber:
				return definition.isKey();
			case ServerNumber::ChestQuestNumber:
				return item.asContainer() != nullptr;
			default:
				return definition.isDoor();
		}
	};
	std::vector<ServerNumber> offered;
	for (size_t i = 0; i < kServerNumberCount; ++i) {
		const auto number = static_cast<ServerNumber>(i);
		if (present[number] || usable(number)) {
			offered.push_back(number);
		}
	}
	return offered;
}

std::string DescribeServerNumbers(const ServerNumbers& numbers) {
	std::string text;
	ForEachServerNumber(numbers, [&](std::string_view name, uint16_t number, std::optional<uint16_t> value) {
		std::format_to(std::back_inserter(text), "{}{} {}", text.empty() ? "" : ", ", name, number);
		if (value) {
			std::format_to(std::back_inserter(text), ", value {}", *value);
		}
	});
	return text;
}
