//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_IO_SPAWN_HOME_XML_H_
#define RME_IO_SPAWN_HOME_XML_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "ext/pugixml.hpp"
#include "game/spawn_entry.h"
#include "map/position.h"

/// A <spawn> of a TFS-RUST spawn file with the creatures that belong to it.
struct SpawnHome {
	uint32_t file_order = 0;
	Position centre{};
	/// The server takes -1 when it is missing.
	std::optional<int> radius{};
	SpawnAttributes extra{};
	std::vector<SpawnEntry> entries{};
};

struct SpawnFile {
	std::vector<SpawnHome> homes;
	std::vector<SpawnRawBlock> raw;
};

/// The default of pugixml drops comments and processing instructions.
inline constexpr unsigned int kSpawnParseFlags = pugi::parse_default | pugi::parse_comments | pugi::parse_pi;

/// Returns what is wrong when the file could not be written back without loss. `doc` must be read with kSpawnParseFlags.
[[nodiscard]] std::expected<SpawnFile, std::string> ReadSpawnFile(const pugi::xml_document& doc);

/// Fills an empty document. Returns how many spawns, entries and raw blocks were written.
[[nodiscard]] std::size_t WriteSpawnFile(const SpawnFile& file, pugi::xml_document& doc);

/// False for comments and other text the server skips.
[[nodiscard]] bool IsXmlElement(std::string_view raw_xml) noexcept;

#endif // RME_IO_SPAWN_HOME_XML_H_
