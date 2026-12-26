cmake_minimum_required(VERSION 3.28)


project(rme)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# No C++20 modules are used; skip the per-file dependency scan step.
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
	set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

# Explicitly set configuration types for multi-config generators
set(CMAKE_CONFIGURATION_TYPES "Debug;Release;RelWithDebInfo;MinSizeRel" CACHE STRING "" FORCE)

# Compiler-specific flags
if(MSVC)
	set(CMAKE_CXX_FLAGS                "/W3 /wd4996 /wd4800 /wd4100 /wd4706 /EHsc")
	set(CMAKE_CXX_FLAGS_DEBUG          "/Od /Zi /D__DEBUG__")
	set(CMAKE_CXX_FLAGS_MINSIZEREL     "/O1 /DNDEBUG")
	set(CMAKE_CXX_FLAGS_RELEASE        "/O2 /DNDEBUG")
	set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "/O2 /DNDEBUG")
	set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
else()
	set(CMAKE_CXX_FLAGS                "-Wall -Wextra -Wno-unused-parameter -Wno-unused-variable -Wno-deprecated-declarations -Wno-overloaded-virtual -Wno-strict-aliasing -Wno-sign-compare -Wno-unused-function -Wunused-result")
	set(CMAKE_CXX_FLAGS_DEBUG          "-O0 -g -D__DEBUG__")
	set(CMAKE_CXX_FLAGS_MINSIZEREL     "-Os -DNDEBUG")
	set(CMAKE_CXX_FLAGS_RELEASE        "-O3 -DNDEBUG")
	set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "-O2 -g -DNDEBUG")
endif()

find_package(OpenGL REQUIRED)
set(protobuf_MODULE_COMPATIBLE TRUE)
find_package(Protobuf REQUIRED)
find_package(LibLZMA REQUIRED)

if(WIN32)
    set(Boost_THREADAPI win32)
endif()
find_package(Boost 1.34.0 COMPONENTS thread system REQUIRED)

find_package(wxWidgets 3.3 COMPONENTS html aui gl adv core net base propgrid stc REQUIRED)


find_package(ZLIB REQUIRED)


# wxWidgets_USE_FILE is set by vcpkg/system wxWidgets, but empty with Conan
if(wxWidgets_USE_FILE)
	include(${wxWidgets_USE_FILE})
endif()

find_package(glad CONFIG REQUIRED)
find_package(glm CONFIG REQUIRED)
find_package(spdlog CONFIG REQUIRED)
find_package(tomlplusplus CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(Lua REQUIRED)
find_package(sol2 CONFIG REQUIRED)
find_package(cpr CONFIG REQUIRED)
find_package(WebP CONFIG REQUIRED)
find_package(NanoSVG CONFIG QUIET)

# A static wxWidgets references NanoSVG, but its link list puts libnanosvg.a before the wx
# archives, so GNU ld drops it. Whole-archive the files themselves (the imported targets
# would clash with the plain nanosvgrast -> nanosvg dependency). MSVC does not care about order.
function(rme_link_nanosvg target)
	if(NOT TARGET NanoSVG::nanosvgrast)
		return()
	endif()
	if(MSVC)
		target_link_libraries(${target} PRIVATE NanoSVG::nanosvgrast NanoSVG::nanosvg)
	else()
		target_link_libraries(${target} PRIVATE "-Wl,--whole-archive" "$<TARGET_FILE:NanoSVG::nanosvgrast>" "$<TARGET_FILE:NanoSVG::nanosvg>" "-Wl,--no-whole-archive")
	endif()
endfunction()
find_package(Catch2 3 CONFIG REQUIRED)

# nanovg: try vcpkg/Conan first, fallback to ext/nanovg
find_package(nanovg CONFIG QUIET)
if(NOT nanovg_FOUND)
	message(STATUS "nanovg not found via package manager, using ext/nanovg...")
	
	# Build nanovg from ext/nanovg source
	add_library(nanovg_lib STATIC
		${CMAKE_CURRENT_SOURCE_DIR}/ext/nanovg/src/nanovg.c
	)
	target_include_directories(nanovg_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/ext/nanovg/src)
	add_library(nanovg::nanovg ALIAS nanovg_lib)
endif()

include(source/CMakeLists.txt)

set(RME_APPEARANCES_PROTO "${CMAKE_CURRENT_SOURCE_DIR}/source/protobuf/appearances.proto")
protobuf_generate_cpp(RME_PROTO_SRCS RME_PROTO_HDRS "${RME_APPEARANCES_PROTO}")

# Removed WIN32 to enable Console subsystem for persistent debugging logs
add_library(rme_proto STATIC ${RME_PROTO_SRCS} ${RME_PROTO_HDRS})
set_target_properties(rme_proto PROPERTIES CXX_STANDARD 17)
set_target_properties(rme_proto PROPERTIES CXX_STANDARD_REQUIRED ON)
target_include_directories(rme_proto PUBLIC
	${Protobuf_INCLUDE_DIRS}
	${CMAKE_CURRENT_BINARY_DIR}
)
if(TARGET protobuf::libprotobuf)
	target_link_libraries(rme_proto PUBLIC protobuf::libprotobuf)
else()
	target_link_libraries(rme_proto PUBLIC ${Protobuf_LIBRARIES})
endif()

# Every editor source except application.cpp (it holds main()), compiled once and linked into the
# editor and into each full-editor test.
set(RME_APPLICATION_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/source/app/application.cpp")
set(rme_core_SRC ${rme_SRC})
list(REMOVE_ITEM rme_core_SRC "${RME_APPLICATION_SOURCE}")

add_library(rme_core OBJECT ${rme_H} ${rme_core_SRC})
set_target_properties(rme_core PROPERTIES CXX_STANDARD 23)
set_target_properties(rme_core PROPERTIES CXX_STANDARD_REQUIRED ON)
target_compile_definitions(rme_core PUBLIC WXWIN_COMPATIBILITY_3_3 NANOVG_GL3)
target_precompile_headers(rme_core PRIVATE source/app/main.h)
target_link_libraries(rme_core PUBLIC rme_proto)
# Defines NANOVG_GL3_IMPLEMENTATION, which must not leak into a unity batch
set_source_files_properties(source/util/nanovg_canvas.cpp PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON)
if(MSVC AND CMAKE_GENERATOR MATCHES "Visual Studio")
	target_compile_options(rme_core PRIVATE /MP)
endif()
if(MSVC AND CMAKE_UNITY_BUILD)
	target_compile_options(rme_core PRIVATE /bigobj)
endif()

# Link against wxWidgets (works with both vcpkg and Conan)
if(TARGET wxWidgets::wxWidgets)
	# Conan provides a single wxWidgets::wxWidgets target
	target_link_libraries(rme_core PUBLIC wxWidgets::wxWidgets)
else()
	# vcpkg/system provides wxWidgets_LIBRARIES variable
	target_link_libraries(rme_core PUBLIC ${wxWidgets_LIBRARIES})
endif()

# Include directories (for legacy find modules)
target_include_directories(rme_core PUBLIC
	${Boost_INCLUDE_DIRS}
	${OPENGL_INCLUDE_DIR}
	${ZLIB_INCLUDE_DIR}
	${Protobuf_INCLUDE_DIRS}
	${LIBLZMA_INCLUDE_DIRS}
	${CMAKE_CURRENT_BINARY_DIR}
	${LUA_INCLUDE_DIR}
	${CMAKE_CURRENT_SOURCE_DIR}/source
)

# Link other libraries (works with both vcpkg targets and Conan targets)
if(TARGET Boost::boost)
	target_link_libraries(rme_core PUBLIC Boost::boost Boost::thread Boost::system)
else()
	target_link_libraries(rme_core PUBLIC ${Boost_LIBRARIES})
endif()

if(TARGET ZLIB::ZLIB)
	target_link_libraries(rme_core PUBLIC ZLIB::ZLIB)
else()
	target_link_libraries(rme_core PUBLIC ${ZLIB_LIBRARIES})
endif()

if(TARGET protobuf::libprotobuf)
	target_link_libraries(rme_core PUBLIC protobuf::libprotobuf)
else()
	target_link_libraries(rme_core PUBLIC ${Protobuf_LIBRARIES})
endif()

if(TARGET LibLZMA::LibLZMA)
	target_link_libraries(rme_core PUBLIC LibLZMA::LibLZMA)
else()
	target_link_libraries(rme_core PUBLIC ${LIBLZMA_LIBRARIES})
endif()

target_link_libraries(rme_core PUBLIC
	${OPENGL_LIBRARIES}
	glad::glad
	glm::glm
	nanovg::nanovg
	spdlog::spdlog
	tomlplusplus::tomlplusplus
	nlohmann_json::nlohmann_json
	sol2::sol2
	cpr::cpr
	WebP::webp
	${LUA_LIBRARIES}
)

# wxGLCanvas uses EGL on Wayland (rendering/core/shared_geometry.cpp asks it for the context)
if(UNIX AND NOT APPLE)
	find_library(RME_EGL_LIBRARY EGL REQUIRED)
	target_link_libraries(rme_core PUBLIC ${RME_EGL_LIBRARY})
endif()

# Console subsystem on Windows, for persistent debugging logs
add_executable(rme "${RME_APPLICATION_SOURCE}")
set_target_properties(rme PROPERTIES CXX_STANDARD 23)
set_target_properties(rme PROPERTIES CXX_STANDARD_REQUIRED ON)
target_precompile_headers(rme PRIVATE source/app/main.h)
target_link_libraries(rme PRIVATE rme_core)
rme_link_nanosvg(rme)

# Assets and data beside the program. With RME_LINK_DATA, data/ is a link to the repository's folder, so
# tilesets saved in a development build are not overwritten by the next build.
option(RME_LINK_DATA "Link data/ beside the program instead of copying it (single-config generators)" OFF)
add_custom_command(TARGET rme POST_BUILD
	COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different
	"${CMAKE_CURRENT_SOURCE_DIR}/source/assets"
	"$<TARGET_FILE_DIR:rme>/assets"
	COMMENT "Copying assets to output directory..."
)
set(RME_DATA_LINK "${CMAKE_CURRENT_BINARY_DIR}/data")
if(RME_LINK_DATA)
	get_property(RME_MULTI_CONFIG GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
	if(RME_MULTI_CONFIG)
		message(FATAL_ERROR "RME_LINK_DATA needs a single-config generator.")
	endif()
	if(NOT IS_SYMLINK "${RME_DATA_LINK}")
		if(EXISTS "${RME_DATA_LINK}")
			message(FATAL_ERROR "${RME_DATA_LINK} is a copied folder. Move it away to use RME_LINK_DATA.")
		endif()
		file(CREATE_LINK "${CMAKE_CURRENT_SOURCE_DIR}/data" "${RME_DATA_LINK}" SYMBOLIC)
	endif()
else()
	if(IS_SYMLINK "${RME_DATA_LINK}")
		file(REMOVE "${RME_DATA_LINK}")
	endif()
	add_custom_command(TARGET rme POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different
		"${CMAKE_CURRENT_SOURCE_DIR}/data"
		"$<TARGET_FILE_DIR:rme>/data"
		COMMENT "Copying data to output directory..."
	)
endif()

set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT "rme")

# --- Shared setup for unit tests that need the whole editor (tiles, items, brushes) ---
# The test file provides the wxGetApp()/Application::Unload stubs, because application.cpp is not linked.
function(rme_add_full_editor_test target)
	add_executable(${target} ${ARGN})
	set_target_properties(${target} PROPERTIES CXX_STANDARD 23)
	set_target_properties(${target} PROPERTIES CXX_STANDARD_REQUIRED ON)
	target_precompile_headers(${target} PRIVATE source/app/main.h)
	target_link_libraries(${target} PRIVATE rme_core)
	rme_link_nanosvg(${target})
endfunction()

# --- Shared registration for standalone Catch2 suites that only need the source tree ---
function(rme_add_catch2_test target)
	add_executable(${target} ${ARGN})
	set_target_properties(${target} PROPERTIES CXX_STANDARD 23)
	set_target_properties(${target} PROPERTIES CXX_STANDARD_REQUIRED ON)
	target_link_libraries(${target} PRIVATE Catch2::Catch2WithMain)
	target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/source)
	add_test(NAME ${target} COMMAND ${target})
endfunction()

# --- Unit test for universal rotator ---
rme_add_full_editor_test(test_universal_rotator tests/test_universal_rotator.cpp)

# --- Unit tests for the magic wand plan and item-level selection (real tiles, items and brushes) ---
rme_add_full_editor_test(test_magic_wand_plan tests/test_magic_wand_plan.cpp)
target_link_libraries(test_magic_wand_plan PRIVATE Catch2::Catch2WithMain)

enable_testing()
add_test(NAME test_universal_rotator COMMAND test_universal_rotator)
add_test(NAME test_magic_wand_plan COMMAND test_magic_wand_plan)

# --- Unit test for subtype pattern mapping ---
rme_add_catch2_test(test_subtype_pattern tests/test_subtype_pattern.cpp)

# --- Unit tests for the text encoding and the liquid numbers of a map ---
rme_add_catch2_test(test_map_text tests/test_map_text.cpp source/game/map_text.cpp)
rme_add_catch2_test(test_liquids tests/test_liquids.cpp source/game/liquids.cpp)

# --- Unit test for tile stack row mapping (Tile Properties item list) ---
rme_add_catch2_test(test_tile_stack_rows tests/test_tile_stack_rows.cpp)

# --- Unit test for lasso polygon/tile geometry ---
rme_add_catch2_test(test_lasso_geometry tests/test_lasso_geometry.cpp)

# --- Unit tests for the frame around a marked tile ---
rme_add_catch2_test(test_place_mark tests/test_place_mark.cpp)

# --- Unit tests for the tile in the middle of the view ---
rme_add_catch2_test(test_map_view_middle tests/test_map_view_middle.cpp source/rendering/core/map_view_math.cpp)

# --- Unit test for lasso gesture state machine ---
rme_add_catch2_test(test_lasso_gesture tests/test_lasso_gesture.cpp)
rme_add_catch2_test(test_palette_tooltip_model tests/test_palette_tooltip_model.cpp source/palette/controls/brush_tooltip_model.cpp)
rme_add_catch2_test(test_tooltip_layout tests/test_tooltip_layout.cpp source/rendering/ui/tooltip_layout.cpp)
rme_add_catch2_test(test_composite_bounds tests/test_composite_bounds.cpp)

# --- Unit test for box/lasso selection floor scope ---
rme_add_catch2_test(test_selection_floor_scope tests/test_selection_floor_scope.cpp)

# --- Unit test for collection tileset save plan and ordering ---
rme_add_catch2_test(test_collection_save_plan tests/test_collection_save_plan.cpp)

# --- Unit test for the shared tile context menu model (map canvas and Tile Properties) ---
rme_add_catch2_test(test_tile_context_menu tests/test_tile_context_menu.cpp)

# --- Unit test for the item-scoped context menu model (Tile Properties list) ---
rme_add_catch2_test(test_item_context_menu tests/test_item_context_menu.cpp)

# --- Unit test for minimap dirty rect bounds ---
rme_add_catch2_test(test_minimap_rect tests/test_minimap_rect.cpp)

# --- Unit test for pixel-perfect picking of multi-tile grounds ---
rme_add_catch2_test(test_selection_multitile_ground tests/test_selection_multitile_ground.cpp)

# --- Unit test for the magic wand flood fill and border ring ---
rme_add_catch2_test(test_magic_wand tests/test_magic_wand.cpp)

# --- Unit test for outfit walk animation frames ---
rme_add_catch2_test(test_walk_animation tests/test_walk_animation.cpp)

# --- Unit tests for the shared creature animation rules: map, In-Game Preview and UI (#1194) ---
rme_add_catch2_test(test_creature_animation tests/test_creature_animation.cpp)

# --- Unit test for Autoborder UI state, preview preconditions, and labels ---
rme_add_catch2_test(test_autoborder_state tests/test_autoborder_state.cpp)

# --- Unit test for the load-warnings.log block formatter ---
rme_add_catch2_test(test_load_warnings_log tests/test_load_warnings_log.cpp source/util/load_warnings_log.cpp)

# --- Unit test for the per-chunk tile mask (Show Light Strength overlay) ---
rme_add_catch2_test(test_chunk_tile_mask tests/test_chunk_tile_mask.cpp)

# --- Unit tests for the colours and borders of zones and refresh tiles ---
rme_add_catch2_test(test_zone_overlay_rules tests/test_zone_overlay_rules.cpp)

# --- Unit test for the copy position formats and the position paste parser ---
rme_add_catch2_test(test_position_format tests/test_position_format.cpp source/map/position_format.cpp)

# --- Unit test for map version mismatch loading decisions ---
rme_add_catch2_test(test_map_load_decision tests/test_map_load_decision.cpp)

# --- Unit test for notebook tab close decisions ---
rme_add_catch2_test(test_tab_close_decision tests/test_tab_close_decision.cpp)

# --- Unit test for theme WCAG contrast button text selection ---
rme_add_catch2_test(test_theme_contrast tests/test_theme_contrast.cpp)

# --- Unit test for mismatch dialog presentation formatting ---
rme_add_catch2_test(test_client_mismatch_presentation tests/test_client_mismatch_presentation.cpp)

# --- Unit test for non-destructive switch client preflight evaluation ---
rme_add_catch2_test(test_switch_client_preflight tests/test_switch_client_preflight.cpp)
rme_add_catch2_test(test_blocking_overlay tests/test_blocking_overlay.cpp)

# --- Unit test for creature brush placement rules ---
rme_add_catch2_test(test_creature_placement tests/test_creature_placement.cpp)

# --- Unit test for the missing ground overlay rule ---
rme_add_catch2_test(test_missing_ground tests/test_missing_ground.cpp)

# --- Unit tests for SpriteBatch chunking and MDI command-ring state ---
rme_add_catch2_test(test_sprite_batch_sync tests/test_sprite_batch_sync.cpp)

# --- Full-map tests for Search -> Find Missing Grounds ---
rme_add_full_editor_test(test_search_missing_ground tests/test_search_missing_ground.cpp)
target_link_libraries(test_search_missing_ground PRIVATE Catch2::Catch2WithMain)
add_test(NAME test_search_missing_ground COMMAND test_search_missing_ground)

# --- Unit tests for Client Config pure asset resolver and validation ---
rme_add_catch2_test(test_client_asset_resolver tests/test_client_asset_resolver.cpp source/app/client_config/client_asset_resolver.cpp)

# --- Unit tests for 3-TOML saved_clients store and legacy config migration ---
rme_add_catch2_test(
	test_saved_clients_store
	tests/test_saved_clients_store.cpp
	source/app/client_config/saved_clients_store.cpp
	source/app/client_config/client_asset_resolver.cpp
)
target_link_libraries(test_saved_clients_store PRIVATE tomlplusplus::tomlplusplus)
target_compile_definitions(test_saved_clients_store PRIVATE RME_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")

# --- Unit tests for finding the TFS-RUST server folder of a map and its item changes ---
rme_add_catch2_test(test_tfs_rust_data tests/test_tfs_rust_data.cpp source/io/tfs_rust_data.cpp)

# --- Unit tests for reading the Lua files of a TFS-RUST server as text ---
rme_add_catch2_test(test_lua_reader tests/test_lua_reader.cpp source/quest/lua_reader.cpp)
rme_add_catch2_test(test_lua_statements tests/test_lua_statements.cpp source/quest/lua_statements.cpp source/quest/lua_reader.cpp)

# --- Unit tests for the list of files a TFS-RUST server reads ---
rme_add_catch2_test(
	test_server_files
	tests/test_server_files.cpp
	source/quest/server_files.cpp
	source/quest/whole_file.cpp
	source/quest/lua_reader.cpp
	source/io/tfs_rust_data.cpp
)

# --- Unit tests for the parts of the quest window; "[real]" needs a server folder in RME_TFS_DATA (docs/editor/reading-server-files.md) ---
set(RME_QUEST_SOURCES
	source/quest/answer_titles.cpp
	source/quest/log_text.cpp
	source/quest/lua_code.cpp
	source/quest/lua_reader.cpp
	source/quest/lua_statements.cpp
	source/quest/npc_answer.cpp
	source/quest/npc_dialogue.cpp
	source/quest/npc_links.cpp
	source/quest/played_log.cpp
	source/quest/quest_alike.cpp
	source/quest/quest_checks.cpp
	source/quest/quest_draft.cpp
	source/quest/quest_draft_checks.cpp
	source/quest/quest_edits.cpp
	source/quest/quest_file.cpp
	source/quest/quest_file_set.cpp
	source/quest/quest_file_steps.cpp
	source/quest/quest_file_words.cpp
	source/quest/quest_file_writer.cpp
	source/quest/quest_flow.cpp
	source/quest/quest_form.cpp
	source/quest/quest_graph.cpp
	source/quest/quest_loader.cpp
	source/quest/quest_missions.cpp
	source/quest/quest_moves.cpp
	source/quest/quest_place_checks.cpp
	source/quest/quest_play.cpp
	source/quest/quest_scripts.cpp
	source/quest/quest_talk.cpp
	source/quest/quest_values.cpp
	source/quest/quest_walk.cpp
	source/quest/quest_words.cpp
	source/quest/script_condition.cpp
	source/quest/script_log_words.cpp
	source/quest/script_logs.cpp
	source/quest/server_files.cpp
	source/quest/server_lists.cpp
	source/quest/server_outfits.cpp
	source/quest/whole_file.cpp
	source/quest/worn_items.cpp
	source/ext/pugixml.cpp
	source/io/tfs_rust_data.cpp
	source/item_definitions/formats/ron/ron_item_catalog.cpp
)
function(rme_add_quest_test target)
	rme_add_catch2_test(${target} tests/${target}.cpp ${RME_QUEST_SOURCES})
	target_include_directories(${target} PRIVATE tests)
endfunction()
rme_add_quest_test(test_answer_titles)
rme_add_quest_test(test_log_text)
rme_add_quest_test(test_npc_answer)
rme_add_quest_test(test_npc_dialogue)
rme_add_quest_test(test_played_log)
rme_add_quest_test(test_quest_checks)
rme_add_quest_test(test_quest_draft)
rme_add_quest_test(test_quest_draft_checks)
rme_add_quest_test(test_quest_edits)
rme_add_quest_test(test_quest_file)
rme_add_quest_test(test_quest_file_set)
rme_add_quest_test(test_quest_file_store)
target_sources(test_quest_file_store PRIVATE source/quest/quest_file_store.cpp source/editor/persistence/save_guard.cpp source/editor/persistence/crash_marker.cpp)
rme_add_quest_test(test_quest_file_writer)
rme_add_quest_test(test_quest_talk)
rme_add_quest_test(test_quest_flow)
rme_add_quest_test(test_quest_form)
rme_add_quest_test(test_quest_graph)
rme_add_quest_test(test_quest_loader)
rme_add_quest_test(test_quest_missions)
rme_add_quest_test(test_quest_names)
target_sources(test_quest_names PRIVATE source/quest/quest_names.cpp source/editor/persistence/save_guard.cpp)
target_link_libraries(test_quest_names PRIVATE nlohmann_json::nlohmann_json)
rme_add_quest_test(test_quest_place_checks)
rme_add_quest_test(test_quest_play)
rme_add_quest_test(test_quest_scripts)
rme_add_quest_test(test_quest_values)
rme_add_quest_test(test_quest_walk)
rme_add_quest_test(test_quest_words)
rme_add_quest_test(test_script_logs)
rme_add_quest_test(test_server_outfits)
rme_add_quest_test(test_worn_items)
foreach(target test_npc_dialogue test_quest_scripts)
	add_test(NAME ${target}_real COMMAND ${target} "[real]")
	set_tests_properties(${target}_real PROPERTIES SKIP_RETURN_CODE 4)
endforeach()

# --- Unit tests for the size of a house in the file of a TFS-RUST map ---
rme_add_catch2_test(test_house_size tests/test_house_size.cpp)

# --- Unit tests for Preferences model and overlay defaults ---
rme_add_catch2_test(test_preferences_model tests/test_preferences_model.cpp source/app/preferences/preferences_model.cpp)

# --- Unit tests for StartupInfoPanel wrapping vs ellipsizing policy ---
rme_add_catch2_test(test_startup_value_fit tests/test_startup_value_fit.cpp)

# --- Unit tests for Welcome Screen recent store, display formatting, and client matching ---
rme_add_catch2_test(test_startup_presentation tests/test_startup_presentation.cpp)

# --- Unit test for ClientVersion catalog lookups, MapVersionChanger, and MapProperties selection ---
rme_add_catch2_test(test_client_version_selector tests/test_client_version_selector.cpp source/app/client_config/client_version_selector.cpp)

# --- Unit tests for fitting composed sprites into UI slots (#1174) ---
rme_add_catch2_test(test_sprite_fit tests/test_sprite_fit.cpp)

# --- Unit tests for animated UI tiles: repaint timing and per-frame texture keys (#1174) ---
rme_add_catch2_test(test_ui_tile_animation tests/test_ui_tile_animation.cpp)

# --- Unit tests for the shared UI frame cache: LRU order and byte budget (#1174) ---
rme_add_catch2_test(test_sprite_frame_cache tests/test_sprite_frame_cache.cpp source/ui/icons/sprite_frame_cache.cpp)

# --- Unit tests for straight-alpha pixel blending in UI compositions (#1174) ---
rme_add_catch2_test(test_rgba_blend tests/test_rgba_blend.cpp)

# --- Unit tests for NanoVGCanvas scroll clamping and hover resync after scrolling (#1174) ---
rme_add_catch2_test(test_canvas_scroll tests/test_canvas_scroll.cpp)

# --- Unit test for the NanoVG image cache (LRU, missing images, failed allocations) ---
rme_add_catch2_test(test_lru_image_cache tests/test_lru_image_cache.cpp)

# --- Unit tests for the outfit composition rules: addons, layers, frames, bounds (#1174) ---
rme_add_catch2_test(test_outfit_layers tests/test_outfit_layers.cpp)

# --- Unit tests for container card slots in search results: overflow and hit-testing (#1174) ---
rme_add_catch2_test(test_container_card_slots tests/test_container_card_slots.cpp)

# --- Unit tests for item decay attribute parsing and chain state resolution ---
rme_add_catch2_test(test_item_decay tests/test_item_decay.cpp source/item_definitions/core/item_decay.cpp)

# --- Unit tests for reading the TFS-RUST item catalog and its version changes ---
rme_add_catch2_test(test_ron_item_catalog tests/test_ron_item_catalog.cpp source/item_definitions/formats/ron/ron_item_catalog.cpp)

# --- Unit tests for turning a row of items.ron into a row of the editor ---
rme_add_catch2_test(
	test_ron_item_rows
	tests/test_ron_item_rows.cpp
	source/item_definitions/core/item_decay.cpp
	source/item_definitions/formats/ron/ron_item_catalog.cpp
	source/item_definitions/formats/ron/ron_item_rows.cpp
)

# --- Unit test for pure border ground-variant placement decisions ---
rme_add_catch2_test(test_ground_border_placement tests/test_ground_border_placement.cpp)

# --- Unit test for pure OTBM tile item placement decisions ---
rme_add_catch2_test(test_otbm_tile_item_placement tests/test_otbm_tile_item_placement.cpp)

# --- Full-editor roundtrip tests for ground-group borders, ground_equivalent, and OTBM reload ---
rme_add_full_editor_test(test_ground_border_roundtrip tests/test_ground_border_roundtrip.cpp)
target_link_libraries(test_ground_border_roundtrip PRIVATE Catch2::Catch2WithMain)
target_compile_definitions(test_ground_border_roundtrip PRIVATE RME_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
add_test(NAME test_ground_border_roundtrip COMMAND test_ground_border_roundtrip)

# --- Unit tests for OTClient-faithful creature name, health bar, and spawn timer layout ---
rme_add_catch2_test(test_creature_label_layout tests/test_creature_label_layout.cpp)

# --- Full-editor tests for bulk spawn radius and monster spawn timer operations (including undo/redo) ---
rme_add_full_editor_test(test_bulk_spawn_operations tests/test_bulk_spawn_operations.cpp)
target_link_libraries(test_bulk_spawn_operations PRIVATE Catch2::Catch2WithMain)
add_test(NAME test_bulk_spawn_operations COMMAND test_bulk_spawn_operations)

# --- Unit test for the rules that refuse or question a save, and for the crash markers ---
rme_add_catch2_test(
	test_save_guard
	tests/test_save_guard.cpp
	source/editor/persistence/save_guard.cpp
	source/editor/persistence/crash_marker.cpp
)

# --- Full-editor tests for write errors such as a full disk ---
rme_add_full_editor_test(test_disk_write_errors tests/test_disk_write_errors.cpp)
target_link_libraries(test_disk_write_errors PRIVATE Catch2::Catch2WithMain)
add_test(NAME test_disk_write_errors COMMAND test_disk_write_errors)

# --- Full-editor tests for saving through EditorPersistence and MapBackupService ---
rme_add_full_editor_test(test_editor_save tests/test_editor_save.cpp)
target_link_libraries(test_editor_save PRIVATE Catch2::Catch2WithMain)
add_test(NAME test_editor_save COMMAND test_editor_save)

# --- Full-editor tests for dialogs in a program without an application ---
rme_add_full_editor_test(test_no_application tests/test_no_application.cpp)
target_link_libraries(test_no_application PRIVATE Catch2::Catch2WithMain)
add_test(NAME test_no_application COMMAND test_no_application)

# --- Full-editor tests for loading a client whose items come from items.ron ---
rme_add_full_editor_test(test_dat_ron_catalog tests/test_dat_ron_catalog.cpp)
target_link_libraries(test_dat_ron_catalog PRIVATE Catch2::Catch2WithMain)
target_compile_definitions(test_dat_ron_catalog PRIVATE RME_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
add_test(NAME test_dat_ron_catalog COMMAND test_dat_ron_catalog)

# --- Full-editor tests that every edit without undo marks the map as changed ---
rme_add_full_editor_test(test_map_changed tests/test_map_changed.cpp)
target_link_libraries(test_map_changed PRIVATE Catch2::Catch2WithMain)
add_test(NAME test_map_changed COMMAND test_map_changed)

# --- Full-editor tests for the NPCs, chests and doors on a map that belong to quests ---
rme_add_full_editor_test(test_map_quest_places tests/test_map_quest_places.cpp)
target_link_libraries(test_map_quest_places PRIVATE Catch2::Catch2WithMain)
add_test(NAME test_map_quest_places COMMAND test_map_quest_places)

# --- The quests of a real server; writes build-arch/quest-report (docs/editor/reading-server-files.md) ---
rme_add_full_editor_test(test_quest_real tests/test_quest_real.cpp)
target_include_directories(test_quest_real PRIVATE tests)
target_link_libraries(test_quest_real PRIVATE Catch2::Catch2WithMain)
target_compile_definitions(
	test_quest_real PRIVATE RME_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}" RME_BUILD_DIR="${CMAKE_BINARY_DIR}"
)
add_test(NAME test_quest_real COMMAND test_quest_real "[real]")
set_tests_properties(test_quest_real PROPERTIES SKIP_RETURN_CODE 4)

# --- Unit tests for system-wide standard font decision logic ---
rme_add_catch2_test(test_theme_font tests/test_theme_font.cpp)

# --- Compare program for maps, spawns and houses; shares no code with the editor (docs/build/map-diff.md) ---
set(RME_MAP_DIFF_SOURCES
	tools/map_diff/difference.cpp
	tools/map_diff/map_xml_meaning.cpp
	tools/map_diff/otbm_meaning.cpp
)
add_executable(map_diff tools/map_diff/main.cpp ${RME_MAP_DIFF_SOURCES})
set_target_properties(map_diff PROPERTIES CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON)
target_include_directories(map_diff PRIVATE source)
rme_add_catch2_test(test_map_diff tests/test_map_diff.cpp ${RME_MAP_DIFF_SOURCES})
target_include_directories(test_map_diff PRIVATE tests tools)

# --- Full-editor tests that the items of a TFS-RUST map come back as they were ---
rme_add_full_editor_test(test_tfs_rust_items tests/test_tfs_rust_items.cpp ${RME_MAP_DIFF_SOURCES})
target_include_directories(test_tfs_rust_items PRIVATE tests tools)
target_link_libraries(test_tfs_rust_items PRIVATE Catch2::Catch2WithMain)
add_test(NAME test_tfs_rust_items COMMAND test_tfs_rust_items)

# --- Full-editor tests that no edit throws away the values of an item or tile ---
rme_add_full_editor_test(test_edit_keeps_values tests/test_edit_keeps_values.cpp ${RME_MAP_DIFF_SOURCES})
target_include_directories(test_edit_keeps_values PRIVATE tests tools)
target_link_libraries(test_edit_keeps_values PRIVATE Catch2::Catch2WithMain)
target_compile_definitions(test_edit_keeps_values PRIVATE RME_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
add_test(NAME test_edit_keeps_values COMMAND test_edit_keeps_values)

# --- Unit tests for reading and writing the spawn file of a TFS-RUST map ---
rme_add_catch2_test(test_spawn_home_xml tests/test_spawn_home_xml.cpp source/io/spawn_home_xml.cpp source/ext/pugixml.cpp)
target_include_directories(test_spawn_home_xml PRIVATE tests)

# --- Unit test for the name shown at a spawn of a TFS-RUST map ---
rme_add_catch2_test(test_spawn_label tests/test_spawn_label.cpp source/game/spawn_entry.cpp)

# --- Full-editor tests that the spawns of a TFS-RUST map keep their creatures and its houses their data ---
rme_add_full_editor_test(test_spawn_homes tests/test_spawn_homes.cpp ${RME_MAP_DIFF_SOURCES})
target_include_directories(test_spawn_homes PRIVATE tests tools)
target_link_libraries(test_spawn_homes PRIVATE Catch2::Catch2WithMain)
add_test(NAME test_spawn_homes COMMAND test_spawn_homes)

rme_add_full_editor_test(test_spawn_home_edits tests/test_spawn_home_edits.cpp)
target_link_libraries(test_spawn_home_edits PRIVATE Catch2::Catch2WithMain)
add_test(NAME test_spawn_home_edits COMMAND test_spawn_home_edits)

# --- The gate: a TFS-RUST map comes back whole. The second run needs real files (docs/map/tfs-rust-maps.md) ---
rme_add_full_editor_test(test_tfs_rust_roundtrip tests/test_tfs_rust_roundtrip.cpp ${RME_MAP_DIFF_SOURCES})
target_include_directories(test_tfs_rust_roundtrip PRIVATE tests tools)
target_link_libraries(test_tfs_rust_roundtrip PRIVATE Catch2::Catch2WithMain)
target_compile_definitions(test_tfs_rust_roundtrip PRIVATE RME_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
add_test(NAME test_tfs_rust_roundtrip COMMAND test_tfs_rust_roundtrip "~[real]")
add_test(NAME test_tfs_rust_real_maps COMMAND test_tfs_rust_roundtrip "[real]")
set_tests_properties(test_tfs_rust_real_maps PROPERTIES SKIP_RETURN_CODE 4)
