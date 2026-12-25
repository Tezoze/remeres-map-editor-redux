//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/whole_file.h"

#include <fstream>
#include <iterator>
#include <system_error>
#include <utility>

namespace fs = std::filesystem;

namespace rme::quest {

	std::optional<std::string> ReadWholeFile(const fs::path& path) {
		std::error_code ec;
		if (!fs::is_regular_file(path, ec)) {
			return std::nullopt;
		}
		std::ifstream file(path, std::ios::binary);
		if (!file) {
			return std::nullopt;
		}
		std::string text(std::istreambuf_iterator<char>(file), {});
		return file.bad() ? std::nullopt : std::optional(std::move(text));
	}

	bool WriteWholeFile(const fs::path& file, std::string_view text) {
		std::error_code ec;
		fs::path target = file;
		if (fs::is_symlink(file, ec)) {
			target = fs::canonical(file, ec);
			if (ec) {
				return false;
			}
		}
		fs::path beside = target;
		beside += ".tmp";
		std::ofstream out(beside, std::ios::binary | std::ios::trunc);
		if (!out) {
			return false;
		}
		out << text;
		out.close();
		if (out) {
			if (const fs::file_status old = fs::status(target, ec); fs::exists(old)) {
				fs::permissions(beside, old.permissions(), ec);
			}
			fs::rename(beside, target, ec);
			if (!ec) {
				return true;
			}
		}
		fs::remove(beside, ec);
		return false;
	}

} // namespace rme::quest
