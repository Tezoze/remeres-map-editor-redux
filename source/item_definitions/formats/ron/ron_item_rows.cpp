#include "item_definitions/formats/ron/ron_item_rows.h"

#include <algorithm>
#include <array>
#include <format>
#include <limits>
#include <span>
#include <string_view>
#include <variant>

namespace rme::ron {
	namespace {
		struct IntegerField {
			std::string_view name;
			int64_t least;
			int64_t most;
		};

		template <typename T>
		constexpr IntegerField integerField(std::string_view name) {
			return {.name = name, .least = std::numeric_limits<T>::min(), .most = std::numeric_limits<T>::max()};
		}

		// The types of the server's items_ron.rs.
		constexpr std::array INTEGER_FIELDS{
			integerField<uint16_t>("disguise"),
			integerField<uint16_t>("speed"),
			integerField<uint16_t>("container_size"),
			integerField<uint32_t>("weight"),
			integerField<int32_t>("attack"),
			integerField<int32_t>("defense"),
			integerField<int32_t>("armor"),
			integerField<uint16_t>("rotate_to"),
			integerField<uint8_t>("always_on_top_order"),
			integerField<uint16_t>("max_text_len"),
			integerField<uint32_t>("charges"),
			integerField<int32_t>("decay_to"),
			integerField<uint32_t>("duration"),
		};

		constexpr std::array<std::string_view, 8> BOOLEAN_FIELDS{
			"allow_dist_read",
			"block_path_find",
			"block_projectile",
			"force_use",
			"readable",
			"replaceable",
			"write_once",
			"writeable",
		};

		constexpr std::array<std::string_view, 3> TEXT_FIELDS{"name", "description", "editor_suffix"};

		struct GroupName {
			std::string_view name;
			ItemGroup_t group;
		};

		constexpr std::array GROUPS{
			GroupName{"Container", ITEM_GROUP_CONTAINER},
			GroupName{"Fluid", ITEM_GROUP_FLUID},
			GroupName{"Ground", ITEM_GROUP_GROUND},
			GroupName{"Splash", ITEM_GROUP_SPLASH},
		};

		struct TypeName {
			std::string_view name;
			ItemTypes_t type;
			ItemGroup_t group;
		};

		constexpr std::array TYPES{
			TypeName{"Bed", ITEM_TYPE_BED, ITEM_GROUP_NONE},
			TypeName{"Container", ITEM_TYPE_CONTAINER, ITEM_GROUP_CONTAINER},
			TypeName{"Depot", ITEM_TYPE_DEPOT, ITEM_GROUP_NONE},
			TypeName{"Door", ITEM_TYPE_DOOR, ITEM_GROUP_DOOR},
			TypeName{"Key", ITEM_TYPE_KEY, ITEM_GROUP_KEY},
			TypeName{"Magicfield", ITEM_TYPE_MAGICFIELD, ITEM_GROUP_MAGICFIELD},
			TypeName{"Mailbox", ITEM_TYPE_MAILBOX, ITEM_GROUP_NONE},
			TypeName{"Rune", ITEM_TYPE_NONE, ITEM_GROUP_RUNE},
			TypeName{"Teleport", ITEM_TYPE_TELEPORT, ITEM_GROUP_TELEPORT},
			TypeName{"Trashholder", ITEM_TYPE_TRASHHOLDER, ITEM_GROUP_NONE},
		};

		// Types the server knows and the editor does not care about. Any other name may be a misspelled one from above.
		constexpr std::array<std::string_view, 30> OTHER_TYPES{
			"Ammunition", "Arrow",         "Axe",          "Backpack", "Blood",  "Body",       "Bolt",     "Burstarrow",
			"Club",       "Distance",      "Energy",       "Feet",     "Fire",   "Head",       "Legs",     "Necklace",
			"Poison",     "Poisonarrow",   "Powerbolt",    "Ring",     "Shield", "Smallstone", "Snowball", "Spear",
			"Sword",      "Throwingknife", "Throwingstar", "Undead",   "Venom",  "Wand",
		};

		struct FloorChangeName {
			std::string_view name;
			ItemFlag flag;
		};

		constexpr std::array FLOOR_CHANGES{
			FloorChangeName{"Down", ItemFlag::FloorChangeDown},
			FloorChangeName{"East", ItemFlag::FloorChangeEast},
			FloorChangeName{"EastAlt", ItemFlag::FloorChangeEast},
			FloorChangeName{"North", ItemFlag::FloorChangeNorth},
			FloorChangeName{"South", ItemFlag::FloorChangeSouth},
			FloorChangeName{"SouthAlt", ItemFlag::FloorChangeSouth},
			FloorChangeName{"West", ItemFlag::FloorChangeWest},
		};

		struct FlagName {
			std::string_view name;
			ItemFlag flag;
		};

		constexpr std::array FLAGS{
			FlagName{"AlwaysOnTop", ItemFlag::AlwaysOnBottom},
			FlagName{"BlockPathFind", ItemFlag::BlockPathfinder},
			FlagName{"BlockProjectile", ItemFlag::BlockMissiles},
			FlagName{"BlockSolid", ItemFlag::Unpassable},
			FlagName{"Hangable", ItemFlag::IsHangable},
			FlagName{"HasHeight", ItemFlag::HasElevation},
			FlagName{"Horizontal", ItemFlag::HookSouth},
			FlagName{"Moveable", ItemFlag::Moveable},
			FlagName{"Pickupable", ItemFlag::Pickupable},
			FlagName{"Rotatable", ItemFlag::Rotatable},
			FlagName{"Stackable", ItemFlag::Stackable},
			FlagName{"Vertical", ItemFlag::HookEast},
		};

		// What items.ron does not say about the picture of an item.
		constexpr uint64_t CLIENT_FLAGS = flagMask(ItemFlag::FullTile) | flagMask(ItemFlag::LensHelp) | flagMask(ItemFlag::Corpse)
			| flagMask(ItemFlag::MultiUse) | flagMask(ItemFlag::FloorChange) | flagMask(ItemFlag::Translucent)
			| flagMask(ItemFlag::DontHide) | flagMask(ItemFlag::TopEffect) | flagMask(ItemFlag::NoMoveAnimation);

		// How much text a readable item takes when items.ron does not say.
		constexpr uint16_t LONGEST_TEXT = 65534;

		template <typename Entry, size_t Count>
		constexpr const Entry* findByName(const std::array<Entry, Count>& entries, std::string_view name) {
			const auto found = std::ranges::find(entries, name, &Entry::name);
			return found == entries.end() ? nullptr : &*found;
		}

		template <typename T>
		const T* valueOf(const Value& value) {
			return std::get_if<T>(&value.data);
		}

		/// What a value of this field must be, or nothing when it is, or when the editor does not use the field.
		std::optional<std::string> requirement(std::string_view field, const Value& value) {
			if (const IntegerField* integer = findByName(INTEGER_FIELDS, field)) {
				const int64_t* number = valueOf<int64_t>(value);
				if (!number || *number < integer->least || *number > integer->most) {
					return std::format("a whole number from {} to {}", integer->least, integer->most);
				}
			} else if (std::ranges::contains(BOOLEAN_FIELDS, field)) {
				if (!valueOf<bool>(value)) {
					return "true or false";
				}
			} else if (std::ranges::contains(TEXT_FIELDS, field)) {
				if (!valueOf<std::string>(value) || !value.name.empty()) {
					return "a text in quotes";
				}
			} else if (field == "group") {
				if (!valueOf<std::string>(value) || !findByName(GROUPS, value.name)) {
					return "Container, Fluid, Ground or Splash";
				}
			} else if (field == "floor_change") {
				if (!valueOf<std::string>(value) || !findByName(FLOOR_CHANGES, value.name)) {
					return "Down, East, EastAlt, North, South, SouthAlt or West";
				}
			} else if (field == "type") {
				if (!valueOf<std::string>(value) || (!findByName(TYPES, value.name) && !std::ranges::contains(OTHER_TYPES, value.name))) {
					return "an item type the editor knows, such as Door or Depot";
				}
			} else if (field == "field") {
				if (!valueOf<Fields>(value)) {
					return "Field(kind: ...)";
				}
			}
			return std::nullopt;
		}

		template <typename T>
		T integerOr(const ItemRow& row, std::string_view field, T absent) {
			const auto number = row.integer(field);
			return number ? static_cast<T>(*number) : absent;
		}

		/// As on the server, `readable: false` wins over the flag Readable.
		bool fieldOrFlag(const ItemRow& row, std::string_view field, std::string_view flag) {
			return row.fields.contains(field) ? row.isTrue(field) : row.has(flag);
		}

		void setKind(const ItemRow& row, ResolvedItemDefinitionRow& result) {
			if (const TypeName* type = findByName(TYPES, row.text("type"))) {
				result.type = type->type;
				result.group = type->group;
			}
			if (row.fields.contains("field")) {
				result.type = ITEM_TYPE_MAGICFIELD;
				result.group = ITEM_GROUP_MAGICFIELD;
			}
			if (const GroupName* group = findByName(GROUPS, row.text("group"))) {
				result.group = group->group;
				// items.ron says only by the group that an item is a container, but the editor asks the type.
				if (group->group == ITEM_GROUP_CONTAINER && result.type != ITEM_TYPE_DEPOT) {
					result.type = ITEM_TYPE_CONTAINER;
				}
			}
		}

		uint64_t flagsOf(const ItemRow& row) {
			uint64_t flags = 0;
			for (const auto& [name, flag] : FLAGS) {
				setMappedFlag(flags, row.has(name), flag);
			}
			setMappedFlag(flags, row.isTrue("block_path_find"), ItemFlag::BlockPathfinder);
			setMappedFlag(flags, row.isTrue("block_projectile"), ItemFlag::BlockMissiles);
			setMappedFlag(flags, !row.fields.contains("replaceable") || row.isTrue("replaceable"), ItemFlag::Replaceable);
			setMappedFlag(flags, row.isTrue("allow_dist_read"), ItemFlag::AllowDistRead);
			setMappedFlag(flags, fieldOrFlag(row, "force_use", "Useable"), ItemFlag::ForceUse);
			setMappedFlag(flags, row.fields.contains("charges"), ItemFlag::ExtraChargeable);

			const bool writeable = row.isTrue("writeable") || row.isTrue("write_once");
			setMappedFlag(flags, writeable || fieldOrFlag(row, "readable", "Readable"), ItemFlag::CanReadText);
			setMappedFlag(flags, writeable, ItemFlag::CanWriteText);

			if (const FloorChangeName* change = findByName(FLOOR_CHANGES, row.text("floor_change"))) {
				flags |= flagMask(ItemFlag::FloorChange) | flagMask(change->flag);
			}
			return flags;
		}

		ItemDecayInfo decayOf(const ItemRow& row) {
			std::optional<ItemDecayInfo> decay;
			// On the server a target below zero means that the item stays.
			if (const auto target = row.integer("decay_to"); target && *target >= 0) {
				(void)ApplyItemDecayAttribute("decayto", std::to_string(*target), decay);
			}
			if (const auto duration = row.integer("duration")) {
				(void)ApplyItemDecayAttribute("duration", std::to_string(*duration), decay);
			}
			return decay.value_or(ItemDecayInfo{});
		}
	} // namespace

	std::optional<std::string> FindUnusableField(const ItemRow& row) {
		for (const auto& [field, value] : row.fields) {
			if (const auto wanted = requirement(field, value)) {
				return std::format("Item id {}: {} must be {}.", row.id, field, *wanted);
			}
		}
		return std::nullopt;
	}

	ClientItemId DrawnClientId(const ItemRow& row) {
		return integerOr<ClientItemId>(row, "disguise", row.id);
	}

	ResolvedItemDefinitionRow ToDefinitionRow(const ItemRow& row, const DatItemFragment& drawn) {
		ResolvedItemDefinitionRow result;
		result.server_id = row.id;
		result.client_id = DrawnClientId(row);
		setKind(row, result);
		result.flags = flagsOf(row) | (drawn.flags & CLIENT_FLAGS);
		result.volume = integerOr<uint16_t>(row, "container_size", 0);
		const bool has_text = (result.flags & flagMask(ItemFlag::CanReadText)) != 0;
		result.max_text_len = integerOr<uint16_t>(row, "max_text_len", has_text ? LONGEST_TEXT : 0);
		result.weight = integerOr<float>(row, "weight", 0.0f) / 100.0f;
		result.attack = integerOr<int>(row, "attack", 0);
		result.defense = integerOr<int>(row, "defense", 0);
		result.armor = integerOr<int>(row, "armor", 0);
		result.charges = integerOr<uint32_t>(row, "charges", 0);
		result.rotate_to = integerOr<uint16_t>(row, "rotate_to", 0);
		result.way_speed = integerOr<uint16_t>(row, "speed", result.way_speed);
		result.always_on_top_order = integerOr<int>(row, "always_on_top_order", 0);
		result.name = row.text("name");
		result.editor_suffix = row.text("editor_suffix");
		result.description = row.text("description");
		result.passive_metadata_json = drawn.passive_metadata_json;
		result.decay_info = decayOf(row);
		return result;
	}
} // namespace rme::ron
