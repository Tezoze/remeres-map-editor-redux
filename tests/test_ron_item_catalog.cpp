#include "item_definitions/formats/ron/ron_item_catalog.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using Catch::Matchers::ContainsSubstring;
using rme::ron::ApplyChanges;
using rme::ron::Catalog;
using rme::ron::Fields;
using rme::ron::Flags;
using rme::ron::ItemRow;
using rme::ron::ParseCatalog;
using rme::ron::Value;

namespace {
	Catalog Parsed(const std::string& text) {
		auto catalog = ParseCatalog(text);
		INFO((catalog ? std::string() : catalog.error()));
		REQUIRE(catalog.has_value());
		return *std::move(catalog);
	}

	bool IsUtf8(std::string_view text) {
		for (size_t at = 0; at < text.size();) {
			const auto lead = static_cast<uint8_t>(text[at]);
			const size_t length = lead < 0x80 ? 1 : lead < 0xC0 ? 0 : lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : lead < 0xF8 ? 4 : 0;
			if (length == 0 || at + length > text.size()) {
				return false;
			}
			uint32_t code = length == 1 ? lead : lead & (0x7F >> length);
			for (const char next : text.substr(at + 1, length - 1)) {
				if ((next & 0xC0) != 0x80) {
					return false;
				}
				code = (code << 6) | (next & 0x3F);
			}
			constexpr uint32_t smallest[] = {0, 0, 0x80, 0x800, 0x10000};
			if (code < smallest[length] || code > 0x10FFFF || (code >= 0xD800 && code < 0xE000)) {
				return false;
			}
			at += length;
		}
		return true;
	}

	/// The editor shows an error text that is not UTF-8 as an empty message.
	std::string Readable(const std::string& error) {
		CHECK(IsUtf8(error));
		return error;
	}

	std::string CatalogError(const std::string& text) {
		const auto catalog = ParseCatalog(text);
		REQUIRE_FALSE(catalog.has_value());
		return Readable(catalog.error());
	}

	/// The first row of a catalog that holds only `Item(id: 1, name: "x", <fields>)`.
	ItemRow RowWith(const std::string& fields) {
		return Parsed("ItemCatalog(items: [Item(id: 1, name: \"x\", " + fields + ")])").at(1);
	}

	std::string Changes(const std::string& changed, const std::string& added = "") {
		return std::format("ItemChanges(changed: [{}], added: [{}])", changed, added);
	}

	/// Applies changes that must be refused and checks that the catalog stays as it was.
	std::string ChangeError(const std::string& changes) {
		const Catalog before = Parsed(R"(ItemCatalog(items: [Item(id: 1, name: "one"), Item(id: 2, name: "two")]))");
		Catalog catalog = before;
		const auto applied = ApplyChanges(catalog, changes);
		REQUIRE_FALSE(applied.has_value());
		CHECK(catalog == before);
		return Readable(applied.error());
	}

	std::string ReadFile(const std::filesystem::path& path) {
		std::ifstream file(path, std::ios::binary);
		INFO(path.string());
		REQUIRE(file.is_open());
		return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
	}
} // namespace

TEST_CASE("reads_every_value_form", "[ron_item_catalog]") {
	const Catalog catalog = Parsed(R"(// a comment before the catalog
ItemCatalog(
    items: [
        /* a block /* in a block */ comment */
        Item(id: 7, name: "say \"hi\"",
            group: Ground, // after a value
            flags: [BlockSolid, Stackable],
            weight: 1070,
            attack: -5,
            disguise: 4515,
            rotate_to: Some(4516),
            destroy_to: None,
            force_use: true,
            readable: false,
            vocations: ["knight", "elite knight"],
            slot_type: "two-handed",
            field: Field(kind: Fire, init_damage: 20),
        ),
    ],
))");
	REQUIRE(catalog.size() == 1);
	const ItemRow& row = catalog.at(7);
	CHECK(row.id == 7);
	CHECK(row.text("name") == "say \"hi\"");
	CHECK(row.text("group") == "Ground");
	CHECK(row.fields.at("group") == Value{.data = "Ground", .name = "Ground"});
	CHECK(row.flags == Flags{"BlockSolid", "Stackable"});
	CHECK(row.has("Stackable"));
	CHECK_FALSE(row.has("Moveable"));
	CHECK(row.integer("weight") == 1070);
	CHECK(row.integer("attack") == -5);
	CHECK(row.integer("disguise") == 4515);
	CHECK(row.integer("rotate_to") == 4516);
	CHECK_FALSE(row.fields.contains("destroy_to"));
	CHECK(row.isTrue("force_use"));
	CHECK_FALSE(row.isTrue("readable"));
	CHECK(row.fields.contains("readable"));
	CHECK(
		row.fields.at("vocations").data
		== decltype(Value::data)(std::vector<Value>{{.data = "knight", .name = {}}, {.data = "elite knight", .name = {}}})
	);
	CHECK(row.text("slot_type") == "two-handed");

	const Value& field = row.fields.at("field");
	CHECK(field.name == "Field");
	CHECK(
		std::get<Fields>(field.data)
		== Fields{{"kind", {.data = "Fire", .name = "Fire"}}, {"init_damage", {.data = int64_t{20}, .name = {}}}}
	);
	CHECK(row.fields.size() == 11);
	CHECK_FALSE(row.fields.contains("id"));
	CHECK_FALSE(row.fields.contains("flags"));

	CHECK_FALSE(row.integer("armor").has_value());
	CHECK_FALSE(row.integer("name").has_value());
	CHECK(row.text("armor").empty());
	CHECK(row.text("weight").empty());
	CHECK_FALSE(row.isTrue("armor"));
}

TEST_CASE("reads_the_rarer_forms_of_the_format", "[ron_item_catalog]") {
	CHECK(RowWith(R"(description: "a\tb\\\n\x41\u{e3}")").text("description") == "a\tb\\\nA\xC3\xA3");
	CHECK(RowWith("description: \"n\xC3\xA3o\"").text("description") == "n\xC3\xA3o");
	CHECK(RowWith("description: r#\"a \"b\" \\n\"#").text("description") == "a \"b\" \\n");
	CHECK(RowWith("weight: 1_000").integer("weight") == 1000);
	CHECK(RowWith("weight: 0x1F").integer("weight") == 31);
	CHECK(RowWith("weight: +4").integer("weight") == 4);
	CHECK(RowWith("vocations: []").fields.at("vocations").data == decltype(Value::data)(std::vector<Value>{}));

	const Catalog unnamed = Parsed("#![enable(implicit_some)]\r\n(items: [(id: 3, name: \"x\")])\r\n");
	CHECK(unnamed.at(3).text("name") == "x");
}

TEST_CASE("reads_integers_with_a_type", "[ron_item_catalog]") {
	CHECK(RowWith("weight: 1070u32").integer("weight") == 1070);
	CHECK(RowWith("weight: 1_070_u32").integer("weight") == 1070);
	CHECK(RowWith("weight: 0x1Fu8").integer("weight") == 31);
	CHECK(RowWith("attack: -128i8").integer("attack") == -128);
	CHECK(Parsed(R"(ItemCatalog(items: [Item(id: 7u16, name: "x")]))").contains(7));

	for (const std::string number : {"256u8", "-129i8", "-5u32", "4294967296u32", "0xu32", "5u32x", "5u_32", "5.0u32", "5 u32", "5u33"}) {
		INFO(number);
		CHECK_THAT(CatalogError("ItemCatalog(items: [\nItem(id: 1, name: \"x\", weight: " + number + ")])"), ContainsSubstring("line 2: "));
	}
}

TEST_CASE("reads_raw_names", "[ron_item_catalog]") {
	const ItemRow row = Parsed(R"(r#ItemCatalog(r#items: [r#Item(r#id: 1, name: "x", r#type: r#Ring, flags: [r#Moveable])]))").at(1);
	CHECK(row.fields.at("type") == Value{.data = "Ring", .name = "Ring"});
	CHECK(row.has("Moveable"));
	CHECK(std::get<Fields>(RowWith("field: r#Field(r#kind: Fire)").fields.at("field").data).contains("kind"));
	CHECK(RowWith("r#two-handed: 1").integer("two-handed") == 1);

	CHECK_THAT(
		CatalogError("ItemCatalog(items: [Item(id: 1, name: \"x\", type: Ring, r#type: Ring)])"),
		ContainsSubstring("type is there twice")
	);
	CHECK_THAT(CatalogError("ItemCatalog(items: [Item(id: 1, name: \"x\", r# type: Ring)])"), ContainsSubstring("line 1: "));
}

TEST_CASE("error_shows_the_whole_character", "[ron_item_catalog]") {
	CHECK(
		CatalogError("ItemCatalog(items: [\nItem(id: 1, name: \xE2\x80\x9Cx\xE2\x80\x9D)])")
		== "line 2: expected a value, found '\xE2\x80\x9C'"
	);
	CHECK_THAT(CatalogError("ItemCatalog(items: [Item(id: 1, \xC3\xA9: 1)])"), ContainsSubstring("found '\xC3\xA9'"));
	CHECK_THAT(CatalogError("ItemCatalog(items: []) \xF0\x9F\x98\x80"), ContainsSubstring("found '\xF0\x9F\x98\x80'"));
	CHECK_THAT(CatalogError(std::string("ItemCatalog(items: []) \0", 24)), ContainsSubstring("found byte 0x00"));
	CHECK_THAT(
		ChangeError("ItemChanges(\nchanged: \xE2\x80\x9C"),
		ContainsSubstring("line 2: ") && ContainsSubstring("found '\xE2\x80\x9C'")
	);
}

TEST_CASE("refuses_text_that_is_not_utf8", "[ron_item_catalog]") {
	const auto errorFor = [](const std::string& name) {
		INFO(name);
		return CatalogError("ItemCatalog(items: [\nItem(id: 1, name: \"" + name + "\")])");
	};
	for (const std::string bytes :
		 {"\xE3", "\xC3(", "\x80", "\xC0\xAF", "\xE0\x80\xAF", "\xED\xA0\x80", "\xF4\x90\x80\x80", "\xFF", "\xE2\x80"}) {
		CHECK_THAT(errorFor("n" + bytes), ContainsSubstring("line 2: ") && ContainsSubstring("is not valid UTF-8"));
	}
	CHECK_THAT(errorFor("n\xE3o"), ContainsSubstring("byte 0xE3"));
	CHECK_THAT(CatalogError("ItemCatalog(items: []) // n\xE3o"), ContainsSubstring("byte 0xE3"));

	for (const std::string escape :
		 {R"(\xE3)", R"(\xE3o)", R"(\xC3\x41)", R"(\xC3\u{e3})", R"(\xE3\xA3)", R"(\xED\xA0\x80)", R"(\x80\x80\x80\x80)"}) {
		CHECK_THAT(errorFor(escape), ContainsSubstring("line 2: ") && ContainsSubstring("UTF-8"));
	}
	CHECK(
		RowWith(R"(description: "\xC3\xA3o\xF0\x9F\x98\x80\x41")").text("description")
		== "\xC3\xA3o\xF0\x9F\x98\x80"
		   "A"
	);
}

TEST_CASE("names_a_byte_order_mark", "[ron_item_catalog]") {
	CHECK_THAT(CatalogError("\xEF\xBB\xBFItemCatalog(items: [])"), ContainsSubstring("line 1: ") && ContainsSubstring("byte order mark"));
}

TEST_CASE("unknown_field_is_kept", "[ron_item_catalog]") {
	CHECK(RowWith("sparkle: 3").integer("sparkle") == 3);
	CHECK(RowWith("scale: 1.5").text("scale") == "1.5");
	CHECK(std::get<std::vector<Value>>(RowWith("color: Rgb(1, 2, 3)").fields.at("color").data).size() == 3);
	CHECK(std::get<Fields>(RowWith(R"(resist: {"fire": 5, Ice: 6})").fields.at("resist").data).size() == 2);

	Catalog catalog = Parsed(R"(ItemCatalog(items: [Item(id: 1, name: "x")]))");
	REQUIRE(ApplyChanges(catalog, Changes("Change(id: 1, sparkle: 3, unset: [glitter])")).has_value());
	CHECK(catalog.at(1).integer("sparkle") == 3);
}

TEST_CASE("unknown_flag_names_item_and_flag", "[ron_item_catalog]") {
	CHECK_THAT(
		CatalogError("ItemCatalog(items: [\nItem(id: 7, name: \"x\", flags: [Stackable, Movable])])"),
		ContainsSubstring("line 2: ") && ContainsSubstring("item id 7") && ContainsSubstring("Movable")
	);
	for (const std::string field : {"add_flags", "remove_flags"}) {
		CHECK_THAT(
			ChangeError(Changes("Change(id: 2, " + field + ": [Movable])")),
			ContainsSubstring("item id 2") && ContainsSubstring(field) && ContainsSubstring("Movable")
		);
	}
	CHECK_THAT(ChangeError(Changes("", R"(Item(id: 3, name: "new", flags: [Movable]))")), ContainsSubstring("item id 3"));
}

TEST_CASE("every_flag_of_the_server_is_known", "[ron_item_catalog]") {
	const ItemRow row = RowWith(
		"flags: [AlwaysOnTop, Animation, BlockPathFind, BlockProjectile, BlockSolid, Hangable, HasHeight, Light, Horizontal, "
		"Moveable, Pickupable, Readable, Rotatable, Stackable, Useable, Vertical]"
	);
	CHECK(row.flags.size() == 16);
}

TEST_CASE("overlay_changes_only_named_fields", "[ron_item_catalog]") {
	Catalog catalog = Parsed(R"(ItemCatalog(items: [
		Item(id: 3280, name: "fire sword", flags: [Moveable, Pickupable], attack: 20, weight: 2300, vocations: ["knight"]),
		Item(id: 3281, name: "giant sword", attack: 46),
	]))");
	const ItemRow other = catalog.at(3281);

	const auto applied = ApplyChanges(
		catalog,
		Changes("Change(id: 3280, attack: 24, add_flags: [Stackable], remove_flags: [Moveable], unset: [vocations])")
	);
	REQUIRE(applied.has_value());

	const Catalog expected = Parsed(R"(ItemCatalog(items: [
		Item(id: 3280, name: "fire sword", flags: [Stackable, Pickupable], attack: 24, weight: 2300),
		Item(id: 3281, name: "giant sword", attack: 46),
	]))");
	CHECK(catalog == expected);
	CHECK(catalog.at(3281) == other);
}

TEST_CASE("overlay_sets_after_it_takes_away", "[ron_item_catalog]") {
	Catalog catalog = Parsed(R"(ItemCatalog(items: [Item(id: 1, name: "x", flags: [Moveable], attack: 20, armor: 3)]))");
	REQUIRE(ApplyChanges(
		catalog,
		Changes("Change(id: 1, attack: 24, armor: None, unset: [attack], add_flags: [Moveable], remove_flags: [Moveable])")
	));
	CHECK(catalog.at(1).integer("attack") == 24);
	CHECK(catalog.at(1).integer("armor") == 3);
	CHECK(catalog.at(1).has("Moveable"));
}

TEST_CASE("overlay_adds_row", "[ron_item_catalog]") {
	Catalog catalog = Parsed(R"(ItemCatalog(items: [Item(id: 1, name: "x")]))");
	REQUIRE(ApplyChanges(catalog, Changes("", R"(Item(id: 50000, name: "vote token", disguise: 3031))")).has_value());
	REQUIRE(catalog.size() == 2);
	CHECK(catalog.at(50000).id == 50000);
	CHECK(catalog.at(50000).text("name") == "vote token");
	CHECK(catalog.at(50000).integer("disguise") == 3031);
}

TEST_CASE("change_to_unknown_id", "[ron_item_catalog]") {
	CHECK_THAT(ChangeError(Changes("Change(id: 1, attack: 1), Change(id: 4711, attack: 1)")), ContainsSubstring("4711"));
	CHECK_THAT(ChangeError(Changes("Change(id: 4711, attack: 1)", R"(Item(id: 4711, name: "new"))")), ContainsSubstring("4711"));
}

TEST_CASE("id_changed_twice", "[ron_item_catalog]") {
	CHECK_THAT(ChangeError(Changes("Change(id: 2, attack: 1), Change(id: 2, armor: 1)")), ContainsSubstring("id 2"));
}

TEST_CASE("added_id_taken", "[ron_item_catalog]") {
	CHECK_THAT(ChangeError(Changes("Change(id: 1, attack: 1)", R"(Item(id: 2, name: "new"))")), ContainsSubstring("id 2"));
	CHECK_THAT(ChangeError(Changes("", R"(Item(id: 4711, name: "a"), Item(id: 4711, name: "b"))")), ContainsSubstring("id 4711"));
}

TEST_CASE("duplicate_id", "[ron_item_catalog]") {
	const std::string error = CatalogError("ItemCatalog(items: [\nItem(id: 4711, name: \"a\"),\nItem(id: 4711, name: \"b\"),\n])");
	CHECK_THAT(error, ContainsSubstring("id 4711"));
	CHECK_THAT(error, ContainsSubstring("line 3"));
}

TEST_CASE("syntax_error_names_line", "[ron_item_catalog]") {
	const std::string error = CatalogError(R"(ItemCatalog(
    items: [
        Item(id: 1, name: "one"),
        Item(id: 2, name: "two",
            weight: 5,
        ),
        Item(id: 3, name: "three",
        Item(id: 4, name: "four"),
    ],
))");
	CHECK_THAT(error, ContainsSubstring("line 7") || ContainsSubstring("line 8"));

	Catalog catalog = Parsed(R"(ItemCatalog(items: [Item(id: 1, name: "one")]))");
	const auto applied = ApplyChanges(catalog, "ItemChanges(\n    changed: [\n        Change(id: 1, attack: ),\n    ],\n    added: [],\n)");
	REQUIRE_FALSE(applied.has_value());
	CHECK_THAT(applied.error(), ContainsSubstring("line 3"));
}

TEST_CASE("refuses_what_the_server_refuses", "[ron_item_catalog]") {
	for (const std::string text : {
			 "",
			 "ItemCatalog",
			 "ItemCatalog()",
			 "ItemCatalog(items: [",
			 "ItemCatalog(items: []) more",
			 "ItemCatalog(items: [], items: [])",
			 "ItemChanges(changed: [], added: [])",
			 "ItemCatalog(items: [Change(id: 1, name: \"x\")])",
			 "ItemCatalog(items: [Item(name: \"x\")])",
			 "ItemCatalog(items: [Item(id: 1)])",
			 "ItemCatalog(items: [Item(id: 65536, name: \"x\")])",
			 "ItemCatalog(items: [Item(id: -1, name: \"x\")])",
			 "ItemCatalog(items: [Item(id: \"1\", name: \"x\")])",
			 "ItemCatalog(items: [Item(id: 1 name: \"x\")])",
			 "ItemCatalog(items: [Item(id: 1, name: \"x\") Item(id: 2, name: \"y\")])",
			 "ItemCatalog(items: [Item(id: 1, name: \"x\", weight: 1, weight: 2)])",
			 "ItemCatalog(items: [Item(id: 1, name: \"x\", weight: 12abc)])",
			 "ItemCatalog(items: [Item(id: 1, name: \"x\", flags: [\"Moveable\"])])",
			 "ItemCatalog(items: [Item(id: 1, name: \"x\", flags: Moveable)])",
			 "ItemCatalog(items: [Item(id: 1, name: \"x)])",
			 "ItemCatalog(items: [Item(id: 1, name: \"\\q\")])",
			 "ItemCatalog(items: [Item(id: 1, name: \"\\u{d800}\")])",
			 "ItemCatalog(items: [Item(id: 1, name: \"\\",
			 "ItemCatalog(items: []) /* open",
		 }) {
		INFO(text);
		CHECK_THAT(CatalogError(text), ContainsSubstring("line 1: "));
	}
	for (const std::string text : {
			 "ItemChanges(changed: [])",
			 "ItemChanges(added: [])",
			 "ItemChanges(changed: [], adedd: [])",
			 "ItemChanges(changed: [Change(attack: 1)], added: [])",
			 "ItemChanges(changed: [Change(id: 1, flags: [Moveable])], added: [])",
			 "ItemChanges(changed: [Change(id: 1, unset: [name])], added: [])",
		 }) {
		INFO(text);
		CHECK_THAT(ChangeError(text), ContainsSubstring("line 1: "));
	}
	CHECK_THAT(CatalogError("ItemCatalog(items: [Item(id: 1, name: \"x\", a: " + std::string(100'000, '[')), ContainsSubstring("line 1: "));
}

TEST_CASE("matches_server_tool", "[real]") {
	const char* data = std::getenv("RME_TFS_DATA");
	const char* merged = std::getenv("RME_TFS_MERGED");
	if (!data || !merged) {
		SKIP("RME_TFS_DATA and RME_TFS_MERGED are not set");
	}
	const std::filesystem::path dataDir = data;
	const Catalog base = Parsed(ReadFile(dataDir / "items" / "items.ron"));

	const std::vector<std::pair<std::string, std::vector<std::string>>> chains{
		{"772", {}},
		{"740", {"740"}},
		{"800", {"800"}},
		{"860", {"800", "860"}},
	};
	for (const auto& [version, overlays] : chains) {
		Catalog catalog = base;
		for (const std::string& overlay : overlays) {
			const auto applied = ApplyChanges(catalog, ReadFile(dataDir / "versions" / overlay / "item_changes.ron"));
			INFO(overlay << ": " << (applied ? std::string() : applied.error()));
			REQUIRE(applied.has_value());
		}
		const Catalog expected = Parsed("ItemCatalog(items: [" + ReadFile(std::filesystem::path(merged) / (version + ".ron")) + "])");
		INFO(version << ": " << catalog.size() << " rows, server " << expected.size());
		REQUIRE_FALSE(expected.empty());
		CHECK(catalog.size() == expected.size());
		for (const auto& [id, row] : expected) {
			const auto found = catalog.find(id);
			if (found == catalog.end() || found->second != row) {
				FAIL_CHECK("item " << id << " differs");
			}
		}
	}
}
