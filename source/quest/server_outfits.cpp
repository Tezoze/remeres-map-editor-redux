//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/server_outfits.h"

#include "io/tfs_rust_data.h"
#include "ext/pugixml.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <expected>
#include <format>
#include <ranges>
#include <span>
#include <utility>

namespace fs = std::filesystem;

namespace rme::quest {

	namespace {

		constexpr uint32_t FIRST_WITH_ADDONS = 780;

		bool isYes(std::string_view value) {
			static constexpr std::array<std::string_view, 5> WORDS{"yes", "true", "1", "YES", "TRUE"};
			return std::ranges::contains(WORDS, value);
		}

		std::expected<std::pair<uint32_t, OutfitKind>, std::string> readOutfit(const pugi::xml_node& node) {
			const std::string_view number = node.attribute("looktype").value();
			uint16_t look = 0;
			const auto read = std::from_chars(number.data(), number.data() + number.size(), look);
			if (number.empty() || read.ec != std::errc() || read.ptr != number.data() + number.size()) {
				return std::unexpected(std::format("\"{}\" is no number of an outfit", number));
			}
			OutfitKind kind;
			kind.name = node.attribute("name").value();
			if (kind.name.empty()) {
				return std::unexpected(std::format("the outfit {} has no name", look));
			}
			kind.male = node.attribute("type").as_int() == 1;
			const pugi::xml_attribute enabled = node.attribute("enabled");
			kind.enabled = !enabled || isYes(enabled.value());
			return std::pair(static_cast<uint32_t>(look), std::move(kind));
		}

		/// Also in the middle of the file, as the server finds them anywhere.
		class OutfitWalker : public pugi::xml_tree_walker {
		public:
			ServerOutfits list;

			bool for_each(pugi::xml_node& node) override {
				if (std::string_view(node.name()) != "outfit") {
					return true;
				}
				auto outfit = readOutfit(node);
				if (!outfit) {
					list = {.outfits = {}, .error = "outfits.xml: " + outfit.error()};
					return false;
				}
				list.outfits.insert_or_assign(outfit->first, std::move(outfit->second));
				return true;
			}
		};

		std::string nameOf(uint32_t look, const ServerOutfits& list) {
			const auto known = list.outfits.find(look);
			return known == list.outfits.end() ? std::to_string(look) : known->second.name;
		}

	} // namespace

	ServerOutfits ReadOutfitList(std::string_view xml) {
		pugi::xml_document document;
		const pugi::xml_parse_result result = document.load_buffer(xml.data(), xml.size());
		if (!result) {
			return {.outfits = {}, .error = std::format("outfits.xml: {}", result.description())};
		}
		OutfitWalker walker;
		document.traverse(walker);
		if (walker.list.outfits.empty() && walker.list.error.empty()) {
			walker.list.error = "outfits.xml: there is no outfit in it";
		}
		return std::move(walker.list);
	}

	ServerOutfits ReadOutfitsOf(const fs::path& root, uint32_t version, const ReadFile& read) {
		std::vector<fs::path> folders{root};
		for (const uint32_t one : tfs_rust::VersionChain(version)) {
			folders.push_back(root / "versions" / std::to_string(one));
		}
		ServerOutfits list{.outfits = {}, .error = "outfits.xml: the file cannot be read"};
		for (const fs::path& folder : folders | std::views::reverse) {
			if (const auto text = read(folder / "XML" / "outfits.xml")) {
				list = ReadOutfitList(*text);
				break;
			}
		}
		list.has_addons = version == 0 || version >= FIRST_WITH_ADDONS;
		return list;
	}

	std::vector<std::string> OutfitMistakes(const QuestOutfit& outfit, const ServerOutfits& list) {
		std::vector<std::string> mistakes;
		if (outfit.addon && !list.has_addons) {
			mistakes.emplace_back("this version has no addons");
		}
		std::vector<std::pair<uint32_t, OutfitKind>> found;
		for (size_t at = 0; at < outfit.looks.size(); ++at) {
			const uint32_t look = outfit.looks[at];
			if (std::ranges::contains(std::span(outfit.looks).first(at), look)) {
				mistakes.push_back(std::format("the outfit {} is given twice", look));
				continue;
			}
			if (!list.isKnown()) {
				continue;
			}
			const auto known = list.outfits.find(look);
			if (known == list.outfits.end()) {
				mistakes.push_back(std::format("there is no outfit {}", look));
				continue;
			}
			const OutfitKind& kind = known->second;
			if (!kind.enabled) {
				mistakes.push_back(std::format("the outfit {} ({}) is switched off", look, kind.name));
			}
			const auto other = std::ranges::find_if(found, [&](const auto& one) { return one.second.male == kind.male; });
			if (other != found.end()) {
				mistakes.push_back(
					std::format("the outfits {} ({}) and {} ({}) are for the same sex", other->first, other->second.name, look, kind.name)
				);
			}
			found.emplace_back(look, kind);
		}
		return mistakes;
	}

	std::optional<std::string> OutfitWarning(const QuestOutfit& outfit, const ServerOutfits& list) {
		if (outfit.looks.size() != 1) {
			return std::nullopt;
		}
		const uint32_t look = outfit.looks.front();
		const auto other = PartnerOf(look, list);
		if (!other) {
			return std::nullopt;
		}
		return std::format("only one sex gets the outfit {} ({}), the other one is {}", look, nameOf(look, list), *other);
	}

	std::optional<uint32_t> PartnerOf(uint32_t look, const ServerOutfits& list) {
		const auto known = list.outfits.find(look);
		if (known == list.outfits.end()) {
			return std::nullopt;
		}
		const auto partner = std::ranges::find_if(list.outfits, [&](const auto& other) {
			const OutfitKind& kind = other.second;
			return kind.enabled && kind.male != known->second.male && kind.name == known->second.name;
		});
		return partner == list.outfits.end() ? std::nullopt : std::optional(partner->first);
	}

	std::vector<uint32_t> OutfitChoices(const ServerOutfits& list, std::span<const uint32_t> now) {
		std::vector<uint32_t> choices;
		for (const auto& [look, kind] : list.outfits) {
			if (kind.enabled || std::ranges::contains(now, look)) {
				choices.push_back(look);
			}
		}
		std::ranges::stable_sort(choices, {}, [&](uint32_t look) {
			const OutfitKind& kind = list.outfits.at(look);
			return std::pair(std::string_view(kind.name), !kind.male);
		});
		for (const uint32_t look : now) {
			if (!std::ranges::contains(choices, look)) {
				choices.push_back(look);
			}
		}
		return choices;
	}

	std::string OutfitLabel(uint32_t look, const ServerOutfits& list) {
		const auto known = list.outfits.find(look);
		if (known == list.outfits.end()) {
			return std::format("{}, not in the list", look);
		}
		const OutfitKind& kind = known->second;
		return std::format("{}, {} ({}){}", kind.name, kind.male ? "male" : "female", look, kind.enabled ? "" : ", switched off");
	}

	QuestOutfit WithLook(QuestOutfit outfit, size_t at, std::optional<uint32_t> look, const ServerOutfits& list) {
		std::vector<uint32_t>& looks = outfit.looks;
		if (!look) {
			if (at < looks.size()) {
				looks.erase(looks.begin() + static_cast<ptrdiff_t>(at));
			}
			return outfit;
		}
		if (at > 0 && !looks.empty()) {
			looks.resize(std::max(looks.size(), at + 1));
			looks[at] = *look;
			return outfit;
		}
		const bool brings_partner = looks.size() < 2 || PartnerOf(looks[0], list) == looks[1];
		if (!brings_partner) {
			looks[0] = *look;
			return outfit;
		}
		looks = {*look};
		if (const auto partner = PartnerOf(*look, list)) {
			looks.push_back(*partner);
		}
		return outfit;
	}

	std::string OutfitText(const QuestOutfit& outfit, const ServerOutfits& list) {
		std::vector<std::string> names;
		for (const uint32_t look : outfit.looks) {
			std::string name = nameOf(look, list);
			if (!std::ranges::contains(names, name)) {
				names.push_back(std::move(name));
			}
		}
		std::string all;
		for (const std::string& name : names) {
			all += (all.empty() ? "" : " / ") + name;
		}
		const char* const what = !outfit.addon ? "the outfit" : outfit.addon == 1 ? "the first addon of" : "the second addon of";
		return std::format("gives {} {}", what, all);
	}

} // namespace rme::quest
