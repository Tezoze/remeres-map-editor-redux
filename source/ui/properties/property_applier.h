//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_PROPERTY_APPLIER_H
#define RME_PROPERTY_APPLIER_H

#include "app/main.h"
#include "map/position.h"

#include <string>

class Item;
class Door;
class Teleport;

/// Why the charges of an item of a TFS-RUST map cannot be changed.
inline constexpr const char* kChargesNotSaved = "A map of the TFS-RUST server has no place for charges.";

class PropertyApplier {
public:
	static void applyItemProperties(Item* item, int count, int uid, int aid, int tier);
	static void applyDoorProperties(Door* door, uint8_t door_id);
	static void applyTeleportProperties(Teleport* teleport, const Position& dest);
	/// Sets a number of the item and removes it at 0. An unchanged number stays as it is, also a 0 from the file.
	static void applyValue(Item* item, const std::string& key, int value);
};

#endif
