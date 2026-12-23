#include "game/liquids.h"

#include <algorithm>
#include <array>

namespace {
	constexpr uint8_t kEmpty = 0;
	constexpr uint8_t kBlue = 1;
	constexpr uint8_t kRed = 2;
	constexpr uint8_t kBrown = 3;
	constexpr uint8_t kGreen = 4;
	constexpr uint8_t kYellow = 5;
	constexpr uint8_t kWhite = 6;
	constexpr uint8_t kPurple = 7;

	// The numbers of CipSoft's 7.x servers.
	constexpr std::array kServerLiquids{
		Liquid{kNoLiquid, "None", kEmpty},
		Liquid{kWater, "Water", kBlue},
		Liquid{2, "Wine", kPurple},
		Liquid{3, "Beer", kBrown},
		Liquid{4, "Mud", kBrown},
		Liquid{5, "Blood", kRed},
		Liquid{6, "Slime", kGreen},
		Liquid{7, "Oil", kBrown},
		Liquid{8, "Urine", kYellow},
		Liquid{9, "Milk", kWhite},
		Liquid{10, "Manafluid", kPurple},
		Liquid{11, "Lifefluid", kRed},
		Liquid{12, "Lemonade", kYellow},
	};

	// Listed by colour.
	constexpr std::array kStandardLiquids{
		Liquid{kNoLiquid, "None", kEmpty},
		Liquid{kWater, "Water", kBlue},
		Liquid{9, "Water (Alternative)", kBlue},
		Liquid{2, "Blood", kRed},
		Liquid{10, "Lifefluid", kRed},
		Liquid{26, "Lava", kRed},
		Liquid{3, "Beer", kBrown},
		Liquid{43, "Mead", kBrown},
		Liquid{19, "Mud", kBrown},
		Liquid{11, "Oil", kBrown},
		Liquid{27, "Rum", kBrown},
		Liquid{35, "Tea", kBrown},
		Liquid{4, "Slime", kGreen},
		Liquid{12, "Slime (Alternative)", kGreen},
		Liquid{28, "Swamp", kGreen},
		Liquid{21, "Fruit Juice", kYellow},
		Liquid{5, "Lemonade", kYellow},
		Liquid{13, "Urine", kYellow},
		Liquid{14, "Coconut Milk", kWhite},
		Liquid{6, "Milk", kWhite},
		Liquid{7, "Manafluid", kPurple},
		Liquid{15, "Wine", kPurple},
		Liquid{8, "Ink", kEmpty},
	};

	constexpr uint8_t StandardPattern(uint16_t number) {
		return static_cast<uint8_t>(number & 7);
	}

	static_assert(std::ranges::all_of(kStandardLiquids, [](const Liquid& liquid) {
		return liquid.sprite_pattern == StandardPattern(liquid.number);
	}));
	static_assert([] {
		for (size_t i = 0; i < kServerLiquids.size(); ++i) {
			if (kServerLiquids[i].number != i) {
				return false;
			}
		}
		return true;
	}());
} // namespace

std::span<const Liquid> LiquidsOf(MapDialect dialect) noexcept {
	if (dialect == MapDialect::TfsRust) {
		return kServerLiquids;
	}
	return kStandardLiquids;
}

uint8_t LiquidPattern(uint16_t number, MapDialect dialect) noexcept {
	if (dialect == MapDialect::TfsRust) {
		return number < kServerLiquids.size() ? kServerLiquids[number].sprite_pattern : kEmpty;
	}
	return StandardPattern(number);
}
