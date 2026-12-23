//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "io/server_house_xml.h"

#include "game/house.h"
#include "map/map.h"

#include <algorithm>
#include <charconv>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace {
	std::string lowerCase(std::string_view text) {
		std::string lower;
		std::ranges::transform(text, std::back_inserter(lower), [](char c) {
			return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
		});
		return lower;
	}

	/// The server takes 0 for a number that is missing or damaged. All numbers of a house are unsigned.
	template <std::integral Number>
	Number readNumber(const pugi::xml_node& node, const char* name) {
		std::string_view text = node.attribute(name).value();
		if (text.starts_with('+')) {
			text.remove_prefix(1);
		}
		Number number = 0;
		const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
		return error == std::errc{} && end == text.data() + text.size() ? std::max(number, Number{0}) : Number{0};
	}

	std::string_view trimmed(std::string_view text) {
		constexpr std::string_view spaces = " \t\n\v\f\r";
		const size_t first = text.find_first_not_of(spaces);
		return first == std::string_view::npos ? std::string_view() : text.substr(first, text.find_last_not_of(spaces) - first + 1);
	}

	/// The same rule as house_is_guild_hall in the server (houses_xml.rs): without the attribute, the name decides.
	bool isGuildhall(const pugi::xml_node& node) {
		const std::string value = lowerCase(trimmed(node.attribute("guildhall").value()));
		if (value == "true" || value == "1") {
			return true;
		}
		if (value == "false" || value == "0") {
			return false;
		}
		const std::string name = lowerCase(node.attribute("name").value());
		return name.starts_with("guild") || name.contains(" guild") || name.contains("guildhall");
	}

	/// The position (0, 0, 0) means none.
	Position readExit(const pugi::xml_node& node) {
		const Position exit(
			readNumber<uint16_t>(node, "entryx"),
			readNumber<uint16_t>(node, "entryy"),
			readNumber<uint8_t>(node, "entryz")
		);
		return exit.x != 0 && exit.y != 0 && exit.isValid() ? exit : Position();
	}

	/// The row the server uses for each house. When there are several, the last one counts.
	std::map<uint32_t, pugi::xml_node> usedRows(const pugi::xml_node& root) {
		std::map<uint32_t, pugi::xml_node> rows;
		for (const pugi::xml_node node : root.children("house")) {
			if (const auto id = readNumber<uint32_t>(node, "houseid"); id != 0) {
				rows[id] = node;
			}
		}
		return rows;
	}

	void setValue(pugi::xml_node& node, const char* name, const auto& value) {
		pugi::xml_attribute attribute = node.attribute(name);
		if (!attribute) {
			attribute = node.append_attribute(name);
		}
		attribute = value;
	}

	/// Leaves the text of a value alone when it already means what the house has.
	void updateRow(pugi::xml_node node, const House& house) {
		const bool is_new = !node.first_attribute();
		if (is_new || house.name != node.attribute("name").value()) {
			setValue(node, "name", house.name.c_str());
		}
		if (is_new || house.getID() != readNumber<uint32_t>(node, "houseid")) {
			setValue(node, "houseid", house.getID());
		}
		if (const Position& exit = house.getExit(); is_new || exit != readExit(node)) {
			setValue(node, "entryx", exit.x);
			setValue(node, "entryy", exit.y);
			setValue(node, "entryz", exit.z);
		}
		if (is_new || house.rent != readNumber<int32_t>(node, "rent")) {
			setValue(node, "rent", house.rent);
		}
		if (is_new || house.townid != readNumber<uint32_t>(node, "townid")) {
			setValue(node, "townid", house.townid);
		}
		if (is_new || house.getFileSize() != readNumber<int32_t>(node, "size")) {
			setValue(node, "size", house.getFileSize());
		}
		// After the name, which may decide it.
		if (house.guildhall != isGuildhall(node)) {
			setValue(node, "guildhall", house.guildhall);
		}
	}

	/// False for a house that only has tiles on the map. Without a row the server treats it the same.
	bool isDescribed(const House& house) {
		return !house.name.empty() || house.getExit() != Position() || house.rent != 0 || house.townid != 0 || house.guildhall
			|| house.file_size;
	}
} // namespace

bool LoadServerHouses(Map& map, const pugi::xml_document& doc) {
	const pugi::xml_node root = doc.child("houses");
	if (!root) {
		return false;
	}
	for (const auto& [id, node] : usedRows(root)) {
		House* house = map.houses.getHouse(id);
		if (!house) {
			auto without_tiles = std::make_unique<House>(map);
			house = without_tiles.get();
			house->setID(id);
			map.houses.addHouse(std::move(without_tiles));
		}
		house->file_id = id;
		house->name = node.attribute("name").value();
		house->setExit(readExit(node));
		house->rent = readNumber<int32_t>(node, "rent");
		house->guildhall = isGuildhall(node);
		house->townid = readNumber<uint32_t>(node, "townid");
		house->file_size = readNumber<int32_t>(node, "size");
		house->tiles_at_load = static_cast<int32_t>(house->getTiles().size());
	}
	map.house_document = std::make_unique<pugi::xml_document>();
	map.house_document->reset(doc);
	return true;
}

void WriteServerHouses(const Map& map, pugi::xml_document& doc) {
	if (map.house_document) {
		doc.reset(*map.house_document);
	} else {
		doc.append_child(pugi::node_declaration).append_attribute("version") = "1.0";
		doc.append_child("houses");
	}
	pugi::xml_node root = doc.child("houses");

	std::map<uint32_t, const House*> by_file_id;
	for (const auto& [id, house] : map.houses) {
		if (house->file_id != 0) {
			by_file_id[house->file_id] = house.get();
		}
	}

	const auto used_rows = usedRows(root);
	for (pugi::xml_node node = root.child("house"), next; node; node = next) {
		next = node.next_sibling("house");
		const auto id = readNumber<uint32_t>(node, "houseid");
		if (id == 0) {
			continue;
		}
		const auto house = by_file_id.find(id);
		if (used_rows.at(id) != node) {
			// The server would fall back to this row when the one it uses is gone.
			if (house == by_file_id.end() || house->second->getID() != id) {
				root.remove_child(node);
			}
		} else if (house == by_file_id.end()) {
			root.remove_child(node);
		} else {
			updateRow(node, *house->second);
		}
	}

	for (const auto& [id, house] : map.houses) {
		if (house->file_id == 0 && isDescribed(*house)) {
			updateRow(root.append_child("house"), *house);
		}
	}
}
