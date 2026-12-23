//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "io/tfs_rust_data.h"

#include <span>
#include <string>
#include <system_error>

namespace fs = std::filesystem;

namespace {

	bool hasItemList(const fs::path& folder) {
		std::error_code ec;
		return fs::is_regular_file(folder / "items" / "items.ron", ec);
	}

	/// The same chains as in the server (data_paths.rs), with the most specific last.
	std::span<const uint32_t> versionChain(uint32_t rules_version) {
		static constexpr uint32_t V740[] = {740};
		static constexpr uint32_t V800[] = {800};
		static constexpr uint32_t V860[] = {800, 860};
		switch (rules_version) {
			case 740:
				return V740;
			case 800:
				return V800;
			case 860:
				return V860;
			default:
				return {};
		}
	}

} // namespace

namespace rme::tfs_rust {

	std::optional<DataRoot> FindDataRoot(const fs::path& map_file) {
		if (map_file.empty()) {
			return std::nullopt;
		}
		std::error_code ec;
		const fs::path absolute = fs::absolute(map_file, ec);
		fs::path world = (ec ? map_file : absolute).lexically_normal().parent_path();
		while (world.filename() != "world") {
			if (!world.has_relative_path()) {
				return std::nullopt;
			}
			world = world.parent_path();
		}

		const fs::path layer = world.parent_path();
		if (hasItemList(layer)) {
			return DataRoot{.root = layer, .layer = layer};
		}
		const fs::path versions = layer.parent_path();
		if (versions.filename() == "versions" && hasItemList(versions.parent_path())) {
			return DataRoot{.root = versions.parent_path(), .layer = layer};
		}
		for (fs::path above = layer; above.has_relative_path();) {
			above = above.parent_path();
			if (hasItemList(above / "data")) {
				return DataRoot{.root = above / "data", .layer = layer, .own = true};
			}
		}
		return std::nullopt;
	}

	std::vector<fs::path> ItemOverlays(const DataRoot& data, uint32_t rules_version) {
		std::vector<fs::path> overlays;
		const auto add = [&](const fs::path& folder) {
			std::error_code ec;
			fs::path file = folder / "item_changes.ron";
			if (fs::is_regular_file(file, ec)) {
				overlays.push_back(std::move(file));
			}
		};
		for (const uint32_t version : versionChain(rules_version)) {
			add(data.root / "versions" / std::to_string(version));
		}
		if (data.own) {
			add(data.layer);
		}
		return overlays;
	}

} // namespace rme::tfs_rust
