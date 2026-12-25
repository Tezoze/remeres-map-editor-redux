//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "rendering/drawers/overlays/place_mark_drawer.h"

#include "ui/theme.h"

#include <nanovg.h>

namespace {

	void StrokeFrame(NVGcontext* vg, const rme::rendering::PlaceMarkRect& frame, float line_width, Theme::Role role) {
		const wxColour colour = Theme::Get(role);
		nvgBeginPath(vg);
		nvgRect(vg, frame.x, frame.y, frame.size, frame.size);
		nvgStrokeWidth(vg, line_width);
		nvgStrokeColor(vg, nvgRGBA(colour.Red(), colour.Green(), colour.Blue(), 255));
		nvgStroke(vg);
	}

} // namespace

void PlaceMarkDrawer::draw(NVGcontext* vg, const rme::rendering::PlaceMarkRect& frame, float line_width) const {
	nvgSave(vg);
	// The wider line below keeps the frame visible on bright and on dark ground.
	StrokeFrame(vg, frame, line_width * 2, Theme::Role::TextOnAccent);
	StrokeFrame(vg, frame, line_width, Theme::Role::Accent);
	nvgRestore(vg);
}
