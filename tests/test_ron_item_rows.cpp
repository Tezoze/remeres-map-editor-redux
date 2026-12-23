#include "item_definitions/formats/ron/ron_item_rows.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <vector>

using namespace rme::ron;

namespace {
	constexpr uint16_t kId = 1099;

	/// Item 1099 with these fields.
	ItemRow Row(std::string_view fields) {
		const std::string name = fields.contains("name:") ? "" : "name: \"thing\", ";
		const auto catalog = ParseCatalog(std::format("ItemCatalog(items: [Item(id: {}, {}{})])", kId, name, fields));
		INFO((catalog ? std::string() : catalog.error()));
		REQUIRE(catalog.has_value());
		return catalog->at(kId);
	}

	ResolvedItemDefinitionRow Defined(std::string_view fields, const DatItemFragment& drawn = {}) {
		const ItemRow row = Row(fields);
		const auto problem = FindUnusableField(row);
		INFO(problem.value_or(""));
		REQUIRE_FALSE(problem);
		return ToDefinitionRow(row, drawn);
	}

	uint64_t Mask(std::initializer_list<ItemFlag> flags) {
		uint64_t mask = 0;
		for (const ItemFlag flag : flags) {
			mask |= flagMask(flag);
		}
		return mask;
	}

	// Every item is replaceable unless its row says no.
	constexpr uint64_t kPlain = flagMask(ItemFlag::Replaceable);
} // namespace

TEST_CASE("plain_item") {
	const auto row = Defined("");
	CHECK(row.server_id == kId);
	CHECK(row.client_id == kId);
	CHECK(row.name == "thing");
	CHECK(row.group == ITEM_GROUP_NONE);
	CHECK(row.type == ITEM_TYPE_NONE);
	CHECK(row.flags == kPlain);
	CHECK(row.max_text_len == 0);
	CHECK_FALSE(row.decay_info.configured);
}

TEST_CASE("texts") {
	const auto row = Defined(R"_(name: "gold coin", description: "It shines.", editor_suffix: " (quest)")_");
	CHECK(row.name == "gold coin");
	CHECK(row.description == "It shines.");
	CHECK(row.editor_suffix == " (quest)");
}

TEST_CASE("group_and_type") {
	struct Case {
		std::string_view fields;
		ItemGroup_t group;
		ItemTypes_t type;
	};
	const auto [fields, group, type] = GENERATE(
		Case{"group: Ground", ITEM_GROUP_GROUND, ITEM_TYPE_NONE},
		Case{"group: Splash", ITEM_GROUP_SPLASH, ITEM_TYPE_NONE},
		Case{"group: Fluid", ITEM_GROUP_FLUID, ITEM_TYPE_NONE},
		Case{"group: Ground, type: Teleport", ITEM_GROUP_GROUND, ITEM_TYPE_TELEPORT},
		Case{"group: Ground, type: Trashholder", ITEM_GROUP_GROUND, ITEM_TYPE_TRASHHOLDER},
		Case{"group: Container", ITEM_GROUP_CONTAINER, ITEM_TYPE_CONTAINER},
		Case{"group: Container, type: Backpack", ITEM_GROUP_CONTAINER, ITEM_TYPE_CONTAINER},
		Case{"group: Container, type: Depot", ITEM_GROUP_CONTAINER, ITEM_TYPE_DEPOT},
		Case{"type: Container", ITEM_GROUP_CONTAINER, ITEM_TYPE_CONTAINER},
		Case{"type: Depot", ITEM_GROUP_NONE, ITEM_TYPE_DEPOT},
		Case{"type: Mailbox", ITEM_GROUP_NONE, ITEM_TYPE_MAILBOX},
		Case{"type: Trashholder", ITEM_GROUP_NONE, ITEM_TYPE_TRASHHOLDER},
		Case{"type: Bed", ITEM_GROUP_NONE, ITEM_TYPE_BED},
		Case{"type: Door", ITEM_GROUP_DOOR, ITEM_TYPE_DOOR},
		Case{"type: Teleport", ITEM_GROUP_TELEPORT, ITEM_TYPE_TELEPORT},
		Case{"type: Key", ITEM_GROUP_KEY, ITEM_TYPE_KEY},
		Case{"type: Magicfield", ITEM_GROUP_MAGICFIELD, ITEM_TYPE_MAGICFIELD},
		Case{"field: Field(kind: Fire, init_damage: 20)", ITEM_GROUP_MAGICFIELD, ITEM_TYPE_MAGICFIELD},
		Case{"type: Rune", ITEM_GROUP_RUNE, ITEM_TYPE_NONE},
		Case{"type: Sword", ITEM_GROUP_NONE, ITEM_TYPE_NONE}
	);
	INFO(fields);
	const auto row = Defined(fields);
	CHECK(row.group == group);
	CHECK(row.type == type);
	CHECK(row.flags == kPlain);
}

TEST_CASE("flags") {
	struct Case {
		std::string_view fields;
		uint64_t flags;
	};
	const auto [fields, flags] = GENERATE(
		Case{"flags: [AlwaysOnTop]", kPlain | Mask({ItemFlag::AlwaysOnBottom})},
		Case{"flags: [BlockPathFind]", kPlain | Mask({ItemFlag::BlockPathfinder})},
		Case{"block_path_find: true", kPlain | Mask({ItemFlag::BlockPathfinder})},
		Case{"flags: [BlockProjectile]", kPlain | Mask({ItemFlag::BlockMissiles})},
		Case{"block_projectile: true", kPlain | Mask({ItemFlag::BlockMissiles})},
		Case{"flags: [BlockSolid]", kPlain | Mask({ItemFlag::Unpassable})},
		Case{"flags: [Hangable]", kPlain | Mask({ItemFlag::IsHangable})},
		Case{"flags: [HasHeight]", kPlain | Mask({ItemFlag::HasElevation})},
		Case{"flags: [Horizontal]", kPlain | Mask({ItemFlag::HookSouth})},
		Case{"flags: [Vertical]", kPlain | Mask({ItemFlag::HookEast})},
		Case{"flags: [Moveable, Pickupable]", kPlain | Mask({ItemFlag::Moveable, ItemFlag::Pickupable})},
		Case{"flags: [Rotatable]", kPlain | Mask({ItemFlag::Rotatable})},
		Case{"flags: [Stackable]", kPlain | Mask({ItemFlag::Stackable})},
		Case{"flags: [Light, Animation]", kPlain},
		Case{"replaceable: true", kPlain},
		Case{"replaceable: false", 0},
		Case{"allow_dist_read: true", kPlain | Mask({ItemFlag::AllowDistRead})},
		Case{"allow_dist_read: false", kPlain},
		Case{"flags: [Readable]", kPlain | Mask({ItemFlag::CanReadText})},
		Case{"readable: true", kPlain | Mask({ItemFlag::CanReadText})},
		Case{"readable: false, flags: [Readable]", kPlain},
		Case{"writeable: true", kPlain | Mask({ItemFlag::CanReadText, ItemFlag::CanWriteText})},
		Case{"write_once: true", kPlain | Mask({ItemFlag::CanReadText, ItemFlag::CanWriteText})},
		Case{"flags: [Useable]", kPlain | Mask({ItemFlag::ForceUse})},
		Case{"force_use: true", kPlain | Mask({ItemFlag::ForceUse})},
		Case{"floor_change: Down", kPlain | Mask({ItemFlag::FloorChange, ItemFlag::FloorChangeDown})},
		Case{"floor_change: North", kPlain | Mask({ItemFlag::FloorChange, ItemFlag::FloorChangeNorth})},
		Case{"floor_change: South", kPlain | Mask({ItemFlag::FloorChange, ItemFlag::FloorChangeSouth})},
		Case{"floor_change: East", kPlain | Mask({ItemFlag::FloorChange, ItemFlag::FloorChangeEast})},
		Case{"floor_change: West", kPlain | Mask({ItemFlag::FloorChange, ItemFlag::FloorChangeWest})},
		Case{"floor_change: SouthAlt", kPlain | Mask({ItemFlag::FloorChange, ItemFlag::FloorChangeSouth})},
		Case{"floor_change: EastAlt", kPlain | Mask({ItemFlag::FloorChange, ItemFlag::FloorChangeEast})},
		Case{"charges: 5", kPlain | Mask({ItemFlag::ExtraChargeable})}
	);
	INFO(fields);
	CHECK(Defined(fields).flags == flags);
}

TEST_CASE("numbers") {
	const auto row = Defined(
		"speed: 150, container_size: 20, weight: 1070, attack: -5, defense: 7, armor: 3, rotate_to: 2025, "
		"always_on_top_order: 2, max_text_len: 80, charges: 250"
	);
	CHECK(row.way_speed == 150);
	CHECK(row.volume == 20);
	CHECK(row.weight == Catch::Approx(10.7f));
	CHECK(row.attack == -5);
	CHECK(row.defense == 7);
	CHECK(row.armor == 3);
	CHECK(row.rotate_to == 2025);
	CHECK(row.always_on_top_order == 2);
	CHECK(row.max_text_len == 80);
	CHECK(row.charges == 250);
}

TEST_CASE("readable_item_without_a_length_takes_long_texts") {
	CHECK(Defined("flags: [Readable]").max_text_len == 65534);
	CHECK(Defined("writeable: true").max_text_len == 65534);
	CHECK(Defined("write_once: true, max_text_len: 200").max_text_len == 200);
}

TEST_CASE("decay") {
	const auto changes = Defined("decay_to: 2140, duration: 30").decay_info;
	CHECK(changes.configured);
	CHECK(changes.target_known);
	CHECK(changes.target_id == 2140);
	CHECK(changes.duration_known);
	CHECK(changes.duration_seconds == 30);

	const auto vanishes = Defined("decay_to: 0").decay_info;
	CHECK(vanishes.configured);
	CHECK(vanishes.target_known);
	CHECK(vanishes.target_id == 0);

	CHECK_FALSE(Defined("duration: 30").decay_info.configured);
	CHECK_FALSE(Defined("decay_to: -1").decay_info.configured);
}

TEST_CASE("disguised_row_uses_target_picture") {
	DatItemFragment drawn;
	drawn.client_id = 4515;
	drawn.group = ITEM_GROUP_GROUND;
	drawn.type = ITEM_TYPE_CONTAINER;
	drawn.passive_metadata_json = "{}";

	CHECK(DrawnClientId(Row("disguise: 4515")) == 4515);
	CHECK(DrawnClientId(Row("")) == kId);

	const auto row = Defined("group: Splash, disguise: 4515", drawn);
	CHECK(row.client_id == 4515);
	CHECK(row.server_id == kId);
	CHECK(row.group == ITEM_GROUP_SPLASH);
	CHECK(row.type == ITEM_TYPE_NONE);
	CHECK(row.passive_metadata_json == "{}");
}

TEST_CASE("client_flags_do_not_leak") {
	constexpr uint64_t taken = flagMask(ItemFlag::FullTile) | flagMask(ItemFlag::LensHelp) | flagMask(ItemFlag::Corpse)
		| flagMask(ItemFlag::MultiUse) | flagMask(ItemFlag::FloorChange) | flagMask(ItemFlag::Translucent) | flagMask(ItemFlag::DontHide)
		| flagMask(ItemFlag::TopEffect) | flagMask(ItemFlag::NoMoveAnimation);
	DatItemFragment drawn;
	drawn.flags = ~uint64_t{0};
	drawn.group = ITEM_GROUP_CONTAINER;
	drawn.type = ITEM_TYPE_CONTAINER;
	drawn.way_speed = 500;
	drawn.always_on_top_order = 3;

	const auto row = Defined("replaceable: false", drawn);
	CHECK(row.flags == taken);
	CHECK(row.group == ITEM_GROUP_NONE);
	CHECK(row.type == ITEM_TYPE_NONE);
	CHECK(row.way_speed != 500);
	CHECK(row.always_on_top_order == 0);
}

TEST_CASE("unusable_value_names_item_and_field") {
	const auto [field, value] = GENERATE(
		table<std::string_view, std::string_view>({
			{"attack", "99999999999999999999"},
			{"attack", "2147483648"},
			{"attack", "\"20\""},
			{"weight", "-1"},
			{"weight", "1.5"},
			{"disguise", "65536"},
			{"speed", "[1]"},
			{"container_size", "true"},
			{"defense", "Many"},
			{"armor", "-2147483649"},
			{"rotate_to", "70000"},
			{"always_on_top_order", "256"},
			{"max_text_len", "-1"},
			{"charges", "4294967296"},
			{"decay_to", "\"none\""},
			{"duration", "-1"},
			{"readable", "1"},
			{"writeable", "\"yes\""},
			{"write_once", "Yes"},
			{"force_use", "0"},
			{"replaceable", "2"},
			{"allow_dist_read", "3"},
			{"block_path_find", "4"},
			{"block_projectile", "5"},
			{"name", "12"},
			{"description", "Bright"},
			{"editor_suffix", "false"},
			{"group", "Grond"},
			{"group", "\"Ground\""},
			{"type", "Dor"},
			{"type", "7"},
			{"floor_change", "Up"},
			{"field", "Fire"},
		})
	);
	INFO(field << ": " << value);
	const auto problem = FindUnusableField(Row(std::format("{}: {}", field, value)));
	REQUIRE(problem);
	CHECK_THAT(*problem, Catch::Matchers::StartsWith(std::format("Item id 1099: {} must be ", field)));
}

TEST_CASE("fields_the_editor_does_not_use_may_hold_anything") {
	CHECK_FALSE(FindUnusableField(Row("sparkle: 99999999999999999999, range: \"far\", vocations: [\"knight\"], flags: [Sparkling]")));
}
