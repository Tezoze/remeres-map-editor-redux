//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "rendering/drawers/overlays/spawn_home_drawer.h"

#include "game/creatures.h"
#include "game/spawn.h"
#include "map/map.h"
#include "map/tile.h"
#include "rendering/core/atlas_manager.h"
#include "rendering/core/creature_animation_sprite.h"
#include "rendering/core/drawing_options.h"
#include "rendering/core/graphics.h"
#include "rendering/core/render_depth.h"
#include "rendering/core/render_frame_context.h"
#include "rendering/core/render_view.h"
#include "rendering/core/sprite_batch.h"
#include "rendering/drawers/entities/creature_drawer.h"
#include "rendering/drawers/entities/creature_name_drawer.h"
#include "rendering/drawers/overlays/zone_overlay_drawer.h"
#include "rendering/indicators/technical_item_registry.h"
#include "rendering/indicators/zone_flags.h"
#include "util/phase_profiler.h"

#include <algorithm>
#include <limits>

namespace rme::rendering {

	namespace {

		/// Spawns of one floor whose centre is at most kMaxCoarseRadius tiles outside the view.
		template <typename Use>
		void VisitSpawnsNearView(const Map& map, int map_z, const RenderView& view, Use use) {
			const ViewBounds bounds = view.getBoundsForFloor(map_z, kMaxCoarseRadius);
			const Position first(std::numeric_limits<int>::min(), bounds.start_y, map_z);
			for (auto it = map.spawns.lower_bound(first); it != map.spawns.end() && it->z == map_z && it->y <= bounds.end_y; ++it) {
				if (it->x < bounds.start_x || it->x > bounds.end_x) {
					continue;
				}
				if (const Tile* tile = map.getTile(*it); tile && tile->spawn) {
					use(*tile, *it);
				}
			}
		}

		Direction DirectionOf(const SpawnEntry& entry) {
			const int direction = entry.direction.value_or(SOUTH);
			return direction >= DIRECTION_FIRST && direction <= DIRECTION_LAST ? static_cast<Direction>(direction) : SOUTH;
		}

		int AnimationStepMs(const Outfit& look, const RenderFrameContext& ctx) {
			if (!animation::AnimateCreaturesAtZoom(ctx.options.show_creature_animation, ctx.view.zoom)) {
				return 0;
			}
			if (look.lookItem != 0) {
				const auto definition = ctx.item_definitions.get(look.lookItem);
				const GameSprite* sprite = definition ? ctx.gfx.getGameSprite(definition.clientId()) : nullptr;
				return sprite ? animation::ItemCreatureAnimationStepMs(*sprite) : 0;
			}
			const GameSprite* sprite = ctx.gfx.getCreatureSprite(look.lookType);
			return sprite ? animation::OutfitAnimationStepMs(*sprite, nullptr) : 0;
		}

	} // namespace

	SpawnHomeDrawer::SpawnHomeDrawer(
		CreatureDrawer& creature_drawer,
		SpriteDrawer& sprite_drawer,
		CreatureNameDrawer& creature_name_drawer
	) :
		creature_drawer_(creature_drawer), sprite_drawer_(sprite_drawer), creature_name_drawer_(creature_name_drawer) {}

	void SpawnHomeDrawer::drawFloor(SpriteBatch& sprite_batch, const Map& map, int map_z, const RenderFrameContext& ctx) {
		const DrawingOptions& options = ctx.options;
		if (!map.isTfsRust() || options.show_as_minimap || options.show_only_colors || ctx.view.zoom > kZoomLODCutoff) {
			return;
		}
		const bool show_markers = options.show_spawns && !options.ingame && ctx.view.zoom <= kSpawnLODDetailThreshold;
		if (!show_markers && !options.show_creatures) {
			return;
		}
		prof::Scope scope(prof::Phase::DynamicOverlay);
		const auto& drag_box = options.transient_selection_bounds;
		VisitSpawnsNearView(map, map_z, ctx.view, [&](const Tile& tile, const Position& centre) {
			if (options.show_only_modified && !tile.isModified()) {
				return;
			}
			if (show_markers) {
				drawMarker(sprite_batch, centre, ctx, 1.0f);
			}
			if (options.show_creatures) {
				const bool selected = tile.spawn->isSelected() || (drag_box && drag_box->contains(centre.x, centre.y));
				const bool darkened = selected && !options.ingame;
				drawCreature(sprite_batch, *tile.spawn, centre, ctx, darkened ? DrawColor(127, 127, 127) : DrawColor());
			}
		});
	}

	void SpawnHomeDrawer::drawFloorRadii(SpriteBatch& sprite_batch, const Map& map, int map_z, const RenderFrameContext& ctx) const {
		if (!map.isTfsRust() || !ctx.options.show_spawns || ctx.options.ingame || ctx.view.zoom > kZoomLODCutoff) {
			return;
		}
		prof::Scope scope(prof::Phase::BadgeOverlay);
		const Position mouse(ctx.view.mouse_map_x, ctx.view.mouse_map_y, ctx.view.floor);
		VisitSpawnsNearView(map, map_z, ctx.view, [&](const Tile& tile, const Position& centre) {
			if (tile.spawn->isSelected() || centre == mouse) {
				drawRadius(sprite_batch, *tile.spawn, centre, ctx);
			}
		});
	}

	void SpawnHomeDrawer::drawCreature(
		SpriteBatch& sprite_batch,
		const Spawn& spawn,
		const Position& centre,
		const RenderFrameContext& ctx,
		const DrawColor& color
	) {
		const SpawnEntry* first = FirstCreature(spawn.getEntries());
		if (!first) {
			return;
		}
		const Position position(centre.x + first->dx, centre.y + first->dy, centre.z);
		int draw_x = 0;
		int draw_y = 0;
		if (!ctx.view.IsTileVisible(position.x, position.y, position.z, draw_x, draw_y)) {
			return;
		}

		const bool is_npc = first->kind == SpawnEntry::Kind::Npc;
		const Outfit& look = g_creatures.lookOf(first->name, is_npc);
		creature_drawer_.BlitCreature(
			sprite_batch,
			&sprite_drawer_,
			draw_x,
			draw_y,
			look,
			DirectionOf(*first),
			CreatureDrawOptions{
				.color = color,
				.map_pos = position,
				.view = &ctx.view,
				.ctx = &ctx,
				.depth = calculateTileDepth(position.x, position.y, RenderSublayer::DynamicEntity),
			}
		);
		animation_step_ms_ = animation::ShortestStepMs(static_cast<int>(animation_step_ms_), AnimationStepMs(look, ctx));

		if (ctx.options.show_creature_names || ctx.options.show_creature_timers) {
			const auto [displacement_x, displacement_y] = CreatureDrawer::ResolveSpriteDisplacement(look, ctx.gfx);
			creature_name_drawer_.addLabel(
				position,
				spawn.getLabel(),
				first->spawntime.value_or(DEFAULT_SPAWN_TIME),
				is_npc,
				displacement_x,
				displacement_y
			);
		}
	}

	void SpawnHomeDrawer::drawMarker(SpriteBatch& sprite_batch, const Position& centre, const RenderFrameContext& ctx, float alpha) {
		const AtlasRegion* white_pixel = ctx.atlas.getWhitePixel();
		int draw_x = 0;
		int draw_y = 0;
		if (!white_pixel || !ctx.view.IsTileVisible(centre.x, centre.y, centre.z, draw_x, draw_y)) {
			return;
		}
		sprite_batch.draw(
			static_cast<float>(draw_x),
			static_cast<float>(draw_y),
			TILE_SIZE,
			TILE_SIZE,
			*white_pixel,
			1.0f,
			1.0f,
			1.0f,
			alpha,
			0.0f,
			MakeIndicatorZoneFlag(static_cast<uint8_t>(TileIndicatorType::Spawn)),
			// Over the items of the tile and under a creature.
			calculateTileDepth(centre.x, centre.y, RenderSublayer::CommonItem, 3)
		);
	}

	void SpawnHomeDrawer::drawRadius(SpriteBatch& sprite_batch, const Spawn& spawn, const Position& centre, const RenderFrameContext& ctx) {
		const int radius = spawn.getSize();
		int left = 0;
		int top = 0;
		ctx.view.getScreenPosition(centre.x - radius, centre.y - radius, centre.z, left, top);
		const auto x = static_cast<float>(left);
		const auto y = static_cast<float>(top);
		const auto size = static_cast<float>((2 * radius + 1) * TILE_SIZE);
		// Two pixels of the screen at every zoom.
		const float line = 2.0f * std::max(1.0f, ctx.view.zoom);
		const glm::vec4 color(glm::vec3(ctx.options.zone_spawn_color), 1.0f);
		sprite_batch.drawRect(x, y, size, line, color, ctx.atlas);
		sprite_batch.drawRect(x, y + size - line, size, line, color, ctx.atlas);
		sprite_batch.drawRect(x, y + line, line, size - 2.0f * line, color, ctx.atlas);
		sprite_batch.drawRect(x + size - line, y + line, line, size - 2.0f * line, color, ctx.atlas);
	}

} // namespace rme::rendering
