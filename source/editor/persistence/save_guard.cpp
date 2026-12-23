//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "editor/persistence/save_guard.h"

#include <algorithm>
#include <format>
#include <utility>

namespace fs = std::filesystem;

namespace {
	fs::path normalized(const fs::path& path) {
		std::error_code ec;
		const fs::path absolute = fs::absolute(path, ec);
		return (ec ? path : absolute).lexically_normal();
	}

	bool hasItemListBeside(const fs::path& map_file) {
		const fs::path folder = map_file.parent_path();
		std::error_code ec;
		return folder.filename() == "world" && fs::exists(folder.parent_path() / "items" / "items.ron", ec);
	}

	bool isUnchanged(const FileStamp& before, const FileStamp& now) {
		return before.existed == now.existed && before.size == now.size && before.time == now.time;
	}
} // namespace

FileStamp StampFile(const fs::path& path) {
	FileStamp stamp{.path = normalized(path)};
	std::error_code ec;
	stamp.existed = fs::exists(stamp.path, ec);
	if (!stamp.existed) {
		return stamp;
	}
	const auto size = fs::file_size(stamp.path, ec);
	stamp.size = ec ? 0 : size;
	const auto time = fs::last_write_time(stamp.path, ec);
	if (!ec) {
		stamp.time = time;
	}
	return stamp;
}

void RefreshStamps(std::vector<FileStamp>& stamps, std::span<const fs::path> files) {
	for (const fs::path& file : files) {
		FileStamp stamp = StampFile(file);
		std::erase_if(stamps, [&](const FileStamp& old) { return old.path == stamp.path; });
		stamps.push_back(std::move(stamp));
	}
}

std::vector<fs::path> FilesChangedSince(std::span<const FileStamp> stamps, std::span<const fs::path> targets) {
	std::vector<fs::path> changed;
	for (const fs::path& target : targets) {
		const FileStamp now = StampFile(target);
		const auto before = std::ranges::find(stamps, now.path, &FileStamp::path);
		if (before == stamps.end() ? now.existed : !isUnchanged(*before, now)) {
			changed.push_back(target);
		}
	}
	return changed;
}

bool IsInServerFolder(const fs::path& map_file) {
	if (map_file.empty()) {
		return false;
	}
	if (hasItemListBeside(normalized(map_file))) {
		return true;
	}
	// The map or its folder may be a link into a server folder.
	std::error_code ec;
	const fs::path resolved = fs::weakly_canonical(map_file, ec);
	return !ec && hasItemListBeside(resolved);
}

std::optional<std::string>
WhySaveIsRefused(std::span<const CompanionFile> companions, const fs::path& opened_from, const fs::path& target, MapDialect dialect) {
	if (dialect == MapDialect::TfsRust || IsInServerFolder(opened_from) || IsInServerFolder(target)) {
		return "Saving TFS-RUST maps is switched off until the editor can do it without loss.";
	}

	std::string unreadable;
	for (const CompanionFile& companion : companions) {
		if (companion.state == CompanionState::Unreadable) {
			unreadable += std::format("{} ({})\n", companion.name, companion.label);
		}
	}
	if (unreadable.empty()) {
		return std::nullopt;
	}
	return std::format(
		"These files could not be read when the map was opened:\n\n{}\n"
		"Saving would lose what they contain. Repair or move them, then open the map again.",
		unreadable
	);
}
