//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "io/spawn_home_xml.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <span>
#include <sstream>
#include <tuple>
#include <utility>

namespace {
	/// More than any map is wide. Larger ones stay text, so that drawing them needs no care.
	constexpr int kLargestRadius = 0xFFFF;
	constexpr int kLargestFloor = 0xFF;

	using NumberSlot = std::pair<std::string_view, std::optional<int>*>;

	[[nodiscard]] constexpr char lower(char c) noexcept {
		return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
	}

	/// The server compares the names of these tags without regard to case.
	[[nodiscard]] bool isTag(const pugi::xml_node& node, std::string_view tag) noexcept {
		return std::ranges::equal(std::string_view(node.name()), tag, {}, lower);
	}

	/// Only a number that would be written the same way.
	[[nodiscard]] std::optional<int> readNumber(std::string_view text) {
		int number = 0;
		const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
		if (error != std::errc{} || std::to_string(number) != text) {
			return std::nullopt;
		}
		return number;
	}

	/// Sorts the attributes of a node into the known numbers, the name and the rest. False when a number is damaged or something
	/// stands twice.
	[[nodiscard]] bool readAttributes(
		const pugi::xml_node& node,
		std::span<const NumberSlot> numbers,
		std::optional<std::string>* name,
		SpawnAttributes& extra
	) {
		for (const pugi::xml_attribute attribute : node.attributes()) {
			const std::string_view key = attribute.name();
			const auto slot = std::ranges::find(numbers, key, &NumberSlot::first);
			if (slot != numbers.end()) {
				if (slot->second->has_value() || !(*slot->second = readNumber(attribute.value()))) {
					return false;
				}
			} else if (name && key == "name") {
				if (name->has_value()) {
					return false;
				}
				*name = attribute.value();
			} else if (std::ranges::contains(extra, key, &SpawnAttributes::value_type::first)) {
				return false;
			} else {
				extra.emplace_back(key, attribute.value());
			}
		}
		return true;
	}

	/// Empty for text that is only white space, such as an escaped blank.
	[[nodiscard]] std::string textOf(const pugi::xml_node& node) {
		std::ostringstream stream;
		node.print(stream, "", pugi::format_raw, pugi::encoding_utf8);
		std::string text = std::move(stream).str();
		if (node.type() == pugi::node_pcdata) {
			// The white space around words is only the indentation. Kept, it would grow with every save.
			constexpr std::string_view kWhite = " \t\r\n";
			text.erase(text.find_last_not_of(kWhite) + 1);
			text.erase(0, text.find_first_not_of(kWhite));
		}
		return text;
	}

	/// Nothing when the node is no ordinary creature.
	[[nodiscard]] std::optional<SpawnEntry> readCreature(const pugi::xml_node& node, int centre_z) {
		const bool is_npc = isTag(node, "npc");
		if ((!is_npc && !isTag(node, "monster")) || node.first_child()) {
			return std::nullopt;
		}
		SpawnEntry entry{.kind = is_npc ? SpawnEntry::Kind::Npc : SpawnEntry::Kind::Monster};
		std::optional<std::string> name;
		std::optional<int> x, y, z;
		const std::array<NumberSlot, 5> numbers{
			{{"x", &x}, {"y", &y}, {"z", &z}, {"spawntime", &entry.spawntime}, {"direction", &entry.direction}}
		};
		if (!readAttributes(node, numbers, &name, entry.extra) || !name || !x || !y || (z && (*z < 0 || *z > kLargestFloor))) {
			return std::nullopt;
		}
		entry.name = std::move(*name);
		entry.dx = *x;
		entry.dy = *y;
		if (z) {
			entry.dz = *z - centre_z;
		}
		return entry;
	}

	/// Nothing when the node is no ordinary <spawn>.
	[[nodiscard]] std::optional<SpawnHome> readHome(const pugi::xml_node& node) {
		if (!isTag(node, "spawn") || node.attribute("amount")) {
			return std::nullopt;
		}
		SpawnHome home;
		std::optional<int> x, y, z;
		const std::array<NumberSlot, 4> numbers{{{"centerx", &x}, {"centery", &y}, {"centerz", &z}, {"radius", &home.radius}}};
		if (!readAttributes(node, numbers, nullptr, home.extra) || !x || !y || !z) {
			return std::nullopt;
		}
		home.centre = Position(*x, *y, *z);
		if (!home.centre.isValid() || (home.radius && (*home.radius < 0 || *home.radius > kLargestRadius))) {
			return std::nullopt;
		}
		for (const pugi::xml_node child : node.children()) {
			if (auto creature = readCreature(child, home.centre.z)) {
				home.entries.push_back(std::move(*creature));
			} else if (std::string text = textOf(child); !text.empty()) {
				home.entries.push_back({.kind = SpawnEntry::Kind::Raw, .raw_xml = std::move(text)});
			}
		}
		return home;
	}

	void writeExtra(pugi::xml_node node, const SpawnAttributes& extra) {
		for (const auto& [name, value] : extra) {
			node.append_attribute(name.c_str()) = value.c_str();
		}
	}

	/// Returns how many parts were written: one, or none when the text is no XML.
	std::size_t writeRaw(pugi::xml_node parent, const std::string& xml) {
		// Text without a tag around it is not read.
		const std::string wrapped = "<raw>" + xml + "</raw>";
		pugi::xml_document doc;
		if (!doc.load_buffer(wrapped.data(), wrapped.size(), kSpawnParseFlags, pugi::encoding_utf8)) {
			return 0;
		}
		bool written = false;
		for (const pugi::xml_node node : doc.first_child().children()) {
			written = !parent.append_copy(node).empty() || written;
		}
		return written ? 1 : 0;
	}

	std::size_t writeEntry(pugi::xml_node spawn, const SpawnEntry& entry, int centre_z) {
		if (entry.kind == SpawnEntry::Kind::Raw) {
			return writeRaw(spawn, entry.raw_xml);
		}
		pugi::xml_node node = spawn.append_child(entry.kind == SpawnEntry::Kind::Npc ? "npc" : "monster");
		node.append_attribute("name") = entry.name.c_str();
		node.append_attribute("x") = entry.dx;
		node.append_attribute("y") = entry.dy;
		if (entry.dz) {
			node.append_attribute("z") = centre_z + *entry.dz;
		}
		if (entry.spawntime) {
			node.append_attribute("spawntime") = *entry.spawntime;
		}
		if (entry.direction) {
			node.append_attribute("direction") = *entry.direction;
		}
		writeExtra(node, entry.extra);
		return node ? 1 : 0;
	}

	std::size_t writeHome(pugi::xml_node root, const SpawnHome& home) {
		pugi::xml_node node = root.append_child("spawn");
		node.append_attribute("centerx") = home.centre.x;
		node.append_attribute("centery") = home.centre.y;
		node.append_attribute("centerz") = home.centre.z;
		if (home.radius) {
			node.append_attribute("radius") = *home.radius;
		}
		writeExtra(node, home.extra);
		std::size_t written = node ? 1 : 0;
		for (const SpawnEntry& entry : home.entries) {
			written += writeEntry(node, entry, home.centre.z);
		}
		return written;
	}
} // namespace

std::expected<SpawnFile, std::string> ReadSpawnFile(const pugi::xml_document& doc) {
	const pugi::xml_node root = doc.child("spawns");
	if (!root) {
		return std::unexpected("The spawn file has no <spawns> tag.");
	}
	if (root.first_attribute()) {
		return std::unexpected("The <spawns> tag of the spawn file has attributes the editor does not know.");
	}

	SpawnFile file;
	uint32_t file_order = 0;
	const auto keep = [&](const pugi::xml_node& node, SpawnRawBlock::Place place) {
		if (std::string text = textOf(node); !text.empty()) {
			file.raw.push_back({.file_order = file_order++, .xml = std::move(text), .place = place});
		}
	};
	auto place = SpawnRawBlock::Place::BeforeSpawns;
	for (const pugi::xml_node node : doc.children()) {
		if (node != root) {
			keep(node, place);
			continue;
		}
		place = SpawnRawBlock::Place::AfterSpawns;
		for (const pugi::xml_node child : root.children()) {
			if (auto home = readHome(child)) {
				home->file_order = file_order++;
				file.homes.push_back(std::move(*home));
			} else {
				keep(child, SpawnRawBlock::Place::InSpawns);
			}
		}
	}
	return file;
}

std::size_t WriteSpawnFile(const SpawnFile& file, pugi::xml_document& doc) {
	doc.append_child(pugi::node_declaration).append_attribute("version") = "1.0";

	struct Block {
		uint32_t file_order;
		Position centre;
		const SpawnHome* home;
		const SpawnRawBlock* raw;
	};
	std::vector<Block> blocks;
	blocks.reserve(file.homes.size() + file.raw.size());
	for (const SpawnHome& home : file.homes) {
		blocks.push_back({home.file_order, home.centre, &home, nullptr});
	}
	std::size_t written = 0;
	const auto writeAround = [&](SpawnRawBlock::Place place) {
		for (const SpawnRawBlock& raw : file.raw) {
			if (raw.place == place) {
				written += writeRaw(doc, raw.xml);
			}
		}
	};
	for (const SpawnRawBlock& raw : file.raw) {
		if (raw.place == SpawnRawBlock::Place::InSpawns) {
			blocks.push_back({raw.file_order, Position(), nullptr, &raw});
		}
	}
	std::ranges::stable_sort(blocks, [](const Block& a, const Block& b) {
		return std::tie(a.file_order, a.centre) < std::tie(b.file_order, b.centre);
	});

	writeAround(SpawnRawBlock::Place::BeforeSpawns);
	pugi::xml_node root = doc.append_child("spawns");
	for (const Block& block : blocks) {
		written += block.home ? writeHome(root, *block.home) : writeRaw(root, block.raw->xml);
	}
	writeAround(SpawnRawBlock::Place::AfterSpawns);
	return written;
}

bool IsXmlElement(std::string_view raw_xml) noexcept {
	return raw_xml.size() > 1 && raw_xml[0] == '<' && raw_xml[1] != '!' && raw_xml[1] != '?';
}
