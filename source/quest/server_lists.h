//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_SERVER_LISTS_H_
#define RME_QUEST_SERVER_LISTS_H_

#include "quest/server_files.h"
#include "quest/server_outfits.h"
#include "quest/worn_items.h"

#include <cstdint>
#include <filesystem>

namespace rme::quest {

	/// What a server knows of a version, to compare its quest files with.
	struct ServerLists {
		ServerItems items;
		ServerOutfits outfits;
	};

	[[nodiscard]] ServerLists ReadListsOf(const std::filesystem::path& root, uint32_t version, const ReadFile& read);

} // namespace rme::quest

#endif // RME_QUEST_SERVER_LISTS_H_
