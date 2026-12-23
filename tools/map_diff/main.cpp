#include "map_xml_meaning.h"
#include "otbm_meaning.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace rme::map_diff;

namespace {
	enum ExitCode : int { kSame = 0, kDifferent = 1, kUnreadable = 2 };

	constexpr std::string_view kUsage
		= "Usage: map_diff BEFORE.otbm AFTER.otbm [--spawns BEFORE.xml AFTER.xml] [--houses BEFORE.xml AFTER.xml]\n";

	constexpr std::array<std::string_view, 13> kKindNames{
		"Header",
		"Tile",
		"Flags",
		"HouseId",
		"Order",
		"Item",
		"Attribute",
		"Contents",
		"Town",
		"Waypoint",
		"Spawn",
		"SpawnEntry",
		"House",
	};
	static_assert(kKindNames.size() == static_cast<size_t>(DiffKind::House) + 1);

	struct FilePair {
		std::filesystem::path before;
		std::filesystem::path after;
	};

	struct Arguments {
		FilePair maps;
		std::optional<FilePair> spawns;
		std::optional<FilePair> houses;
	};

	std::optional<Arguments> ParseArguments(const std::vector<std::string>& words) {
		if (words.size() < 2 || words.size() % 3 != 2 || words[0].starts_with("--") || words[1].starts_with("--")) {
			return std::nullopt;
		}
		Arguments arguments{{words[0], words[1]}, {}, {}};
		for (size_t place = 2; place < words.size(); place += 3) {
			if (words[place] != "--spawns" && words[place] != "--houses") {
				return std::nullopt;
			}
			std::optional<FilePair>& files = words[place] == "--spawns" ? arguments.spawns : arguments.houses;
			if (files) {
				return std::nullopt;
			}
			files = FilePair{words[place + 1], words[place + 2]};
		}
		return arguments;
	}

	std::expected<std::string, std::string> ReadFile(const std::filesystem::path& path) {
		std::ifstream stream(path, std::ios::binary | std::ios::ate);
		const std::streamoff size = stream ? static_cast<std::streamoff>(stream.tellg()) : -1;
		std::string bytes(size > 0 ? static_cast<size_t>(size) : 0, '\0');
		if (size < 0 || !stream.seekg(0) || !stream.read(bytes.data(), size)) {
			return std::unexpected("cannot read the file");
		}
		return bytes;
	}

	// Attributes also get one line per name: how many are lost, added and changed.
	void PrintAttributeCounts(const std::vector<const Difference*>& differences) {
		std::map<std::string, std::map<std::string_view, size_t>> counts;
		for (const Difference* difference : differences) {
			std::string_view change = "changed";
			if (difference->after == kNone) {
				change = "lost";
			} else if (difference->before == kNone) {
				change = "added";
			}
			++counts[difference->where.substr(difference->where.rfind(", ") + 2)][change];
		}
		for (const auto& [name, changes] : counts) {
			for (const auto& [change, count] : changes) {
				std::cout << std::format("  {} x {} {}\n", count, name, change);
			}
		}
	}

	void Print(const std::vector<Difference>& differences) {
		constexpr size_t kShown = 20;
		std::map<DiffKind, std::vector<const Difference*>> by_kind;
		for (const Difference& difference : differences) {
			by_kind[difference.kind].push_back(&difference);
		}
		for (const auto& [kind, found] : by_kind) {
			std::cout << std::format("{}: {}\n", kKindNames[static_cast<size_t>(kind)], found.size());
			if (kind == DiffKind::Attribute) {
				PrintAttributeCounts(found);
			}
			for (size_t place = 0; place < std::min(found.size(), kShown); ++place) {
				std::cout << std::format("    {}: {} -> {}\n", found[place]->where, found[place]->before, found[place]->after);
			}
			if (found.size() > kShown) {
				std::cout << std::format("    and {} more\n", found.size() - kShown);
			}
		}
	}

	// compare(before, after) gets the contents of the two files.
	int CompareFiles(const FilePair& files, auto compare) {
		std::array<std::string, 2> contents;
		for (size_t side = 0; side < contents.size(); ++side) {
			const std::filesystem::path& path = side == 0 ? files.before : files.after;
			auto read = ReadFile(path);
			if (!read) {
				std::cerr << std::format("map_diff: {}: {}\n", path.string(), read.error());
				return kUnreadable;
			}
			contents[side] = std::move(*read);
		}
		const std::expected<std::vector<Difference>, std::string> differences = compare(contents[0], contents[1]);
		if (!differences) {
			std::cerr << std::format("map_diff: {} and {}: {}\n", files.before.string(), files.after.string(), differences.error());
			return kUnreadable;
		}
		Print(*differences);
		return differences->empty() ? kSame : kDifferent;
	}

	std::span<const uint8_t> AsBytes(const std::string& contents) {
		return {reinterpret_cast<const uint8_t*>(contents.data()), contents.size()};
	}

	int Run(const Arguments& arguments) {
		int code = CompareFiles(arguments.maps, [](const std::string& before, const std::string& after) {
			return CompareOtbm(AsBytes(before), AsBytes(after));
		});
		if (arguments.spawns) {
			code = std::max(code, CompareFiles(*arguments.spawns, CompareSpawnXml));
		}
		if (arguments.houses) {
			code = std::max(code, CompareFiles(*arguments.houses, CompareHouseXml));
		}
		if (code == kSame) {
			std::cout << "No difference.\n";
		}
		return code;
	}
} // namespace

int main(int argc, char** argv) {
	const std::optional<Arguments> arguments = ParseArguments({argv + 1, argv + argc});
	if (!arguments) {
		std::cerr << kUsage;
		return kUnreadable;
	}
	try {
		return Run(*arguments);
	} catch (const std::exception& error) {
		std::cerr << "map_diff: " << error.what() << '\n';
		return kUnreadable;
	}
}
