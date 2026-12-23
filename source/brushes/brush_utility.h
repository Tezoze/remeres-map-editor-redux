//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_BRUSH_UTILITY_H_
#define RME_BRUSH_UTILITY_H_

#include "map/position.h"
#include <vector>

class Map;
class GroundBrush;
class Item;

class BrushUtility {
public:
	static void GetTilesToDraw(int mouse_map_x, int mouse_map_y, int floor, std::vector<Position>* tilestodraw, std::vector<Position>* tilestoborder, bool fill = false);

	/// Must a brush that erases leave the item alone? Only when the user has not turned the protection off.
	[[nodiscard]] static bool IsProtectedFromErasing(const Item& item);

private:
	static bool FloodFill(Map* map, const Position& center, int x, int y, GroundBrush* brush, std::vector<Position>* positions);

	enum {
		BLOCK_SIZE = 100
	};

	static inline int GetFillIndex(int x, int y) {
		return x + BLOCK_SIZE * y;
	}

	static bool processed[BLOCK_SIZE * BLOCK_SIZE];
	static int countMaxFills;
};

#endif
