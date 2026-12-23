//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_LIQUID_CHOICE_H
#define RME_LIQUID_CHOICE_H

#include "map/map_version_id.h"

#include <cstdint>
#include <optional>

class Item;
class wxChoice;

/// Lists the liquids of the server and selects the one the item has, also when the server does not know its number.
void FillLiquidChoice(wxChoice& choice, const Item& item, MapDialect dialect);

[[nodiscard]] std::optional<uint16_t> ChosenLiquid(const wxChoice& choice);

#endif
