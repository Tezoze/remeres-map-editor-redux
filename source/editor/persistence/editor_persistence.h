#ifndef RME_EDITOR_PERSISTENCE_H
#define RME_EDITOR_PERSISTENCE_H

#include "app/rme_forward_declarations.h"
#include "editor/persistence/map_load_options.h"
#include "io/iomap.h"
#include "util/common.h"
#include <wx/string.h>
#include <exception>
#include <filesystem>
#include <map>
#include <optional>
#include <unordered_map>
#include <vector>

class Editor;
class Map;
class Spawn;

/// Thrown when the user decides against opening a map.
class MapLoadCancelled : public std::exception {};

class EditorPersistence {
public:
	static bool saveMap(Editor& editor, FileName filename, bool showdialog);
	static void loadMap(Editor& editor, const FileName& filename, const MapLoadOptions& load_options = {});
	static bool importMap(
		Editor& editor,
		FileName filename,
		int import_x_offset,
		int import_y_offset,
		ImportType house_import_type,
		ImportType spawn_import_type,
		bool showdialog
	);
	static bool importMiniMap(Editor& editor, FileName filename, int import, int import_x_offset, int import_y_offset, int import_z_offset);

	// Every file a save replaces or removes, the map itself first.
	static std::vector<std::filesystem::path> filesOfSave(const Map& map, const FileName& map_file);

	// The house file of a map without extension and folder: the server and other editors look for different names.
	[[nodiscard]] static std::string houseFileName(const Map& map, const std::string& stem);

	// Names the companion files of a map after its new file name.
	static void nameCompanions(Map& map, const std::string& stem);

	struct CompanionNames {
		wxString house;
		wxString spawn;
		wxString monster;
		wxString npc;
		wxString waypoint;
		wxString zone;
	};

	// Takes the names from a window. One that the user left as it was shown keeps its bytes.
	static void setCompanionNames(Map& map, const CompanionNames& typed, MapVersionID otbm);

private:
    static void alignForceLoadedMapVersion(Map& map, std::optional<MapVersionID> reference_otbm, int active_protocol, uint32_t active_items_major);
	static void importTowns(Editor& editor, Map& imported_map, const Position& offset, ImportType house_import_type, std::unordered_map<uint32_t, uint32_t>& town_id_map);
	static void importHouses(Editor& editor, Map& imported_map, const Position& offset, ImportType house_import_type, const std::unordered_map<uint32_t, uint32_t>& town_id_map, std::unordered_map<uint32_t, uint32_t>& house_id_map);
	static void importSpawns(Editor& editor, Map& imported_map, const Position& offset, ImportType spawn_import_type, std::map<Position, std::unique_ptr<Spawn>>& spawn_map);
};

#endif
