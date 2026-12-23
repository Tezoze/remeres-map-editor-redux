#ifndef RME_RON_ITEM_CATALOG_H_
#define RME_RON_ITEM_CATALOG_H_

#include <cstdint>
#include <expected>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

/// The item catalog of a TFS-RUST server: `data/items/items.ron` and the `item_changes.ron` files on top of it.
namespace rme::ron {
	/// One value as written. A plain identifier (`Ground`) is a string whose `name` is the same text, a number that is
	/// no 64-bit integer is a string with its text. `Some(x)` is read as `x`.
	struct Value {
		std::variant<int64_t, bool, std::string, std::vector<Value>, std::map<std::string, Value, std::less<>>> data;
		std::string name; // identifier or record name: Ground, Field, Element

		bool operator==(const Value&) const = default;
	};

	using Fields = std::map<std::string, Value, std::less<>>;
	using Flags = std::set<std::string, std::less<>>;

	struct ItemRow {
		uint16_t id = 0;
		Fields fields; // all but id and flags
		Flags flags;

		[[nodiscard]] std::optional<int64_t> integer(std::string_view field) const;
		[[nodiscard]] std::string_view text(std::string_view field) const; // string or identifier, "" when absent
		[[nodiscard]] bool isTrue(std::string_view field) const;
		[[nodiscard]] bool has(std::string_view flag) const;

		bool operator==(const ItemRow&) const = default;
	};

	using Catalog = std::map<uint16_t, ItemRow>;

	/// Reads a whole `ItemCatalog(...)`. Errors start with the line number; the caller knows the file name.
	[[nodiscard]] std::expected<Catalog, std::string> ParseCatalog(std::string_view text);

	/// Puts one `ItemChanges(...)` on top of `catalog`, which stays as it was when there is an error.
	[[nodiscard]] std::expected<void, std::string> ApplyChanges(Catalog& catalog, std::string_view text);
} // namespace rme::ron

#endif
