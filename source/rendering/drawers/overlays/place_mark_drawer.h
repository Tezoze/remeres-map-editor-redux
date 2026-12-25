//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_RENDERING_DRAWERS_OVERLAYS_PLACE_MARK_DRAWER_H_
#define RME_RENDERING_DRAWERS_OVERLAYS_PLACE_MARK_DRAWER_H_

#include "rendering/core/place_mark.h"

struct NVGcontext;

/// Draws the frame around the tile that MapCanvas::MarkPlace names.
class PlaceMarkDrawer {
public:
	void draw(NVGcontext* vg, const rme::rendering::PlaceMarkRect& frame, float line_width) const;
};

#endif // RME_RENDERING_DRAWERS_OVERLAYS_PLACE_MARK_DRAWER_H_
