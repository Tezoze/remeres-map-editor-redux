//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "app/main.h"

#include "app/client_config/client_version_selector.h"
#include "app/managers/version_manager.h"
#include "app/settings.h"
#include "editor/action.h"
#include "editor/action_queue.h"
#include "editor/editor.h"
#include "editor/persistence/crash_marker.h"
#include "editor/persistence/editor_persistence.h"
#include "editor/persistence/map_backup_service.h"
#include "editor/persistence/map_import_decision.h"
#include "editor/persistence/map_load_decision.h"
#include "editor/persistence/save_guard.h"
#include "editor/selection.h"
#include "io/iomap.h"
#include "io/map_xml_io.h"
#include "io/spawn_home_xml.h"
#include "io/tfs_rust_data.h"
#include "lua/lua_script_manager.h"
#include "map/map.h"
#include "ui/dialog_util.h"
#include "ui/gui.h"
#include "util/file_system.h"

#include <spdlog/spdlog.h>
#include <algorithm>
#include <filesystem>
#include <format>
#include <fstream>
#include <optional>
#include <span>
#include <string_view>
#include <system_error>
#include <unordered_map>

std::vector<std::filesystem::path> EditorPersistence::filesOfSave(const Map& map, const FileName& map_file) {
	std::vector<std::filesystem::path> files{map_file.GetFullPath().ToStdWstring()};
	const auto add = [&](const std::string& companion, std::string_view suffix) {
		const std::string name = companion.empty() ? map_file.GetName().utf8_string() + std::string(suffix) : companion;
		std::filesystem::path file = MapXMLIO::companionPath(map_file, name);
		// Two companions may have the same name.
		if (std::ranges::find(files, file) == files.end()) {
			files.push_back(std::move(file));
		}
	};
	// Without a name, zones and waypoints get a file only when there is something to write.
	const auto addOptional = [&](const std::string& companion, std::string_view suffix, bool writes_file) {
		if (!companion.empty() || writes_file) {
			add(companion, suffix);
		}
	};
	add(map.getHouseFilename(), "-house.xml");
	if (map.getVersion().otbm == MAP_OTBM_5) {
		add(map.getMonsterFilename(), "-monster.xml");
		add(map.getNpcFilename(), "-npc.xml");
		addOptional(map.getZoneFilename(), "-zones.xml", !map.zones.empty());
	} else {
		add(map.getSpawnFilename(), "-spawn.xml");
	}
	// A waypoints file beside a server map is not ours.
	if (!map.isTfsRust()) {
		const auto format = IOMapOTBM::waypointStorage(map);
		addOptional(map.getWaypointFilename(), "-waypoint.xml", format != Config::WaypointStorageFormat::OTBM && !map.waypoints.empty());
	}
	return files;
}

namespace {
	// The file a link leads to, also when that does not exist yet. Renaming the link itself would cut it off from its file.
	std::filesystem::path behindLinks(std::filesystem::path path) {
		constexpr int kMostLinks = 40;
		std::error_code ec;
		for (int links = 0; links < kMostLinks && std::filesystem::is_symlink(path, ec); ++links) {
			// The folder may itself be behind a link, and what the link says is relative to the real one.
			const std::filesystem::path folder = std::filesystem::canonical(path.parent_path(), ec);
			const std::filesystem::path next = ec ? std::filesystem::path() : std::filesystem::read_symlink(path, ec);
			if (ec) {
				break;
			}
			path = folder / next;
		}
		return path;
	}

	// A file of a save and what the save set aside to undo it.
	struct SavedFile {
		std::filesystem::path target;
		std::string_view extension;
		// Empty when there was nothing to set aside.
		std::filesystem::path backup{};
		bool is_new = false;
	};

	// <folder>/<name of the target without its extension><ending>
	std::filesystem::path siblingOf(const std::filesystem::path& target, std::string_view ending) {
		std::filesystem::path sibling = target.parent_path() / target.stem();
		sibling += ending;
		return sibling;
	}

	// Whether this path is a file of the save or a backup the save has just made.
	bool belongsToSave(const std::filesystem::path& path, std::span<const SavedFile> files) {
		const wxString name(path.wstring());
		return std::ranges::any_of(files, [&](const SavedFile& file) {
			// A file that the save is about to create can only be recognised by its name.
			if (name.IsSameAs(file.target.wstring(), wxFileName::IsCaseSensitive())) {
				return true;
			}
			std::error_code ec;
			return std::filesystem::equivalent(path, file.target, ec) || std::filesystem::equivalent(path, file.backup, ec);
		});
	}

	// Moves the existing files out of the way. Returns the message for the user when one of them cannot be moved.
	std::optional<std::string> makeBackups(std::span<SavedFile> files) {
		for (SavedFile& file : files) {
			std::error_code ec;
			file.is_new = std::filesystem::symlink_status(file.target, ec).type() == std::filesystem::file_type::not_found;
			// The save fails by itself when a folder has the name of a file.
			if (!std::filesystem::is_regular_file(file.target, ec)) {
				continue;
			}
			const std::filesystem::path backup = siblingOf(file.target, std::format("{}~", file.extension));
			if (belongsToSave(backup, files)) {
				ec = std::make_error_code(std::errc::file_exists);
			} else {
				std::filesystem::remove(backup, ec);
				std::filesystem::rename(file.target, backup, ec);
			}
			if (ec) {
				const std::string target_name = FileSystem::PathToUtf8(file.target);
				const std::string backup_name = FileSystem::PathToUtf8(backup);
				spdlog::error("EditorPersistence: Failed to create backup '{}' -> '{}': {}", target_name, backup_name, ec.message());
				return std::format(
					"Nothing was saved, because the file\n\n{}\n\ncould not be renamed to its backup\n\n{}\n\n"
					"The folder may be read-only, another program may use the file, or another file of this map needs the same backup "
					"name.",
					target_name,
					backup_name
				);
			}
			file.backup = backup;
		}
		return std::nullopt;
	}

	// Returns the backups that could not be put back.
	std::vector<std::string> restoreBackups(std::span<const SavedFile> files) {
		std::vector<std::string> failed;
		for (const SavedFile& file : files) {
			if (file.backup.empty()) {
				continue;
			}
			std::error_code ec;
			std::filesystem::rename(file.backup, file.target, ec);
			if (ec) {
				failed.push_back(FileSystem::PathToUtf8(file.backup));
				spdlog::error("EditorPersistence: Failed to restore backup '{}': {}", failed.back(), ec.message());
			}
		}
		return failed;
	}

	void removeNewFiles(std::span<const SavedFile> files) {
		for (const SavedFile& file : files) {
			if (file.is_new) {
				std::error_code ec;
				std::filesystem::remove(file.target, ec);
			}
		}
	}

	// The map is the first of the files, but the user may have opened it through a link.
	void writeCrashMarker(const std::filesystem::path& map_file, std::span<const SavedFile> files) {
		InterruptedSave save;
		if (!files.front().backup.empty()) {
			save.map = map_file;
		}
		for (const SavedFile& file : files) {
			if (!file.backup.empty()) {
				save.backups.push_back({.backup = file.backup, .target = file.target});
			}
		}
		MapBackupService::WriteCrashMarker(save);
	}

	void showFailedRestores(std::span<const std::string> backups) {
		wxString message = "The save could not be rolled back completely. The previous data is kept in:\n\n";
		for (const std::string& path : backups) {
			message += wxstr(path) + "\n";
		}
		message += "\nRestart the editor to recover those files, or rename them back manually.";
		DialogUtil::PopupDialog("Save failed", message, wxOK | wxICON_ERROR);
	}

	bool confirmOverwrite(std::span<const std::filesystem::path> changed_files) {
		if (changed_files.empty()) {
			return true;
		}
		wxString message = "These files are not as the editor last read or wrote them:\n\n";
		for (const auto& file : changed_files) {
			message += wxstr(FileSystem::PathToUtf8(file)) + "\n";
		}
		message += "\nAnother program may have changed them. Overwrite them with this map?";
		return DialogUtil::ConfirmDialog("Files changed", message, "Overwrite");
	}

	std::string otbmLabel(MapVersionID otbm) {
		return std::format("OTBM {}", static_cast<int>(otbm) + 1);
	}

	bool confirmItemIds(const Map& map) {
		return !map.looks_like_client_ids
			|| DialogUtil::ConfirmDialog(
				"Wrong client?",
				"This map seems to store client ids. Read with this client its items are wrong, and saving would damage it.\n\n"
				"Open anyway?",
				"Open anyway"
			);
	}

	MapImportDecision decideImport(const Map& map, const FileName& file, const MapVersion& file_version) {
		namespace client_config = rme::app::client_config;
		const std::filesystem::path path = file.GetFullPath().ToStdWstring();
		MapImportInput input{
			.target = map.getVersion().dialect,
			.has_server_header = client_config::HasServerMapHeader(
				static_cast<uint32_t>(file_version.otbm),
				file_version.items_major,
				static_cast<uint32_t>(file_version.client)
			),
			.loaded_catalog = g_version.getLoadedItemCatalog(),
		};
		if (const auto data = rme::tfs_rust::FindDataRoot(path)) {
			const auto by_name
				= client_config::SelectServerMapProfileId(ClientVersion::getCandidates(), FileSystem::PathToUtf8(path.stem()));
			const ClientVersion* client = by_name ? ClientVersion::get(*by_name) : g_version.getLoadedVersion();
			input.client_known = by_name.has_value();
			input.file_catalog = client ? client->getItemCatalogSource(*data) : ItemCatalogSource{};
		}
		return DecideMapImport(input);
	}

	// Says why not, or asks when only the user can know.
	bool confirmImport(const Map& map, const FileName& file, const MapVersion& file_version) {
		const std::string name = file.GetFullName().utf8_string();
		std::string refusal;
		switch (decideImport(map, file, file_version)) {
			case MapImportDecision::Import:
				return true;
			case MapImportDecision::Ask:
				return DialogUtil::ConfirmDialog(
					"Import Map",
					wxstr(
						std::format(
							"Does {} use the same items as the open map?\n\n"
							"The file does not say it. When it was made for another client or server, the imported items are wrong.",
							name
						)
					),
					"Import"
				);
			case MapImportDecision::RefuseServerMap:
				refusal = std::format("{} belongs to a TFS-RUST server. Its items would be wrong in this map.", name);
				break;
			case MapImportDecision::RefuseOtherItems:
				refusal = std::format("{} uses another item list than the open map. Its items would be wrong here.", name);
				break;
		}
		DialogUtil::PopupDialog("Map not imported", wxstr(refusal), wxOK | wxICON_ERROR);
		return false;
	}
} // namespace

void EditorPersistence::loadMap(Editor& editor, const FileName& fn, const MapLoadOptions& load_options) {
	MapVersion ver;
	if (!IOMapOTBM::getVersionInfo(fn, ver)) {
		throw std::runtime_error(
			"Could not open file \"" + fn.GetFullPath().utf8_string() + "\".\nThis is not a valid OTBM file or it does not exist."
		);
	}

	const auto loaded_major = static_cast<uint32_t>(g_version.GetCurrentVersion().getOTBVersion().format_version);
    const int loaded_protocol = g_version.GetCurrentVersion().getProtocolID();
    const bool mismatch = !IsClientCompatibleWithMap(loaded_protocol, loaded_major, ver.client, ver.items_major);
    if (mismatch && !load_options.force_client_mismatch) {
        throw std::runtime_error(std::format(
            "Client version mismatch. Expected protocol {} (OTB major {}) but got protocol {} (OTB major {})", ver.client, ver.items_major,
            loaded_protocol, loaded_major
        ));
    }

	// Report the file being opened and its size up front; the loader then
	// reports its own stages (decompression, tile blocks, node types).
	std::error_code size_ec;
	const auto file_bytes = std::filesystem::file_size(std::filesystem::path(fn.GetFullPath().utf8_string()), size_ec);
	wxString load_message = wxstr(std::format("Loading {}", fn.GetFullName().utf8_string()));
	if (!size_ec) {
		load_message = wxstr(
			std::format("Loading {} ({:.1f} MB)", fn.GetFullName().utf8_string(), static_cast<double>(file_bytes) / (1024.0 * 1024.0))
		);
	}
	{
		ScopedLoadingBar loadingBar(load_message);
		if (!editor.map.open(std::string(fn.GetFullPath().utf8_str()))) {
			throw std::runtime_error(
				std::format("Could not open file \"{}\".\n{}", fn.GetFullPath().utf8_string(), editor.map.getError().utf8_string())
			);
		}
	}
	if (!confirmItemIds(editor.map)) {
		throw MapLoadCancelled();
	}
	if (editor.map.isTfsRust() && ver.otbm != editor.map.getVersion().otbm) {
		editor.map.warnings.push_back(
			std::format(
				"This file has the format {}. TFS-RUST maps are always saved as {}{}.",
				otbmLabel(ver.otbm),
				otbmLabel(editor.map.getVersion().otbm),
				editor.map.zones.empty() ? "" : ", without zones"
			)
		);
	}

	if (editor.map.isTfsRust() && editor.map.getCompression() != OtbmCompression::None) {
		editor.map.setCompression(OtbmCompression::None);
		editor.map.warnings.push_back("This file is compressed. TFS-RUST maps are always saved without compression.");
	}

	if (load_options.force_client_mismatch) {
		alignForceLoadedMapVersion(editor.map, load_options.reference_otbm, loaded_protocol, loaded_major);
	}
}

void EditorPersistence::alignForceLoadedMapVersion(
    Map& map, std::optional<MapVersionID> reference_otbm, int active_protocol, uint32_t active_items_major
) {
    const MapVersion file_version = map.getVersion();
    const ForcedLoadVersion resolved = ResolveForcedLoadVersion(file_version.otbm, reference_otbm, active_protocol, active_items_major);

    MapVersion target = file_version;
    target.otbm = resolved.otbm;
    target.client = resolved.protocol;
    target.items_major = resolved.items_major;
    if (!map.convert(target, false) || target.otbm == file_version.otbm) {
        return;
    }

	map.warnings.push_back(
		std::format(
			"Force Load converted this map from {} to {} to match the open map. The file is unchanged until you save.",
			otbmLabel(file_version.otbm),
			otbmLabel(target.otbm)
		)
	);
	if (OtbmConversionDropsZones(file_version.otbm, target.otbm, !map.zones.empty())) {
		map.warnings.push_back(
			std::format(
				"{} does not support zones. Saving this map will permanently remove its zone definitions and tile zone assignments.",
				otbmLabel(target.otbm)
			)
		);
	}
}

std::string EditorPersistence::houseFileName(const Map& map, const std::string& stem) {
	return map.isTfsRust() ? rme::tfs_rust::CompanionNameFor(rme::tfs_rust::Companion::Houses, stem) : stem + "-house.xml";
}

void EditorPersistence::nameCompanions(Map& map, const std::string& stem) {
	using rme::tfs_rust::Companion;
	map.setSpawnFilename(rme::tfs_rust::CompanionNameFor(Companion::Spawns, stem));
	map.setMonsterFilename(stem + "-monster.xml");
	map.setNpcFilename(stem + "-npc.xml");
	map.setHouseFilename(houseFileName(map, stem));
	map.setZoneFilename(stem + "-zones.xml");
	// Without a name there is no waypoints file.
	if (!map.getWaypointFilename().empty()) {
		map.setWaypointFilename(stem + "-waypoint.xml");
	}
	map.unnamed = false;
}

void EditorPersistence::setCompanionNames(Map& map, const CompanionNames& typed, MapVersionID otbm) {
	const wxFileName map_file = wxstr(map.getFilename().empty() ? map.getName() : map.getFilename());
	std::string stem = map_file.GetName().utf8_string();
	if (stem.empty()) {
		stem = "untitled";
	}
	const auto apply
		= [&map](const std::string& current, const wxString& name, const std::string& fallback, void (Map::*set)(const std::string&)) {
			  const std::string text = name.empty() ? fallback : name.utf8_string();
			  if (name != wxstr(current) || text.empty() != current.empty()) {
				  (map.*set)(text);
			  }
		  };

	const bool otbm5 = otbm == MAP_OTBM_5;
	// The server finds these two by the name of the map.
	if (!map.isTfsRust()) {
		apply(map.getHouseFilename(), typed.house, houseFileName(map, stem), &Map::setHouseFilename);
		apply(map.getSpawnFilename(), typed.spawn, otbm5 ? "" : stem + "-spawn.xml", &Map::setSpawnFilename);
	}
	apply(map.getMonsterFilename(), typed.monster, otbm5 ? stem + "-monster.xml" : "", &Map::setMonsterFilename);
	apply(map.getNpcFilename(), typed.npc, otbm5 ? stem + "-npc.xml" : "", &Map::setNpcFilename);
	apply(map.getWaypointFilename(), typed.waypoint, "", &Map::setWaypointFilename);
	apply(map.getZoneFilename(), typed.zone, otbm5 ? stem + "-zones.xml" : "", &Map::setZoneFilename);
}

bool EditorPersistence::saveMap(Editor& editor, FileName filename, bool showdialog) {
	std::string savefile = filename.GetFullPath().mb_str(wxConvUTF8).data();
	bool save_as = false;

	if (savefile.empty()) {
		savefile = editor.map.getFilename();
	} else {
		FileName c1(wxstr(savefile));
		FileName c2(wxstr(editor.map.getFilename()));
		save_as = c1 != c2;
	}

	const FileName map_file(wxstr(savefile));
	if (const auto reason = WhySaveIsRefused(editor.map.companions)) {
		DialogUtil::PopupDialog("Map not saved", wxstr(*reason), wxOK | wxICON_ERROR);
		return false;
	}

	const std::string prev_filename = editor.map.getFilename();
	const std::string prev_name = editor.map.getName();
	const bool prev_unnamed = editor.map.unnamed;
	const bool prev_changed = editor.map.has_changed;
	const std::string prev_spawn = editor.map.getSpawnFilename();
	const std::string prev_monster = editor.map.getMonsterFilename();
	const std::string prev_npc = editor.map.getNpcFilename();
	const std::string prev_house = editor.map.getHouseFilename();
	const std::string prev_zone = editor.map.getZoneFilename();
	const std::string prev_waypoint = editor.map.getWaypointFilename();
	const auto restoreNames = [&] {
		editor.map.filename = prev_filename;
		editor.map.name = prev_name;
		editor.map.setSpawnFilename(prev_spawn);
		editor.map.setMonsterFilename(prev_monster);
		editor.map.setNpcFilename(prev_npc);
		editor.map.setHouseFilename(prev_house);
		editor.map.setZoneFilename(prev_zone);
		editor.map.setWaypointFilename(prev_waypoint);
		// The setters above change both.
		editor.map.unnamed = prev_unnamed;
		editor.map.has_changed = prev_changed;
	};

	// The server looks first for spawns and houses that are named after the map.
	if (editor.map.unnamed || (save_as && editor.map.isTfsRust())) {
		nameCompanions(editor.map, map_file.GetName().utf8_string());
	}

	const std::vector<std::filesystem::path> save_files = filesOfSave(editor.map, map_file);
	// The dialog that chose a new name has already asked about replacing the map itself.
	const auto files_to_check = std::span(save_files).subspan(save_as ? 1 : 0);
	if (!confirmOverwrite(FilesChangedSince(editor.map.file_stamps, files_to_check))) {
		restoreNames();
		return false;
	}

	// Make temporary backups
	std::vector<SavedFile> saved_files;
	for (const auto& file : save_files) {
		saved_files.push_back({.target = behindLinks(file), .extension = saved_files.empty() ? ".otbm" : ".xml"});
	}
	if (const auto problem = makeBackups(saved_files)) {
		const std::vector<std::string> failed_restores = restoreBackups(saved_files);
		if (!failed_restores.empty()) {
			writeCrashMarker(save_files.front(), saved_files);
		}
		DialogUtil::PopupDialog("Map not saved", wxstr(*problem), wxOK | wxICON_ERROR);
		if (!failed_restores.empty()) {
			showFailedRestores(failed_restores);
		}
		restoreNames();
		return false;
	}

	// Save the map
	writeCrashMarker(save_files.front(), saved_files);

	{

		// Set up the Map paths
		wxFileName fn = wxstr(savefile);
		editor.map.filename = fn.GetFullPath().mb_str(wxConvUTF8);
		editor.map.name = fn.GetFullName().mb_str(wxConvUTF8);

		if (showdialog) {
			g_gui.CreateLoadBar("Saving map...", true, "Saving");
		}

		// Perform the actual save
		IOMapOTBM mapsaver(editor.map.getVersion());
		bool success = mapsaver.saveMap(editor.map, fn);
		const bool cancelled = showdialog && g_gui.WasLoadCancelled();
		bool keep_recovery_info = false;

		// Check for errors...
		if (!success) {
			if (cancelled) {
				// Keep the bar up while the partial write is rolled back so the
				// user sees the cancellation being processed instead of a frozen
				// window; it is destroyed below, after the rollback.
				g_gui.SetLoadText("Cancelling...");
			} else if (showdialog) {
				// Error path: the bar has to go before the modal error dialog.
				g_gui.DestroyLoadBar();
			}

			// Restore the temporary backups. A failed restore leaves the target
			// partial and the previous data in the "~" backup, so it must be
			// reported and kept recoverable instead of silently ignored.
			removeNewFiles(saved_files);
			const std::vector<std::string> failed_restores = restoreBackups(saved_files);

			if (!failed_restores.empty()) {
				// Keep the crash marker so the next start offers to recover the
				// previous files, and tell the user where they are right now.
				keep_recovery_info = true;
				showFailedRestores(failed_restores);
			} else if (!cancelled) {
				const wxString cause = mapsaver.getError().empty()
					? wxString("a file could not be written. The disk may be full or the folder read-only.")
					: mapsaver.getError() + ".";
				DialogUtil::PopupDialog("Error", "Could not save: " + cause + " The previous files are back in place.", wxOK);
			}
		}

		if (showdialog) {
			g_gui.DestroyLoadBar();
		}

		// Remove the temporary save runfile, unless the rollback could not
		// restore everything: then it has to survive so the next start can
		// offer to recover the previous files.
		if (!keep_recovery_info) {
			MapBackupService::ClearCrashMarker();
		}

		// If failure, don't run the rest of the function
		if (!success) {
			restoreNames();
			return false;
		}
	}

	const bool keep_backups = !save_as && g_settings.getInteger(Config::ALWAYS_MAKE_BACKUP);
	const std::string date_str = MapBackupService::GenerateTimestampString(false);
	for (const SavedFile& file : saved_files) {
		if (file.backup.empty()) {
			continue;
		}
		std::error_code ec;
		if (keep_backups) {
			std::filesystem::rename(file.backup, siblingOf(file.target, std::format(".{}{}", date_str, file.extension)), ec);
		} else {
			std::filesystem::remove(file.backup, ec);
		}
		if (ec) {
			spdlog::warn("EditorPersistence: Failed to clean up backup '{}': {}", FileSystem::PathToUtf8(file.backup), ec.message());
		}
	}

	// The names again, because the writers fill in empty ones.
	RefreshStamps(editor.map.file_stamps, filesOfSave(editor.map, map_file));
	editor.map.clearChanges();
	return true;
}

void EditorPersistence::importTowns(Editor& editor, Map& imported_map, const Position& offset, ImportType house_import_type, std::unordered_map<uint32_t, uint32_t>& town_id_map) {
	if (house_import_type == IMPORT_DONT) {
		return;
	}

	for (auto tit = imported_map.towns.begin(); tit != imported_map.towns.end();) {
		Town* imported_town = tit->second.get();
		Town* current_town = editor.map.towns.getTown(imported_town->getID());

		Position oldexit = imported_town->getTemplePosition();
		Position newexit = oldexit + offset;

		bool skip = false;
		switch (house_import_type) {
			case IMPORT_MERGE: {
				town_id_map[imported_town->getID()] = imported_town->getID();
				if (current_town) {
					skip = true;
				}
				break;
			}
			case IMPORT_SMART_MERGE: {
				if (current_town) {
					// Compare and insert/merge depending on parameters
					if (current_town->getName() == imported_town->getName() && current_town->getID() == imported_town->getID()) {
						// Just add to map
						town_id_map[imported_town->getID()] = current_town->getID();
						skip = true;
					} else {
						// Conflict! Find a new id and replace old
						uint32_t old_id = imported_town->getID();
						uint32_t new_id = editor.map.towns.getEmptyID();
						imported_town->setID(new_id);
						town_id_map[old_id] = new_id;
					}
				} else {
					town_id_map[imported_town->getID()] = imported_town->getID();
				}
				break;
			}
			case IMPORT_INSERT: {
				// Find a new id and replace old
				uint32_t old_id = imported_town->getID();
				uint32_t new_id = editor.map.towns.getEmptyID();
				imported_town->setID(new_id);
				town_id_map[old_id] = new_id;
				break;
			}
			case IMPORT_DONT: {
				skip = true;
				break;
			}
		}

		if (skip) {
			++tit;
			continue;
		}

		if (newexit.isValid()) {
			imported_town->setTemplePosition(newexit);
			editor.map.getOrCreateTile(newexit)->getLocation()->increaseTownCount();
		}

		uint32_t town_id = imported_town->getID();
		if (!editor.map.towns.addTown(std::move(tit->second))) {
			spdlog::warn("Failed to add town {} during import (duplicate ID)", town_id);
		}

		tit = imported_map.towns.erase(tit);
	}
}

void EditorPersistence::importHouses(Editor& editor, Map& imported_map, const Position& offset, ImportType house_import_type, const std::unordered_map<uint32_t, uint32_t>& town_id_map, std::unordered_map<uint32_t, uint32_t>& house_id_map) {
	if (house_import_type == IMPORT_DONT) {
		return;
	}

	for (auto hit = imported_map.houses.begin(); hit != imported_map.houses.end();) {
		House* imported_house = hit->second.get();
		House* current_house = editor.map.houses.getHouse(imported_house->getID());

		if (auto it = town_id_map.find(imported_house->townid); it != town_id_map.end()) {
			imported_house->townid = it->second;
		} else {
			imported_house->townid = 0;
		}

		const Position oldexit = imported_house->getExit();
		// A house without an exit gets none.
		const Position newexit = oldexit == Position() ? Position() : oldexit + offset;
		// Its tiles come back at their new places when they are imported.
		imported_house->forgetPlaces();

		bool skip = false;
		switch (house_import_type) {
			case IMPORT_MERGE: {
				house_id_map[imported_house->getID()] = imported_house->getID();
				if (current_house) {
					skip = true;
					if (newexit.isValid()) {
						current_house->setExit(&editor.map, newexit);
					}
				}
				break;
			}
			case IMPORT_SMART_MERGE: {
				if (current_house) {
					// Compare and insert/merge depending on parameters
					if (current_house->name == imported_house->name && current_house->townid == imported_house->townid) {
						// Just add to map
						house_id_map[imported_house->getID()] = current_house->getID();
						skip = true;
						if (newexit.isValid()) {
							current_house->setExit(&editor.map, newexit);
						}
					} else {
						// Conflict! Find a new id and replace old
						uint32_t new_id = editor.map.houses.getEmptyID();
						house_id_map[imported_house->getID()] = new_id;
						imported_house->setID(new_id);
					}
				} else {
					house_id_map[imported_house->getID()] = imported_house->getID();
				}
				break;
			}
			case IMPORT_INSERT: {
				// Find a new id and replace old
				uint32_t new_id = editor.map.houses.getEmptyID();
				house_id_map[imported_house->getID()] = new_id;
				imported_house->setID(new_id);
				break;
			}
			default:
				break;
		}

		if (skip) {
			++hit;
			continue;
		}

		if (newexit.isValid()) {
			imported_house->setExit(&editor.map, newexit);
		}
		uint32_t house_id = imported_house->getID();
		// Its row in the other file means nothing here.
		imported_house->file_id = 0;
		if (!editor.map.houses.addHouse(std::move(hit->second))) {
			spdlog::warn("Failed to add house {} during import (duplicate ID)", house_id);
		}

		hit = imported_map.houses.erase(hit);
	}
}

void EditorPersistence::importSpawns(Editor& editor, Map& imported_map, const Position& offset, ImportType spawn_import_type, std::map<Position, std::unique_ptr<Spawn>>& spawn_map) {
	if (spawn_import_type == IMPORT_DONT) {
		return;
	}

	for (auto siter = imported_map.spawns.begin(); siter != imported_map.spawns.end();) {
		Position old_spawn_pos = *siter;
		Position new_spawn_pos = *siter + offset;
		bool skip = false;

		switch (spawn_import_type) {
			case IMPORT_SMART_MERGE:
			case IMPORT_INSERT:
			case IMPORT_MERGE: {
				Tile* imported_tile = imported_map.getTile(old_spawn_pos);
				if (imported_tile) {
					ASSERT(imported_tile->spawn);
					// Its place in the other file means nothing here.
					imported_tile->spawn->file_order = Spawn::LAST_IN_FILE;
					spawn_map[new_spawn_pos] = std::move(imported_tile->spawn);
				}
				break;
			}
			case IMPORT_DONT: {
				skip = true;
				break;
			}
		}

		if (skip) {
			++siter;
		} else {
			Tile* imported_tile = imported_map.getTile(old_spawn_pos);
			if (imported_tile) {
				siter = imported_map.spawns.erase(siter);
			} else {
				++siter;
			}
		}
	}
}

bool EditorPersistence::importMap(
	Editor& editor,
	FileName filename,
	int import_x_offset,
	int import_y_offset,
	ImportType house_import_type,
	ImportType spawn_import_type,
	bool showdialog
) {
	MapVersion file_version;
	if (IOMapOTBM::getVersionInfo(filename, file_version) && !confirmImport(editor.map, filename, file_version)) {
		return false;
	}

	Map imported_map;
	MapVersion unread = imported_map.getVersion();
	unread.dialect = editor.map.getVersion().dialect;
	imported_map.convert(unread);
	bool loaded = imported_map.open(std::string(filename.GetFullPath().utf8_str()));

	if (!loaded) {
		DialogUtil::PopupDialog("Error", "Error loading map!\n" + imported_map.getError(), wxOK | wxICON_INFORMATION);
		return false;
	}
	if (!confirmItemIds(imported_map)) {
		return false;
	}
	DialogUtil::LoadWarningsDialog(g_gui.root, "Warning", imported_map.getWarnings());

	editor.selection.clear();
	editor.actionQueue->clear();

	Position offset(import_x_offset, import_y_offset, 0);

	if (showdialog) {
		g_gui.CreateLoadBar("Merging maps...");
	}

	std::unordered_map<uint32_t, uint32_t> town_id_map;
	town_id_map.reserve(imported_map.towns.count());
	std::unordered_map<uint32_t, uint32_t> house_id_map;
	house_id_map.reserve(imported_map.houses.count());

	importTowns(editor, imported_map, offset, house_import_type, town_id_map);
	importHouses(editor, imported_map, offset, house_import_type, town_id_map, house_id_map);

	std::unordered_map<uint16_t, uint16_t> zone_id_map;
	if (editor.map.getVersion().otbm == MAP_OTBM_5 && imported_map.getVersion().otbm == MAP_OTBM_5) {
		zone_id_map.reserve(imported_map.zones.size());
		for (const auto& imported_zone : imported_map.zones) {
			if (const auto* existing = editor.map.findZone(imported_zone.name)) {
				zone_id_map[imported_zone.id] = existing->id;
			} else {
				const uint16_t new_id = editor.map.addZone(imported_zone.name);
				if (new_id != 0) {
					zone_id_map[imported_zone.id] = new_id;
				}
			}
		}
	}

	std::map<Position, std::unique_ptr<Spawn>> spawn_map;
	importSpawns(editor, imported_map, offset, spawn_import_type, spawn_map);

	// Plain merge of waypoints, very simple! :)
	for (auto& [name, waypoint] : imported_map.waypoints) {
		waypoint->pos += offset;
		editor.map.waypoints.addWaypoint(std::move(waypoint));
	}
	imported_map.waypoints.waypoints.clear();

	uint64_t tiles_merged = 0;
	uint64_t tiles_to_import = imported_map.getTileCount();

	bool resizemap = false;
	bool resize_asked = false;
	int newsize_x = editor.map.getWidth();
	int newsize_y = editor.map.getHeight();
	int discarded_tiles = 0;

	for (MapIterator mit = imported_map.begin(); mit != imported_map.end(); ++mit) {
		if (tiles_merged % 8092 == 0) {
			g_gui.SetLoadDone(static_cast<int>(100.0 * static_cast<double>(tiles_merged) / static_cast<double>(tiles_to_import)));
		}
		++tiles_merged;

		Tile* import_tile = mit->get();
		Position new_pos = import_tile->getPosition() + offset;
		if (!new_pos.isValid()) {
			++discarded_tiles;
			continue;
		}

		if (!resizemap && (new_pos.x > editor.map.getWidth() || new_pos.y > editor.map.getHeight())) {
			if (resize_asked) {
				++discarded_tiles;
				continue;
			}
			
			resize_asked = true;
			int ret = DialogUtil::PopupDialog("Collision", "The imported tiles are outside the current map scope. Do you want to resize the map? (Else additional tiles will be removed)", wxYES | wxNO);
			if (ret == wxID_YES) {
				// ...
				resizemap = true;
			} else {
				++discarded_tiles;
				continue;
			}
		}

		newsize_x = std::max(newsize_x, int(new_pos.x));
		newsize_y = std::max(newsize_y, int(new_pos.y));

		std::unique_ptr<Tile> moved_tile = imported_map.setTile(import_tile->getPosition(), nullptr);
		TileLocation* location = editor.map.createTileL(new_pos);

		// Check if we should update any houses
		uint32_t new_houseid = 0;
		if (auto it = house_id_map.find(import_tile->getHouseID()); it != house_id_map.end()) {
			new_houseid = it->second;
		}

		House* house = editor.map.houses.getHouse(new_houseid);
		if (import_tile->isHouseTile() && house_import_type != IMPORT_DONT && house) {
			import_tile->setLocation(location);
			house->addTile(import_tile);
		} else {
			import_tile->setLocation(location);
			// Its number may belong to another house here.
			import_tile->setHouse(nullptr);
		}

		if (offset != Position(0, 0, 0)) {
			const auto move_target = [&offset](Item* item) {
				if (Teleport* teleport = dynamic_cast<Teleport*>(item); teleport && teleport->isDestinationSet()) {
					teleport->setDestination(teleport->getDestination() + offset);
				}
			};
			move_target(import_tile->ground.get());
			for (auto& item : import_tile->items) {
				move_target(item.get());
			}
		}

		Tile* old_tile = editor.map.getTile(new_pos);
		if (old_tile && old_tile->getHouseID() != import_tile->getHouseID()) {
			if (House* old_house = editor.map.houses.getHouse(old_tile->getHouseID())) {
				old_house->removeTile(old_tile);
			}
		}
		import_tile->spawn.reset();
		if (old_tile && editor.map.isTfsRust()) {
			// The imported spawns join it below.
			import_tile->spawn = std::move(old_tile->spawn);
		} else if (old_tile) {
			editor.map.removeSpawn(old_tile);
		}

		if (editor.map.getVersion().otbm == MAP_OTBM_5) {
			if (import_tile->hasZones()) {
				std::vector<uint16_t> remapped_zones;
				for (const uint16_t zid : import_tile->getZoneIds()) {
					if (auto it = zone_id_map.find(zid); it != zone_id_map.end()) {
						remapped_zones.push_back(it->second);
					}
				}
				std::sort(remapped_zones.begin(), remapped_zones.end());
				const auto last = std::unique(remapped_zones.begin(), remapped_zones.end());
				remapped_zones.erase(last, remapped_zones.end());
				import_tile->setZoneIds(remapped_zones);
			}
		} else if (import_tile->hasZones()) {
			import_tile->setZoneIds({});
		}

		(void)editor.map.setTile(new_pos, std::move(moved_tile));
	}

	for (auto& spawn_entry : spawn_map) {
		Position pos = spawn_entry.first;
		if (editor.map.isTfsRust() && !pos.isValid()) {
			continue;
		}
		TileLocation* location = editor.map.createTileL(pos);
		Tile* tile = location->get();
		if (!tile) {
			tile = editor.map.createTile(pos.x, pos.y, pos.z);
		} else if (tile->spawn && editor.map.isTfsRust()) {
			tile->spawn->join(std::move(*spawn_entry.second));
			continue;
		} else if (tile->spawn) {
			editor.map.removeSpawn(tile);
			tile->spawn.reset();
		}
		tile->spawn = std::move(spawn_entry.second);

		editor.map.addSpawn(tile);
	}

	if (editor.map.getVersion().otbm == MAP_OTBM_5) {
		editor.map.rebuildZoneIndex();
	}

	if (showdialog) {
		g_gui.DestroyLoadBar();
	}

	editor.map.setWidth(newsize_x);
	editor.map.setHeight(newsize_y);
	editor.map.doChange();
	editor.notifyStateChange();
	std::string result = std::format("Map imported successfully, {} tiles were discarded as invalid.", discarded_tiles);
	const auto left_behind = std::ranges::count_if(imported_map.spawn_raw_blocks, IsXmlElement, &SpawnRawBlock::xml);
	if (spawn_import_type != IMPORT_DONT && left_behind > 0) {
		result += std::format("\n\nParts of the spawn file the editor cannot show, which were not imported: {}", left_behind);
	}
	DialogUtil::PopupDialog("Success", wxstr(result), wxOK);

	g_gui.RefreshPalettes();
	g_gui.FitViewToMap();

	return true;
}
bool EditorPersistence::importMiniMap(Editor& editor, FileName filename, int import, int import_x_offset, int import_y_offset, int import_z_offset) {
	return false;
}
