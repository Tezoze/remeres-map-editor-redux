//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_WHOLE_FILE_H_
#define RME_QUEST_WHOLE_FILE_H_

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

// Reads and writes files of the server whole, or not at all.
namespace rme::quest {

	enum class SaveResult : uint8_t {
		Saved,
		/// The file is not the one that was read or written last. Nothing was written.
		ChangedByOthers,
		Failed,
	};

	[[nodiscard]] std::optional<std::string> ReadWholeFile(const std::filesystem::path& file);

	/// Writes a file beside it first, so a full disk cannot leave half a file. The permissions stay, and a link stays a link:
	/// the file it leads to is written. The folder must be there.
	[[nodiscard]] bool WriteWholeFile(const std::filesystem::path& file, std::string_view text);

} // namespace rme::quest

#endif // RME_QUEST_WHOLE_FILE_H_
