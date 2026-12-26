//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/server_lists.h"

namespace rme::quest {

	ServerLists ReadListsOf(const std::filesystem::path& root, uint32_t version, const ReadFile& read) {
		return {.items = ReadItemsOf(root, version, read), .outfits = ReadOutfitsOf(root, version, read)};
	}

} // namespace rme::quest
