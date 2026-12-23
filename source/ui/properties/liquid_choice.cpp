//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "ui/properties/liquid_choice.h"
#include "app/main.h"

#include "game/item.h"
#include "game/liquids.h"

#include <format>

void FillLiquidChoice(wxChoice& choice, const Item& item, MapDialect dialect) {
	const uint16_t current = item.getSubtype();
	const auto append = [&choice, current](uint16_t number, std::string_view name) {
		const int row = choice.Append(wxstr(name), reinterpret_cast<void*>(static_cast<uintptr_t>(number)));
		if (number == current) {
			choice.SetSelection(row);
		}
	};

	choice.Clear();
	for (const Liquid& liquid : LiquidsOf(dialect)) {
		// A pool is always of something, unless the map says otherwise.
		if (liquid.number != kNoLiquid || current == kNoLiquid || item.isFluidContainer()) {
			append(liquid.number, liquid.name);
		}
	}
	if (choice.GetSelection() == wxNOT_FOUND) {
		append(current, std::format("Unknown ({})", current));
	}
}

std::optional<uint16_t> ChosenLiquid(const wxChoice& choice) {
	const int selection = choice.GetSelection();
	if (selection == wxNOT_FOUND) {
		return std::nullopt;
	}
	return static_cast<uint16_t>(reinterpret_cast<uintptr_t>(choice.GetClientData(selection)));
}
