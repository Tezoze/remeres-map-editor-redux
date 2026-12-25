//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "quest/worn_items.h"

#include "io/tfs_rust_data.h"
#include "item_definitions/core/item_definition_types.h"
#include "item_definitions/formats/ron/ron_item_catalog.h"

#include <algorithm>
#include <array>
#include <expected>
#include <format>
#include <string_view>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace rme::quest {

	namespace {

		using Word = std::pair<std::string_view, uint32_t>;

		// The words for the hands are missing: every item can be held there, so they say nothing.
		constexpr std::array<Word, 8> BODY_SLOTS{{
			{"head", SLOTP_HEAD},
			{"necklace", SLOTP_NECKLACE},
			{"backpack", SLOTP_BACKPACK},
			{"body", SLOTP_ARMOR},
			{"legs", SLOTP_LEGS},
			{"feet", SLOTP_FEET},
			{"ring", SLOTP_RING},
			{"ammo", SLOTP_AMMO},
		}};
		constexpr std::array<Word, 7> WEAPON_SLOTS{{
			{"sword", SLOTP_HAND},
			{"club", SLOTP_HAND},
			{"axe", SLOTP_HAND},
			{"shield", SLOTP_HAND},
			{"distance", SLOTP_HAND},
			{"wand", SLOTP_HAND},
			{"ammunition", SLOTP_AMMO},
		}};

		/// 0 for a word that is not there.
		uint32_t slotsOf(std::span<const Word> words, std::string_view word) {
			const auto found = std::ranges::find(words, word, &Word::first);
			return found == words.end() ? 0 : found->second;
		}

		/// Without the blanks around it, in small letters.
		std::string wordOf(std::string_view text) {
			static constexpr std::string_view BLANK = " \t\r\n";
			const size_t begin = text.find_first_not_of(BLANK);
			if (begin == std::string_view::npos) {
				return {};
			}
			std::string word(text.substr(begin, text.find_last_not_of(BLANK) - begin + 1));
			std::ranges::transform(word, word.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
			return word;
		}

		std::expected<void, std::string> addFile(std::optional<ron::Catalog>& catalog, const std::string& text) {
			if (catalog) {
				return ron::ApplyChanges(*catalog, text);
			}
			auto base = ron::ParseCatalog(text);
			if (!base) {
				return std::unexpected(std::move(base.error()));
			}
			catalog = std::move(*base);
			return {};
		}

		WornKind wornKindOf(const ron::ItemRow& row) {
			const std::string slot = wordOf(row.text("slot_type"));
			const uint32_t body = slotsOf(BODY_SLOTS, slot);
			WornKind kind;
			kind.name = row.text("name");
			kind.slots = body != 0 ? body : slotsOf(WEAPON_SLOTS, wordOf(row.text("weapon_type")));
			kind.both_hands = kind.slots == SLOTP_HAND && slot == "two-handed";
			return kind;
		}

	} // namespace

	ServerItems ReadItemList(std::span<const fs::path> files, const ReadFile& read) {
		std::optional<ron::Catalog> catalog;
		for (const fs::path& file : files) {
			const auto text = read(file);
			const auto added = text ? addFile(catalog, *text) : std::unexpected(std::string("the file cannot be read"));
			if (!added) {
				return {.items = {}, .error = std::format("{}: {}", file.filename().string(), added.error())};
			}
		}
		if (!catalog) {
			return {};
		}
		ServerItems list;
		for (const auto& [id, row] : *catalog) {
			list.items.emplace_hint(list.items.end(), id, wornKindOf(row));
		}
		if (list.items.empty()) {
			list.error = std::format("{}: there is no item in it", files.front().filename().string());
		}
		return list;
	}

	ServerItems ReadItemsOf(const fs::path& root, uint32_t version, const ReadFile& read) {
		std::vector<fs::path> files{root / "items" / "items.ron"};
		files.append_range(tfs_rust::ItemOverlays({.root = root, .layer = root}, version));
		return ReadItemList(files, read);
	}

	bool CanBeWorn(uint32_t id, const ServerItems& list) {
		return !WornMistake(std::span(&id, 1), 0, list);
	}

	std::optional<std::string> WornMistake(std::span<const uint32_t> wears, size_t at, const ServerItems& list) {
		if (!list.isKnown()) {
			return std::nullopt;
		}
		const uint32_t id = wears[at];
		const auto known = list.items.find(id);
		if (known == list.items.end()) {
			return std::format("there is no item {}", id);
		}
		const WornKind& kind = known->second;
		if (kind.slots == 0) {
			return std::format("nobody can wear the item {} ({})", id, kind.name);
		}
		size_t beside = 0;
		bool both_hands = kind.both_hands;
		auto first = list.items.end();
		for (const uint32_t before : wears.first(at)) {
			const auto other = list.items.find(before);
			if (other == list.items.end() || (other->second.slots & kind.slots) == 0) {
				continue;
			}
			first = beside == 0 ? other : first;
			both_hands |= other->second.both_hands;
			++beside;
		}
		// Two hands hold two things, but only one of those that need both.
		const bool fits = beside == 0 || (kind.slots == SLOTP_HAND && beside < 2 && !both_hands);
		if (fits) {
			return std::nullopt;
		}
		return std::format(
			"nobody can wear the item {} ({}) and the item {} ({}) at once",
			id,
			kind.name,
			first->first,
			first->second.name
		);
	}

} // namespace rme::quest
