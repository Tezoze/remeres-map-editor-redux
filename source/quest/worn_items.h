//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_WORN_ITEMS_H_
#define RME_QUEST_WORN_ITEMS_H_

#include "quest/server_files.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>

// What a player can wear, from the item files of the server. The rules are those of worn_slots in its items.rs and of its
// quest_files/check.rs. The item list of the editor is that of the open map, and lacks items without a picture.
namespace rme::quest {

	struct WornKind {
		std::string name;
		/// SLOTP_* bits of the slots in which it is worn and not only held. 0: nobody can wear it.
		uint32_t slots = 0;
		/// Worn in the hands, with no hand free beside it.
		bool both_hands = false;
	};

	struct ServerItems {
		/// Every item of the version. Empty when the files were not read, or not to their end.
		std::map<uint32_t, WornKind> items;
		/// Why they could not be read, or empty.
		std::string error;

		[[nodiscard]] bool isKnown() const {
			return !items.empty();
		}
	};

	/// `files` is items.ron and then its changes, in the order in which they are applied.
	[[nodiscard]] ServerItems ReadItemList(std::span<const std::filesystem::path> files, const ReadFile& read);
	/// Those of a data folder and its folders for the version.
	[[nodiscard]] ServerItems ReadItemsOf(const std::filesystem::path& root, uint32_t version, const ReadFile& read);

	/// Without a known list: everything.
	[[nodiscard]] bool CanBeWorn(uint32_t id, const ServerItems& list);
	/// Why wears[at] cannot be worn together with those before it, in the words of the server. Without a known list: nothing.
	[[nodiscard]] std::optional<std::string> WornMistake(std::span<const uint32_t> wears, size_t at, const ServerItems& list);

} // namespace rme::quest

#endif // RME_QUEST_WORN_ITEMS_H_
