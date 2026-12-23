//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_GROUND_BORDER_CALCULATOR_H
#define RME_GROUND_BORDER_CALCULATOR_H

#include "app/main.h"

class BaseMap;
class Tile;

/**
 * @brief Handles the calculation of ground borders.
 */
class GroundBorderCalculator {
public:
	/**
	 * @brief Calculates and applies borders for a specific tile.
	 *
	 * @param map The map where the tile resides.
	 * @param tile The tile to calculate borders for.
	 */
	static void calculate(BaseMap* map, Tile* tile);

	/**
	 * @brief Must the borders of the tile stay as they are?
	 *
	 * True on a TFS-RUST map when the tile or a neighbour has a ground that belongs to no brush: nobody
	 * knows which borders belong there. A missing tile or one without ground does not count.
	 */
	[[nodiscard]] static bool keepsBorders(const BaseMap& map, const Tile& tile);
};

#endif // RME_GROUND_BORDER_CALCULATOR_H
