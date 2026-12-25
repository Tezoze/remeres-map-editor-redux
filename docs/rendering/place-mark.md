# Mark on One Tile

## 1. Pattern & Key Files
A frame around one tile of the map, so that the user sees which one is meant after a jump. The quest windows use it.
- `rendering/core/place_mark.h`: `PlaceMarkFrame` decides where the frame stands on the screen, or that there is none. No wx, tested in `tests/test_place_mark.cpp`.
- `rendering/drawers/overlays/place_mark_drawer.{h,cpp}`: draws it with NanoVG.
- `rendering/ui/map_display.{h,cpp}`: `MapCanvas::MarkPlace` keeps the one place that is marked.
- `ui/map_window.{h,cpp}`: `ShowPlace` goes there and marks it, `ClearPlaceMark` takes the mark away.

## 2. When to Use It
Do:
- Call `MapWindow::ShowPlace` when a window sends the user to one tile and stays open beside the map.
- Call `ClearPlaceMark` when that window closes.
- Hide a window that lies on the map after the jump, and show a way back above the map. `QuestWindow::stepAside` and `MapWindow::ShowQuestReturnBar` do it.
Don't:
- Don't use it for many tiles; those are zones or indicators, see [tile indicators](tile-indicator-overlay.md).
- Don't store it in the map or in a tile. It is only a view: nothing to undo or save.

## 3. Minimal Usage
```cpp
map_window->ShowPlace(Position(32345, 32222, 7));
map_window->ClearPlaceMark();
```

## 4. Invariants & Pitfalls
- There is one mark for each view of a map. A new one replaces the old one.
- A click that selects, draws or opens the menu takes it away. Moving the view, zooming and other floors keep it.
- It is drawn only while its own floor is the current one, also when lower floors shine through.
- The frame is at least `FromDIP(16)` wide, so it can be found when a tile is one pixel.
- `MapCanvas::DrawOverlays` returns early without overlays; a visible mark must count as one.
- Don't aim at the free part of the map: on Wayland `GetScreenPosition` of a window is not where it is, and `Move` does nothing. Size, `Hide` and `Show` work.
- `MainMapViewMath::MiddleOffset` rounds as `ScreenToMapPixel` does. Use it for everything that centres the view, else the tile in the middle is one off when zoomed out (`tests/test_map_view_middle.cpp`).
- Mark first, then move: `SetScreenCenterPosition` draws at once.
- Screenshots are taken before the overlays, so the mark is not in them.
- It is not drawn while the map is shown as in the game (`DrawingOptions::ingame`).
