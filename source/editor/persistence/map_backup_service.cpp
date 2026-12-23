//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "editor/persistence/map_backup_service.h"
#include "editor/editor.h"
#include "editor/persistence/crash_marker.h"
#include "editor/persistence/editor_persistence.h"
#include "editor/persistence/save_guard.h"
#include "io/iomap_otbm.h"
#include "io/map_xml_io.h"
#include "map/map.h"
#include "util/file_system.h"
#include <spdlog/spdlog.h>
#include <ctime>
#include <filesystem>

namespace {
	std::filesystem::path crashMarkerPath() {
		return CrashMarker::PathFor(FileSystem::GetLocalDataDirectory().ToStdWstring(), CrashMarker::CurrentProcessId());
	}
} // namespace

std::string MapBackupService::GenerateTimestampString(bool compact) {
	std::time_t now = std::time(nullptr);
	std::tm tm_now = *std::localtime(&now);
	char time_buf[64];
	if (compact) {
		std::strftime(time_buf, sizeof(time_buf), "%Y%m%d_%H%M%S", &tm_now);
	} else {
		std::strftime(time_buf, sizeof(time_buf), "%Y-%m-%d-%H-%M-%S", &tm_now);
	}
	return std::string(time_buf);
}

void MapBackupService::WriteCrashMarker(const InterruptedSave& save) {
	CrashMarker::Write(crashMarkerPath(), save);
}

void MapBackupService::ClearCrashMarker() {
	std::error_code ec;
	std::filesystem::remove(crashMarkerPath(), ec);
}

bool MapBackupService::CreateSnapshot(
	Editor& editor,
	std::string& out_backup_path,
	std::string& out_error,
	const std::string& operation_tag
) {
	if (const auto reason = WhySaveIsRefused(editor.map.companions)) {
		out_error = *reason;
		spdlog::warn("MapBackupService::CreateSnapshot: {}", out_error);
		return false;
	}

	const std::string time_str = GenerateTimestampString(true);

	FileName target_file;
	if (editor.map.hasFile()) {
		FileName src(wxstr(editor.map.getFilename()));
		target_file = src;
		target_file.SetName(src.GetName() + "_" + operation_tag + "_" + time_str);
	} else {
		std::string dir = FileSystem::GetLocalDataDirectory().utf8_string();
		target_file.Assign(wxstr(dir + "untitled_" + operation_tag + "_" + time_str + ".otbm"));
	}

	out_backup_path = target_file.GetFullPath().utf8_string();

	const std::string original_spawnfile = editor.map.getSpawnFilename();
	const std::string original_monsterfile = editor.map.getMonsterFilename();
	const std::string original_npcfile = editor.map.getNpcFilename();
	const std::string original_housefile = editor.map.getHouseFilename();
	const std::string original_zonefile = editor.map.getZoneFilename();
	const std::string original_waypointfile = editor.map.getWaypointFilename();
	const bool original_changed = editor.map.hasChanged();
	const bool original_unnamed = editor.map.isUnnamed();

	const std::string snapshot_base = target_file.GetName().utf8_string();
	EditorPersistence::nameCompanions(editor.map, snapshot_base);
	const std::string snapshot_houses = editor.map.getHouseFilename();
	editor.map.setWaypointFilename(snapshot_base + "-waypoint.xml");

	IOMapOTBM mapsaver(editor.map.getVersion());
	const bool save_ok = mapsaver.saveMap(editor.map, target_file);

	// Restore original filenames, unnamed state, and preserve dirty state on both success and failure paths
	editor.map.setSpawnFilename(original_spawnfile);
	editor.map.setMonsterFilename(original_monsterfile);
	editor.map.setNpcFilename(original_npcfile);
	editor.map.setHouseFilename(original_housefile);
	editor.map.setZoneFilename(original_zonefile);
	editor.map.setWaypointFilename(original_waypointfile);
	editor.map.setUnnamed(original_unnamed);
	if (!original_changed && editor.map.hasChanged()) {
		editor.map.clearChanges();
	}

	if (!save_ok) {
		std::error_code ec;
		std::filesystem::remove(target_file.GetFullPath().ToStdWstring(), ec);
		for (const std::string& name : {
				 snapshot_base + "-spawn.xml",
				 snapshot_base + "-monster.xml",
				 snapshot_base + "-npc.xml",
				 snapshot_houses,
				 snapshot_base + "-zones.xml",
				 snapshot_base + "-waypoint.xml",
			 }) {
			std::filesystem::remove(MapXMLIO::companionPath(target_file, name), ec);
		}

		out_error = "Failed to save backup map snapshot to: " + out_backup_path;
		spdlog::error("MapBackupService::CreateSnapshot: {}", out_error);
		return false;
	}

	spdlog::info("MapBackupService::CreateSnapshot: Created map snapshot at {}", out_backup_path);
	return true;
}
