//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_EDITOR_PERSISTENCE_CRASH_MARKER_H_
#define RME_EDITOR_PERSISTENCE_CRASH_MARKER_H_

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

// A marker lies in the user's data folder while a save runs and lists the backups of that save.
// Each editor has its own, so that a second editor does not take a running save for a crash.
namespace CrashMarker {
	[[nodiscard]] uint32_t CurrentProcessId();
	[[nodiscard]] bool IsProcessRunning(uint32_t process_id);

	[[nodiscard]] std::filesystem::path PathFor(const std::filesystem::path& directory, uint32_t process_id);

	// Markers whose editor is gone, and the ".saving.txt" of versions that shared one marker.
	// Call it before this editor saves: a marker with its own process id is then from an earlier run.
	[[nodiscard]] std::vector<std::filesystem::path>
	FindAbandoned(const std::filesystem::path& directory, const std::function<bool(uint32_t)>& is_running = IsProcessRunning);

	// Reads the listed files, one per line, and removes the marker.
	[[nodiscard]] std::vector<std::string> Take(const std::filesystem::path& marker);
} // namespace CrashMarker

#endif // RME_EDITOR_PERSISTENCE_CRASH_MARKER_H_
