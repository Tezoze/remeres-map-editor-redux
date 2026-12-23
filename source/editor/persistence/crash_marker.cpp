//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "editor/persistence/crash_marker.h"

#include <charconv>
#include <format>
#include <fstream>
#include <limits>
#include <optional>
#include <string>
#include <string_view>

#ifdef _WIN32
	#ifndef WIN32_LEAN_AND_MEAN
		#define WIN32_LEAN_AND_MEAN
	#endif
	#ifndef NOMINMAX
		#define NOMINMAX
	#endif
	#include <windows.h>
#else
	#include <cerrno>
	#include <csignal>
	#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace {
	constexpr std::string_view kSharedMarker = ".saving.txt";
	constexpr std::string_view kPrefix = ".saving-";
	constexpr std::string_view kSuffix = ".txt";
	// First line of a marker with two lines for each backup. Older ones list only the backups, "<file>~".
	constexpr std::string_view kFormat = "rme-save-2";

	std::string toUtf8(const fs::path& path) {
		const std::u8string utf8 = path.u8string();
		return {utf8.begin(), utf8.end()};
	}

	fs::path fromUtf8(std::string_view utf8) {
		return std::u8string(utf8.begin(), utf8.end());
	}

	std::optional<uint32_t> processIdOf(std::string_view name) {
		if (!name.starts_with(kPrefix) || !name.ends_with(kSuffix) || name.size() <= kPrefix.size() + kSuffix.size()) {
			return std::nullopt;
		}
		const std::string_view digits = name.substr(kPrefix.size(), name.size() - kPrefix.size() - kSuffix.size());
		uint32_t process_id = 0;
		const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), process_id);
		if (error != std::errc() || end != digits.data() + digits.size()) {
			return std::nullopt;
		}
		return process_id;
	}
} // namespace

uint32_t CrashMarker::CurrentProcessId() {
#ifdef _WIN32
	return GetCurrentProcessId();
#else
	return static_cast<uint32_t>(getpid());
#endif
}

bool CrashMarker::IsProcessRunning(uint32_t process_id) {
	if (process_id == 0) {
		return false;
	}
#ifdef _WIN32
	const HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, process_id);
	if (!process) {
		return GetLastError() == ERROR_ACCESS_DENIED;
	}
	const bool running = WaitForSingleObject(process, 0) == WAIT_TIMEOUT;
	CloseHandle(process);
	return running;
#else
	// kill() gives zero and negative numbers another meaning.
	if (process_id > static_cast<uint32_t>(std::numeric_limits<pid_t>::max())) {
		return false;
	}
	return kill(static_cast<pid_t>(process_id), 0) == 0 || errno == EPERM;
#endif
}

fs::path CrashMarker::PathFor(const fs::path& directory, uint32_t process_id) {
	return directory / std::format("{}{}{}", kPrefix, process_id, kSuffix);
}

std::vector<fs::path> CrashMarker::FindAbandoned(const fs::path& directory, const std::function<bool(uint32_t)>& is_running) {
	std::vector<fs::path> abandoned;
	std::error_code ec;
	for (fs::directory_iterator it(directory, ec), end; !ec && it != end; it.increment(ec)) {
		const std::string name = toUtf8(it->path().filename());
		if (name == kSharedMarker) {
			abandoned.push_back(it->path());
			continue;
		}
		const auto process_id = processIdOf(name);
		if (process_id && (*process_id == CurrentProcessId() || !is_running(*process_id))) {
			abandoned.push_back(it->path());
		}
	}
	return abandoned;
}

void CrashMarker::Write(const fs::path& marker, const InterruptedSave& save) {
	std::ofstream file(marker, std::ios::trunc);
	file << kFormat << '\n' << toUtf8(save.map) << '\n';
	for (const auto& [backup, target] : save.backups) {
		file << toUtf8(backup) << '\n' << toUtf8(target) << '\n';
	}
}

InterruptedSave CrashMarker::Take(const fs::path& marker) {
	std::vector<std::string> lines;
	std::ifstream file(marker);
	// A line without its end was cut off.
	for (std::string line; std::getline(file, line) && !file.eof();) {
		lines.push_back(line);
	}
	file.close();

	std::error_code ec;
	fs::remove(marker, ec);

	InterruptedSave save;
	if (lines.empty()) {
		return save;
	}
	if (lines.front() == kFormat) {
		if (lines.size() > 1) {
			save.map = fromUtf8(lines[1]);
		}
		for (size_t i = 3; i < lines.size(); i += 2) {
			save.backups.push_back({.backup = fromUtf8(lines[i - 1]), .target = fromUtf8(lines[i])});
		}
		return save;
	}

	const auto withoutTilde = [](std::string_view line) { return fromUtf8(line.substr(0, line.size() - 1)); };
	if (lines.front().ends_with('~')) {
		save.map = withoutTilde(lines.front());
	}
	for (const std::string& line : lines) {
		if (line.ends_with('~')) {
			save.backups.push_back({.backup = fromUtf8(line), .target = withoutTilde(line)});
		}
	}
	return save;
}

std::vector<SaveBackup> CrashMarker::PutBack(const InterruptedSave& save) {
	std::vector<SaveBackup> failed;
	for (const SaveBackup& file : save.backups) {
		std::error_code ec;
		fs::rename(file.backup, file.target, ec);
		if (ec) {
			failed.push_back(file);
		}
	}
	return failed;
}
