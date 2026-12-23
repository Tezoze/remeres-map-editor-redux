//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "app/main.h"
#include "ui/properties/property_applier.h"
#include "game/item.h"
#include "game/complexitem.h"

void PropertyApplier::applyItemProperties(Item* item, int count, int uid, int aid, int tier) {
	// Setting an equal count would give one to an item that has none in the file.
	if ((item->isStackable() || item->isCharged()) && count != item->getSubtype()) {
		item->setSubtype(count);
	}
	item->setUniqueID(uid);
	item->setActionID(aid);
	item->setTier(tier);
}

void PropertyApplier::applyDoorProperties(Door* door, uint8_t door_id) {
	door->setDoorID(door_id);
}

void PropertyApplier::applyTeleportProperties(Teleport* teleport, const Position& dest) {
	if (dest != teleport->getDestination()) {
		teleport->setDestination(dest);
	}
}

void PropertyApplier::applyValue(Item* item, const std::string& key, int value) {
	const int32_t* current = item->getIntegerAttribute(key);
	if (value == (current ? *current : 0)) {
		return;
	}
	if (value > 0) {
		item->setAttribute(key, static_cast<int32_t>(value));
	} else {
		item->eraseAttribute(key);
	}
}
