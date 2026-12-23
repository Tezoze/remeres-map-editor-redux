//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_GAME_SPAWN_ENTRY_H_
#define RME_GAME_SPAWN_ENTRY_H_

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

/// Attributes the editor does not know, in the order of the file.
using SpawnAttributes = std::vector<std::pair<std::string, std::string>>;

/// One creature that belongs to a spawn of a TFS-RUST map.
struct SpawnEntry {
	enum class Kind : uint8_t {
		Monster,
		Npc,
		/// Anything else inside a spawn, kept as text.
		Raw,
	};

	Kind kind = Kind::Monster;
	/// As written in the file.
	std::string name{};
	/// From the centre of the spawn.
	int dx = 0;
	int dy = 0;
	std::optional<int> dz{};
	/// In seconds. The server takes 60 when it is missing.
	std::optional<int> spawntime{};
	std::optional<int> direction{};
	SpawnAttributes extra{};
	/// Only for Kind::Raw.
	std::string raw_xml{};

	bool operator==(const SpawnEntry&) const = default;
};

/// A part of the spawn file that is not an ordinary <spawn>, kept as text.
struct SpawnRawBlock {
	enum class Place : uint8_t {
		BeforeSpawns,
		InSpawns,
		AfterSpawns,
	};

	uint32_t file_order = 0;
	std::string xml{};
	Place place = Place::InSpawns;

	bool operator==(const SpawnRawBlock&) const = default;
};

#endif // RME_GAME_SPAWN_ENTRY_H_
