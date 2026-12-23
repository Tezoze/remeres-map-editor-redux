//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "app/main.h"
#include "item_serialization_otbm.h"
#include "game/item.h"
#include "game/complexitem.h"
#include "item_definitions/core/item_definition_store.h"
#include "map/tile.h"
#include "io/filehandle.h"
#include "io/otbm/fast_otbm_reader.h"
#include <spdlog/spdlog.h>

#include <algorithm>
#include <array>
#include <limits>
#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

	// The numbers only a TFS-RUST map has. They are written in this order.
	const std::array<std::pair<uint8_t, const std::string*>, 6> kServerNumbers{{
		{OTBM_ATTR_KEY_NUMBER, &Item::ATTR_KEY_NUMBER},
		{OTBM_ATTR_KEYHOLE_NUMBER, &Item::ATTR_KEYHOLE_NUMBER},
		{OTBM_ATTR_DOOR_QUEST_NUMBER, &Item::ATTR_DOOR_QUEST_NUMBER},
		{OTBM_ATTR_DOOR_QUEST_VALUE, &Item::ATTR_DOOR_QUEST_VALUE},
		{OTBM_ATTR_DOOR_LEVEL, &Item::ATTR_DOOR_LEVEL},
		{OTBM_ATTR_CHEST_QUEST_NUMBER, &Item::ATTR_CHEST_QUEST_NUMBER},
	}};

	const std::string* serverNumberKey(uint8_t attribute) {
		const auto found = std::ranges::find(kServerNumbers, attribute, &std::pair<uint8_t, const std::string*>::first);
		return found == kServerNumbers.end() ? nullptr : found->second;
	}

	bool canHoldCount(const Item& item) {
		return item.isStackable() || item.isSplash() || item.isFluidContainer();
	}

	template <typename Stream>
	std::unique_ptr<Item> createStandardItem(const IOMap& maphandle, Stream& stream) {
		uint16_t _id;
		if (!stream.getU16(_id)) {
			return nullptr;
		}

		uint8_t _count = 0;
		const auto iType = g_item_definitions.get(_id);
		if (maphandle.version.otbm == MAP_OTBM_1) {
			if (!iType) {
				return nullptr;
			}
			if (iType.hasFlag(ItemFlag::Stackable) || iType.isSplash() || iType.isFluidContainer()) {
				if (!stream.getU8(_count)) {
					return nullptr;
				}
			}
		}
		return Item::Create(_id, _count);
	}

	template <typename Stream>
	bool readAttribute(const IOMap& maphandle, uint8_t attr, Stream& stream, Item& item) {
		if (const std::string* key = maphandle.version.dialect == MapDialect::TfsRust ? serverNumberKey(attr) : nullptr) {
			uint16_t number;
			if (!stream.getU16(number)) {
				return false;
			}
			item.setAttribute(*key, static_cast<int32_t>(number));
			return true;
		}

		switch (attr) {
			case OTBM_ATTR_COUNT: {
				uint8_t subtype;
				if (!stream.getU8(subtype)) {
					return false;
				}
				item.setSubtype(subtype);
				break;
			}
			case OTBM_ATTR_ACTION_ID: {
				uint16_t aid;
				if (!stream.getU16(aid)) {
					return false;
				}
				item.setActionID(aid);
				break;
			}
			case OTBM_ATTR_UNIQUE_ID: {
				uint16_t uid;
				if (!stream.getU16(uid)) {
					return false;
				}
				item.setUniqueID(uid);
				break;
			}
			case OTBM_ATTR_CHARGES: {
				uint16_t charges;
				if (!stream.getU16(charges)) {
					return false;
				}
				item.setSubtype(charges);
				break;
			}
			case OTBM_ATTR_TEXT: {
				std::string text;
				if (!stream.getString(text)) {
					return false;
				}
				item.setText(text);
				break;
			}
			case OTBM_ATTR_DESC: {
				std::string desc;
				if (!stream.getString(desc)) {
					return false;
				}
				item.setDescription(desc);
				break;
			}
			case OTBM_ATTR_TIER: {
				uint8_t tier;
				if (!stream.getU8(tier)) {
					return false;
				}
				item.setTier(static_cast<uint16_t>(tier));
				break;
			}
			case OTBM_ATTR_TELE_DEST: {
				if (auto tele = item.asTeleport()) {
					uint16_t x, y;
					uint8_t z;
					if (!stream.getU16(x) || !stream.getU16(y) || !stream.getU8(z)) {
						return false;
					}
					tele->setDestination(Position(x, y, z));
				} else {
					return stream.skip(5);
				}
				break;
			}
			case OTBM_ATTR_HOUSEDOORID: {
				if (auto door = item.asDoor()) {
					uint8_t id;
					if (!stream.getU8(id)) {
						return false;
					}
					door->setDoorID(id);
				} else {
					return stream.skip(1);
				}
				break;
			}
			case OTBM_ATTR_DEPOT_ID: {
				if (auto depot = item.asDepot()) {
					uint16_t id;
					if (!stream.getU16(id)) {
						return false;
					}
					if (id > 255) {
						spdlog::error("ItemSerializationOTBM: Depot ID too large: {}", id);
						return false;
					}
					depot->setDepotID(static_cast<uint8_t>(id));
				} else {
					return stream.skip(2);
				}
				break;
			}
			case OTBM_ATTR_PODIUMOUTFIT: {
				if (auto podium = item.asPodium()) {
					uint8_t flags;
					uint8_t direction;
					if (!stream.getU8(flags) || !stream.getU8(direction)) {
						return false;
					}

					uint16_t lookType, lookMount;
					uint8_t lookHead, lookBody, lookLegs, lookFeet, lookAddon;
					uint8_t lookMountHead, lookMountBody, lookMountLegs, lookMountFeet;

					if (!stream.getU16(lookType) || !stream.getU8(lookHead) || !stream.getU8(lookBody) || !stream.getU8(lookLegs)
						|| !stream.getU8(lookFeet) || !stream.getU8(lookAddon) || !stream.getU16(lookMount) || !stream.getU8(lookMountHead)
						|| !stream.getU8(lookMountBody) || !stream.getU8(lookMountLegs) || !stream.getU8(lookMountFeet)) {
						return false;
					}

					Outfit newOutfit;
					newOutfit.lookType = lookType;
					newOutfit.lookHead = lookHead;
					newOutfit.lookBody = lookBody;
					newOutfit.lookLegs = lookLegs;
					newOutfit.lookFeet = lookFeet;
					newOutfit.lookAddon = lookAddon;
					newOutfit.lookMount = lookMount;
					newOutfit.lookMountHead = lookMountHead;
					newOutfit.lookMountBody = lookMountBody;
					newOutfit.lookMountLegs = lookMountLegs;
					newOutfit.lookMountFeet = lookMountFeet;

					podium->setShowOutfit((flags & PODIUM_SHOW_OUTFIT) != 0);
					podium->setShowMount((flags & PODIUM_SHOW_MOUNT) != 0);
					podium->setShowPlatform((flags & PODIUM_SHOW_PLATFORM) != 0);
					podium->setDirection(direction);
					podium->setOutfit(newOutfit);
				} else {
					return stream.skip(15);
				}
				break;
			}
			default:
				return false;
		}
		return true;
	}

	template <typename Stream>
	bool readAttributes(const IOMap& maphandle, Stream& stream, Item& item) {
		uint8_t attribute;
		while (stream.getU8(attribute)) {
			if (attribute == OTBM_ATTR_ATTRIBUTE_MAP) {
				bool read;
				if constexpr (std::is_same_v<Stream, BinaryNode>) {
					read = item.unserializeAttributeMap(maphandle, &stream);
				} else {
					read = item.unserializeAttributeMap(maphandle, stream);
				}
				if (!read) {
					spdlog::warn("Failed to read attribute map for item id={} ('{}')", item.getID(), item.getName());
					return false;
				}
				const int32_t* serverIdAttr = item.getIntegerAttribute("serverId");
				if (serverIdAttr && *serverIdAttr > 0) {
					item.setID(static_cast<ServerItemId>(*serverIdAttr));
				}
			} else if (!readAttribute(maphandle, attribute, stream, item)) {
				// Unrecognized or junk byte (e.g. trailing subtype written by some map editors).
				// Stop reading attributes but don't fail: keep the item as-is.
				break;
			}
		}
		return true;
	}

	std::unique_ptr<Item> createServerItem(uint16_t id, bool has_contents) {
		if (id == 0) {
			return nullptr;
		}
		std::unique_ptr<Item> item = has_contents ? std::make_unique<Container>(id) : Item::Create(id, 0);
		if (Container* container = item->asContainer()) {
			container->keepContents();
		}
		if (canHoldCount(*item)) {
			// The server takes a stack without count as one piece.
			item->setSubtype(item->isStackable() ? 1 : 0);
			item->setCountAbsent();
		}
		return item;
	}

	/// The length of the attributes that only some kinds of items have a place for.
	std::optional<size_t> lengthOfSpecialValue(uint8_t attribute) {
		switch (attribute) {
			case OTBM_ATTR_COUNT:
			case OTBM_ATTR_HOUSEDOORID:
				return 1;
			case OTBM_ATTR_DEPOT_ID:
				return 2;
			case OTBM_ATTR_TELE_DEST:
				return 5;
			default:
				return std::nullopt;
		}
	}

	/// Can the item take over the value of such an attribute?
	bool hasPlaceFor(uint8_t attribute, FastOTBMStream value, const Item& item) {
		switch (attribute) {
			case OTBM_ATTR_COUNT:
				return canHoldCount(item);
			case OTBM_ATTR_TELE_DEST:
				return item.asTeleport() != nullptr;
			case OTBM_ATTR_HOUSEDOORID: {
				const Door* door = item.asDoor();
				return door && door->isRealDoor();
			}
			case OTBM_ATTR_DEPOT_ID: {
				uint16_t number = 0;
				return item.asDepot() && value.getU16(number) && number <= std::numeric_limits<uint8_t>::max();
			}
			default:
				return false;
		}
	}

	/// Does the item have a value of its own for such an attribute, which is then written?
	bool writesOwnValue(uint8_t attribute, const Item& item) {
		switch (attribute) {
			case OTBM_ATTR_COUNT:
				return canHoldCount(item) && !item.isCountAbsent();
			case OTBM_ATTR_TELE_DEST: {
				const Teleport* teleport = item.asTeleport();
				return teleport && teleport->isDestinationSet();
			}
			case OTBM_ATTR_HOUSEDOORID: {
				const Door* door = item.asDoor();
				return door && door->getDoorID() != 0;
			}
			case OTBM_ATTR_DEPOT_ID: {
				const Depot* depot = item.asDepot();
				return depot && depot->getDepotID() != 0;
			}
			default:
				return false;
		}
	}

	bool isServerAttribute(uint8_t attribute) {
		switch (attribute) {
			case OTBM_ATTR_ACTION_ID:
			case OTBM_ATTR_UNIQUE_ID:
			case OTBM_ATTR_TEXT:
			case OTBM_ATTR_DESC:
			case OTBM_ATTR_TELE_DEST:
			case OTBM_ATTR_DEPOT_ID:
			case OTBM_ATTR_HOUSEDOORID:
			case OTBM_ATTR_COUNT:
				return true;
			default:
				return serverNumberKey(attribute) != nullptr;
		}
	}

	/// Reads the attributes of an item of a TFS-RUST map. What the item cannot take over is kept as bytes.
	void readServerAttributes(const IOMap& maphandle, FastOTBMStream& stream, Item& item) {
		std::vector<uint8_t> tail;
		const auto keep = [&tail](FastOTBMStream part) {
			const std::vector<uint8_t> bytes = part.readRemainingRawProps();
			tail.insert(tail.end(), bytes.begin(), bytes.end());
		};
		while (stream.hasMoreProps()) {
			const uint8_t* const start = stream.p;
			const uint8_t attribute = stream.readByte();
			const auto length = lengthOfSpecialValue(attribute);
			if (length && !hasPlaceFor(attribute, stream, item) && stream.skip(*length)) {
				keep(FastOTBMStream(start, stream.p));
				if (Depot* depot = item.asDepot(); depot && attribute == OTBM_ATTR_DEPOT_ID) {
					// The server takes the last number, so an earlier one must not replace this one.
					depot->setDepotID(0);
				}
				continue;
			}
			if (isServerAttribute(attribute) && readAttribute(maphandle, attribute, stream, item)) {
				continue;
			}
			keep(FastOTBMStream(start, stream.end));
			break;
		}
		if (!tail.empty()) {
			item.setRawTail(std::move(tail));
		}
	}

	void writeIds(NodeFileWriteHandle& f, const Item& item) {
		uint16_t actionId = item.getActionID();
		if (actionId > 0) {
			f.addU8(OTBM_ATTR_ACTION_ID);
			f.addU16(actionId);
		}

		uint16_t uniqueId = item.getUniqueID();
		if (uniqueId > 0) {
			f.addU8(OTBM_ATTR_UNIQUE_ID);
			f.addU16(uniqueId);
		}
	}

	void writeTexts(NodeFileWriteHandle& f, const Item& item) {
		std::string text(item.getText());
		if (!text.empty()) {
			if (text.size() <= 0xFFFF) {
				f.addU8(OTBM_ATTR_TEXT);
				f.addString(text);
			} else {
				spdlog::warn(
					"ItemSerializationOTBM: Item '{}' text length ({}) exceeds 65535 bytes, omitting native OTBM_ATTR_TEXT tag",
					item.getName(),
					text.size()
				);
			}
		}

		std::string description(item.getDescription());
		if (!description.empty()) {
			if (description.size() <= 0xFFFF) {
				f.addU8(OTBM_ATTR_DESC);
				f.addString(description);
			} else {
				spdlog::warn(
					"ItemSerializationOTBM: Item '{}' description length ({}) exceeds 65535 bytes, omitting native OTBM_ATTR_DESC tag",
					item.getName(),
					description.size()
				);
			}
		}
	}

	void writeDestination(NodeFileWriteHandle& f, const Teleport& teleport) {
		const Position destination = teleport.getDestination();
		f.addU8(OTBM_ATTR_TELE_DEST);
		f.addU16(destination.x);
		f.addU16(destination.y);
		f.addU8(destination.z);
	}

	void writeDoorOrDepotNumber(NodeFileWriteHandle& f, const Item& item) {
		if (writesOwnValue(OTBM_ATTR_HOUSEDOORID, item)) {
			f.addU8(OTBM_ATTR_HOUSEDOORID);
			f.addU8(item.asDoor()->getDoorID());
		} else if (writesOwnValue(OTBM_ATTR_DEPOT_ID, item)) {
			f.addU8(OTBM_ATTR_DEPOT_ID);
			f.addU16(item.asDepot()->getDepotID());
		}
	}

	/// Leaves out what the item has a value of its own for: the server would take the kept one, because it comes last.
	void writeRawTail(NodeFileWriteHandle& f, const Item& item) {
		auto tail = item.getRawTail();
		while (!tail.empty()) {
			const auto length = lengthOfSpecialValue(tail.front());
			if (!length || tail.size() < 1 + *length) {
				f.addRAW(tail.data(), tail.size());
				return;
			}
			if (!writesOwnValue(tail.front(), item)) {
				f.addRAW(tail.data(), 1 + *length);
			}
			tail = tail.subspan(1 + *length);
		}
	}

	/// Writes only what the server reads: it takes an item without any of its attributes when it does not know one of them.
	void writeServerAttributes(NodeFileWriteHandle& f, const Item& item) {
		if (writesOwnValue(OTBM_ATTR_COUNT, item)) {
			f.addU8(OTBM_ATTR_COUNT);
			f.addU8(item.getSubtype());
		}
		writeIds(f, item);
		for (const auto& [attribute, key] : kServerNumbers) {
			if (const int32_t* number = item.getIntegerAttribute(*key)) {
				f.addU8(attribute);
				f.addU16(static_cast<uint16_t>(*number));
			}
		}
		writeTexts(f, item);
		if (writesOwnValue(OTBM_ATTR_TELE_DEST, item)) {
			writeDestination(f, *item.asTeleport());
		}
		writeDoorOrDepotNumber(f, item);
		writeRawTail(f, item);
	}

} // namespace

std::unique_ptr<Item> ItemSerializationOTBM::createFromStream(const IOMap& maphandle, BinaryNode* stream) {
	return createStandardItem(maphandle, *stream);
}

bool ItemSerializationOTBM::unserializeItemNode(const IOMap& maphandle, BinaryNode* node, Item& item, int depth) {
	if (depth >= MAX_CONTAINER_DEPTH) {
		return false;
	}

	if (!readAttributes(maphandle, *node, item)) {
		return false;
	}

	if (auto container = item.asContainer()) {
		BinaryNode* child = node->getChild();
		if (child) {
			do {
				uint8_t type;
				if (!child->getByte(type)) {
					return false;
				}
				if (type != OTBM_ITEM) {
					return false;
				}

				auto childItem = createFromStream(maphandle, child);
				if (!childItem) {
					return false;
				}

				if (!unserializeItemNode(maphandle, child, *childItem, depth + 1)) {
					return false;
				}

				container->getVector().push_back(std::move(childItem));
			} while (child->advance());
		}
	}
	return true;
}

std::unique_ptr<Item> ItemSerializationOTBM::createFromStream(const IOMap& maphandle, FastOTBMStream& stream) {
	if (maphandle.version.dialect == MapDialect::TfsRust) {
		uint16_t id;
		return stream.getU16(id) ? createServerItem(id, false) : nullptr;
	}
	return createStandardItem(maphandle, stream);
}

std::unique_ptr<Item> ItemSerializationOTBM::createFromNode(const IOMap& maphandle, FastOTBMNode& node) {
	if (maphandle.version.dialect == MapDialect::TfsRust) {
		uint16_t id;
		return node.stream.getU16(id) ? createServerItem(id, node.hasChildNodes()) : nullptr;
	}
	return createStandardItem(maphandle, node.stream);
}

bool ItemSerializationOTBM::unserializeItemNode(const IOMap& maphandle, FastOTBMNode& node, Item& item, int depth) {
	if (depth >= MAX_CONTAINER_DEPTH) {
		return false;
	}

	if (maphandle.version.dialect == MapDialect::TfsRust) {
		readServerAttributes(maphandle, node.stream, item);
	} else if (!readAttributes(maphandle, node.stream, item)) {
		return false;
	}

	if (auto container = item.asContainer()) {
		bool ok = true;
		node.forEachChild([&](FastOTBMNode& child) {
			if (!ok) {
				return;
			}
			if (child.type != OTBM_ITEM) {
				ok = false;
				return;
			}

			auto childItem = createFromNode(maphandle, child);
			if (!childItem) {
				ok = false;
				return;
			}

			if (!unserializeItemNode(maphandle, child, *childItem, depth + 1)) {
				ok = false;
				return;
			}

			container->getVector().push_back(std::move(childItem));
		});
		if (!ok) {
			return false;
		}
	}
	return true;
}

bool ItemSerializationOTBM::needsNode(const IOMap& maphandle, const Item& item) {
	if (maphandle.version.dialect == MapDialect::TfsRust) {
		return item.hasAttributes() || item.carriesValues() || (canHoldCount(item) && !item.isCountAbsent());
	}
	return item.isComplex();
}

bool ItemSerializationOTBM::serializeItemNode(const IOMap& maphandle, NodeFileWriteHandle& f, const Item& item) {
	f.addNode(OTBM_ITEM);
	f.addU16(static_cast<uint16_t>(item.getID() > 0xFFFF ? 0 : item.getID()));
	if (maphandle.version.otbm == MAP_OTBM_1) {
		const auto iType = item.getDefinition();
		if (iType.hasFlag(ItemFlag::Stackable) || iType.isSplash() || iType.isFluidContainer()) {
			f.addU8(item.getSubtype());
		}
	}
	serializeItemAttributes(maphandle, f, item);

	if (auto container = item.asContainer()) {
		for (const auto& child : container->getVector()) {
			if (!serializeItemNode(maphandle, f, *child)) {
				return false;
			}
		}
	}
	f.endNode();
	return true;
}

void ItemSerializationOTBM::serializeItemCompact(const IOMap& /*maphandle*/, NodeFileWriteHandle& f, const Item& item) {
	f.addU16(static_cast<uint16_t>(item.getID() > 0xFFFF ? 0 : item.getID()));
}

void ItemSerializationOTBM::serializeItemAttributes(const IOMap& maphandle, NodeFileWriteHandle& f, const Item& item) {
	if (maphandle.version.dialect == MapDialect::TfsRust) {
		writeServerAttributes(f, item);
		return;
	}

	if (maphandle.version.otbm >= MAP_OTBM_2) {
		const auto iType = item.getDefinition();
		if (iType.hasFlag(ItemFlag::Stackable) || iType.isSplash() || iType.isFluidContainer()) {
			f.addU8(OTBM_ATTR_COUNT);
			f.addU8(item.getSubtype());
		}
	}

	if (maphandle.version.otbm == MAP_OTBM_4) {
		if (item.getID() > 0xFFFF && !item.hasIntegerAttribute("serverId")) {
			const_cast<Item&>(item).setAttribute("serverId", static_cast<int32_t>(item.getID()));
		}
		if (item.hasAttributes()) {
			f.addU8(OTBM_ATTR_ATTRIBUTE_MAP);
			item.serializeAttributeMap(maphandle, f);
		}
	}

	// OTBM 5 item definitions report OTB minor 4, but its loader reads charges
	const bool supportsCharges = maphandle.version.otbm == MAP_OTBM_5 || g_item_definitions.MinorVersion >= CLIENT_VERSION_820;
	if (supportsCharges && item.isCharged()) {
		f.addU8(OTBM_ATTR_CHARGES);
		f.addU16(item.getSubtype());
	}

	writeIds(f, item);
	writeTexts(f, item);

	// OTBM 5 only supports classic attributes in BasicItem::readAttr
	if (maphandle.version.otbm != MAP_OTBM_5) {
		uint16_t tier = item.getTier();
		if (tier > 0) {
			if (tier <= 0xFF) {
				f.addU8(OTBM_ATTR_TIER);
				f.addU8(static_cast<uint8_t>(tier));
			} else {
				spdlog::warn("ItemSerializationOTBM: Item '{}' has tier {} exceeding 255; omitting native OTBM_ATTR_TIER tag to preserve full value in attribute map", item.getName(), tier);
			}
		}
	}

	// Specific attributes
	writeDoorOrDepotNumber(f, item);
	if (auto tele = item.asTeleport()) {
		writeDestination(f, *tele);
	} else if (auto podium = item.asPodium()) {
		if (maphandle.version.otbm != MAP_OTBM_5) {
			uint8_t flags = 0;
			if (podium->getShowOutfit()) {
				flags |= PODIUM_SHOW_OUTFIT;
			}
			if (podium->getShowMount()) {
				flags |= PODIUM_SHOW_MOUNT;
			}
			if (podium->getShowPlatform()) {
				flags |= PODIUM_SHOW_PLATFORM;
			}

			const Outfit& outfit = podium->getOutfit();
			f.addU8(OTBM_ATTR_PODIUMOUTFIT);
			f.addU8(flags);
			f.addU8(podium->getDirection());

			f.addU16(outfit.lookType);
			f.addU8(outfit.lookHead);
			f.addU8(outfit.lookBody);
			f.addU8(outfit.lookLegs);
			f.addU8(outfit.lookFeet);
			f.addU8(outfit.lookAddon);

			f.addU16(outfit.lookMount);
			f.addU8(outfit.lookMountHead);
			f.addU8(outfit.lookMountBody);
			f.addU8(outfit.lookMountLegs);
			f.addU8(outfit.lookMountFeet);
		}
	}
}
