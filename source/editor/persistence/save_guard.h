//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_EDITOR_PERSISTENCE_SAVE_GUARD_H_
#define RME_EDITOR_PERSISTENCE_SAVE_GUARD_H_

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "map/map_version_id.h"

enum class CompanionState : uint8_t {
	Absent,
	Loaded,
	Unreadable,
};

// What a file looked like when the editor last read or wrote it.
struct FileStamp {
	std::filesystem::path path;
	bool existed = false;
	std::uintmax_t size = 0;
	std::filesystem::file_time_type time{};
};

// A file that belongs to a map, such as its spawns or houses.
struct CompanionFile {
	std::string label;
	std::string name;
	CompanionState state = CompanionState::Absent;
};

[[nodiscard]] FileStamp StampFile(const std::filesystem::path& path);
void RefreshStamps(std::vector<FileStamp>& stamps, std::span<const std::filesystem::path> files);

// The targets that differ from their stamp, or that exist although the editor never read them.
[[nodiscard]] std::vector<std::filesystem::path>
FilesChangedSince(std::span<const FileStamp> stamps, std::span<const std::filesystem::path> targets);

// True for <x>/world/<map> when <x>/items/items.ron exists.
[[nodiscard]] bool IsInServerFolder(const std::filesystem::path& map_file);

// The message for the user, or nullopt when the map may be saved.
[[nodiscard]] std::optional<std::string> WhySaveIsRefused(
	std::span<const CompanionFile> companions,
	const std::filesystem::path& opened_from,
	const std::filesystem::path& target,
	MapDialect dialect
);

#endif // RME_EDITOR_PERSISTENCE_SAVE_GUARD_H_
