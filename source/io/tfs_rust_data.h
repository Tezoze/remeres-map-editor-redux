//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_IO_TFS_RUST_DATA_H_
#define RME_IO_TFS_RUST_DATA_H_

#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

namespace rme::tfs_rust {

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

	/// The item changes on top of items.ron that exist, in the order they are applied.
	[[nodiscard]] std::vector<std::filesystem::path> ItemOverlays(const DataRoot& data, uint32_t rules_version);

} // namespace rme::tfs_rust

#endif // RME_IO_TFS_RUST_DATA_H_
