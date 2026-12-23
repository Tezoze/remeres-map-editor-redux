#include "item_definitions/formats/ron/ron_item_parser.h"

#include "item_definitions/formats/ron/ron_item_rows.h"
#include "util/file_system.h"

#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {
	std::expected<std::string, std::string> readFile(const std::filesystem::path& path) {
		std::error_code ec;
		std::ifstream file;
		if (std::filesystem::is_regular_file(path, ec)) {
			file.open(path, std::ios::binary);
		}
		if (!file.is_open()) {
			return std::unexpected("The file cannot be opened.");
		}
		std::string text(std::istreambuf_iterator<char>(file), {});
		if (file.bad()) {
			return std::unexpected("The file cannot be read.");
		}
		return text;
	}

	std::expected<void, std::string> checkFields(const rme::ron::Catalog& catalog) {
		for (const auto& [id, row] : catalog) {
			if (auto problem = rme::ron::FindUnusableField(row)) {
				return std::unexpected(*std::move(problem));
			}
		}
		return {};
	}

	/// Puts one file on top of `catalog`, or reads the base when there is none yet.
	std::expected<void, std::string> addLayer(std::optional<rme::ron::Catalog>& catalog, const std::filesystem::path& path) {
		const auto text = readFile(path);
		if (!text) {
			return std::unexpected(text.error());
		}
		if (catalog) {
			if (auto applied = rme::ron::ApplyChanges(*catalog, *text); !applied) {
				return applied;
			}
		} else {
			auto base = rme::ron::ParseCatalog(*text);
			if (!base) {
				return std::unexpected(base.error());
			}
			catalog = *std::move(base);
		}
		// Checked per file, so that the message can name the file.
		return checkFields(*catalog);
	}
} // namespace

bool RonItemParser::parse(
	const ItemDefinitionLoadInput& input,
	ItemDefinitionFragments& fragments,
	wxString& error,
	std::vector<std::string>& /*warnings*/
) const {
	std::vector<std::filesystem::path> files{input.item_catalog.items_ron};
	files.append_range(input.item_catalog.overlays);

	std::optional<rme::ron::Catalog> catalog;
	for (const std::filesystem::path& file : files) {
		if (const auto added = addLayer(catalog, file); !added) {
			error = wxString::FromUTF8(std::format("{}: {}", FileSystem::PathToUtf8(file), added.error()));
			return false;
		}
	}
	fragments.ron = *std::move(catalog);
	return true;
}
