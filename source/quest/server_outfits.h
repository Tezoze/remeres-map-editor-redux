//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_SERVER_OUTFITS_H_
#define RME_QUEST_SERVER_OUTFITS_H_

#include "quest/quest_file.h"
#include "quest/server_files.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The outfits a server knows, from its outfits.xml, and what it says about those that a quest gives. The rules are those of its
// outfits.rs and quest_files/outfits.rs.
namespace rme::quest {

	struct OutfitKind {
		std::string name;
		bool male = false;
		/// Nobody can get one that is switched off.
		bool enabled = true;
		bool operator==(const OutfitKind&) const = default;
	};

	struct ServerOutfits {
		/// By their number, the looktype. Empty when the file was not read.
		std::map<uint32_t, OutfitKind> outfits;
		/// Why it could not be read, or empty.
		std::string error;
		/// Whether outfits have addons in this version.
		bool has_addons = true;

		[[nodiscard]] bool isKnown() const {
			return !outfits.empty();
		}
	};

	/// The text of an outfits.xml.
	[[nodiscard]] ServerOutfits ReadOutfitList(std::string_view xml);
	/// That of the newest folder for the version that has one, else that of the data folder.
	[[nodiscard]] ServerOutfits ReadOutfitsOf(const std::filesystem::path& root, uint32_t version, const ReadFile& read);

	/// Why nobody can get this, in the words of the server. Without a known list only what needs none.
	[[nodiscard]] std::vector<std::string> OutfitMistakes(const QuestOutfit& outfit, const ServerOutfits& list);
	/// Only one sex gets it, and the list has one for the other.
	[[nodiscard]] std::optional<std::string> OutfitWarning(const QuestOutfit& outfit, const ServerOutfits& list);
	/// The outfit of the same name for the other sex. Norseman and Nobleman have none: their partners have other names.
	[[nodiscard]] std::optional<uint32_t> PartnerOf(uint32_t look, const ServerOutfits& list);
	/// What to choose from: those that players can get and those in `now`, by their names, then the male one first. One that is
	/// not in the list stands at the end.
	[[nodiscard]] std::vector<uint32_t> OutfitChoices(const ServerOutfits& list, std::span<const uint32_t> now);
	/// "Norseman, male (251)"
	[[nodiscard]] std::string OutfitLabel(uint32_t look, const ServerOutfits& list);
	/// Chooses the first outfit or the second one, or takes it away. A first one brings its partner, unless the second was chosen
	/// by hand.
	[[nodiscard]] QuestOutfit WithLook(QuestOutfit outfit, size_t at, std::optional<uint32_t> look, const ServerOutfits& list);
	/// "gives the first addon of Norseman / Norsewoman". An outfit that is not in the list is its number.
	[[nodiscard]] std::string OutfitText(const QuestOutfit& outfit, const ServerOutfits& list);

} // namespace rme::quest

#endif // RME_QUEST_SERVER_OUTFITS_H_
