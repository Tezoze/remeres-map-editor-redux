#ifndef RME_TESTS_SUPPORT_REAL_FILES_H_
#define RME_TESTS_SUPPORT_REAL_FILES_H_

#include <catch2/catch_test_macros.hpp>

#include <cstdlib>
#include <filesystem>
#include <optional>

/// A folder with real files, named by an environment variable. Without the variable a test skips itself;
/// a folder that does not exist is a mistake of the caller.
inline std::optional<std::filesystem::path> realFolder(const char* variable) {
	const char* folder = std::getenv(variable);
	if (!folder) {
		return std::nullopt;
	}
	std::error_code ec;
	if (!std::filesystem::is_directory(folder, ec)) {
		FAIL(variable << " names a folder that does not exist: " << folder);
	}
	return std::filesystem::path(folder);
}

#endif // RME_TESTS_SUPPORT_REAL_FILES_H_
