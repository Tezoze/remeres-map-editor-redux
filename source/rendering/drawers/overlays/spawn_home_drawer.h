//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_RENDERING_DRAWERS_OVERLAYS_SPAWN_HOME_DRAWER_H_
#define RME_RENDERING_DRAWERS_OVERLAYS_SPAWN_HOME_DRAWER_H_

#include "app/definitions.h"

#include <cstdint>

class CreatureDrawer;
class CreatureNameDrawer;
class Map;
class Position;
class Spawn;
class SpriteBatch;
class SpriteDrawer;
struct RenderFrameContext;

namespace rme::rendering {

	/// Draws the spawns of a TFS-RUST map, whose creatures belong to the spawn and not to a tile.
	/// Other maps draw nothing here: their creatures are part of the tiles and their spawns of ZoneOverlayDrawer.
	class SpawnHomeDrawer {
	public:
		SpawnHomeDrawer(CreatureDrawer& creature_drawer, SpriteDrawer& sprite_drawer, CreatureNameDrawer& creature_name_drawer);

		void beginFrame() noexcept {
			animation_step_ms_ = 0;
		}
		/// The shortest animation step of the creatures drawn since beginFrame(); 0 when all stand still.
		[[nodiscard]] uint32_t animationStepMs() const noexcept {
			return animation_step_ms_;
		}

		/// The marker, creature and label of every spawn in view.
		void drawFloor(SpriteBatch& sprite_batch, const Map& map, int map_z, const RenderFrameContext& ctx);
		/// The radius of the spawns that are selected or under the mouse.
		void drawFloorRadii(SpriteBatch& sprite_batch, const Map& map, int map_z, const RenderFrameContext& ctx) const;

		/// The first creature of the spawn, with a label for all of them.
		void drawCreature(
			SpriteBatch& sprite_batch,
			const Spawn& spawn,
			const Position& centre,
			const RenderFrameContext& ctx,
			const DrawColor& color
		);
		/// Draw it before the creature, which would be hidden otherwise.
		static void drawMarker(SpriteBatch& sprite_batch, const Position& centre, const RenderFrameContext& ctx, float alpha);
		static void drawRadius(SpriteBatch& sprite_batch, const Spawn& spawn, const Position& centre, const RenderFrameContext& ctx);

	private:
		CreatureDrawer& creature_drawer_;
		SpriteDrawer& sprite_drawer_;
		CreatureNameDrawer& creature_name_drawer_;
		uint32_t animation_step_ms_ = 0;
	};

} // namespace rme::rendering

#endif // RME_RENDERING_DRAWERS_OVERLAYS_SPAWN_HOME_DRAWER_H_
