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
		const std::u8string utf8_name = it->path().filename().u8string();
		const std::string name(utf8_name.begin(), utf8_name.end());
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

std::vector<std::string> CrashMarker::Take(const fs::path& marker) {
	std::vector<std::string> files;
	std::ifstream file(marker);
	for (std::string line; std::getline(file, line);) {
		files.push_back(line);
	}
	file.close();

	std::error_code ec;
	fs::remove(marker, ec);
	return files;
}
