//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_IO_TFS_RUST_DATA_H_
#define RME_IO_TFS_RUST_DATA_H_

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "map/map_version_id.h"

namespace rme::tfs_rust {

	/// The only map header the server reads. An 8.00 map of another server has the same one.
	inline constexpr MapVersionID MAP_FORMAT = MAP_OTBM_3;
	inline constexpr uint32_t ITEMS_MAJOR = 2;
	inline constexpr uint32_t ITEMS_MINOR = 7;

	/// True when a map read with the server ids of 8.00 seems to store client ids. Editors write only the ground of a tile
	/// inline, so with the wrong item list many inline items are no ground.
	[[nodiscard]] constexpr bool LooksLikeClientIds(uint64_t inline_items, uint64_t inline_not_ground) noexcept {
		return inline_items > 1000 && inline_not_ground * 50 > inline_items;
	}

	/// The data folder of a TFS-RUST server, as seen from one of its maps.
	struct DataRoot {
		/// Holds items/items.ron and versions/.
		std::filesystem::path root;
		/// Holds the "world" folder of the map: the root, versions/<n>, or the operator's own folder.
		std::filesystem::path layer;
		bool own = false;
	};

	/// Nothing for a map outside a server folder.
	[[nodiscard]] std::optional<DataRoot> FindDataRoot(const std::filesystem::path& map_file);

	enum class Companion : uint8_t { Spawns, Houses };

	/// The name the server looks for first.
	[[nodiscard]] std::string CompanionNameFor(Companion kind, std::string_view stem);

	/// The file beside the map that the server reads, or the name for a new one. `header_name` is the name in the map file.
	[[nodiscard]] std::string CompanionName(
		Companion kind,
		std::string_view stem,
		std::string_view header_name,
		const std::function<bool(const std::string&)>& exists
	);

	/// The folders below versions/ that a version reads, the most specific last. The same chains as in the server (data_paths.rs).
	[[nodiscard]] std::span<const uint32_t> VersionChain(uint32_t rules_version);

	/// The item changes on top of items.ron that exist, in the order they are applied.
	[[nodiscard]] std::vector<std::filesystem::path> ItemOverlays(const DataRoot& data, uint32_t rules_version);

} // namespace rme::tfs_rust

#endif // RME_IO_TFS_RUST_DATA_H_
