//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "app/main.h"

#include "app/application.h"
#include "app/client_config/client_version_selector.h"
#include "app/managers/prepared_version_load.h"
#include "app/managers/version_manager.h"
#include "brushes/managers/brush_manager.h"
#include "editor/action_queue.h"
#include "editor/editor.h"
#include "editor/editor_factory.h"
#include "editor/managers/editor_manager.h"
#include "editor/persistence/map_load_decision.h"
#include "editor/persistence/switch_client_preflight.h"
#include "io/iomap_otbm.h"
#include "io/tfs_rust_data.h"
#include "live/live_client.h"
#include "live/live_tab.h"
#include "map/map_initial_position_resolver.h"
#include "palette/managers/palette_manager.h"
#include "palette/palette_window.h"
#include "ui/dialog_util.h"
#include "ui/dialogs/client_mismatch_dialog.h"
#include "ui/gui.h"
#include "ui/main_menubar.h"
#include "ui/managers/status_manager.h"
#include "ui/map_tab.h"
#include "ui/welcome_dialog.h"
#include "util/file_system.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <format>
#include <set>
#include <sstream>
#include <vector>

EditorManager g_editors;

namespace {

    // A map backed by a file or holding unsaved changes; an untouched new map is only a placeholder.
    [[nodiscard]] bool IsRealOpenMap(const Map& map) {
        return map.hasChanged() || map.hasFile();
    }

	struct MapClient {
		ClientVersion* client = nullptr; // nullptr when no client fits
		ItemCatalogSource item_catalog;
		bool certain = false; // found by the folder of the map or by the user, so its numbers no longer matter
		bool remember = false; // the user chose it for a server map whose name does not tell the client
	};

	// Nothing when the user cancels.
	[[nodiscard]] std::optional<ClientVersion*> AskForClient(const wxString& question, const std::vector<ClientVersion*>& clients) {
		std::vector<std::string> names;
		for (const ClientVersion* client : clients) {
			names.push_back(client->getName());
		}
		const auto loaded = std::ranges::find(clients, g_version.getLoadedVersion());
		const size_t preselected = loaded == clients.end() ? 0 : static_cast<size_t>(loaded - clients.begin());
		const auto choice = DialogUtil::ChoiceDialog(g_gui.root, "Choose Client", question, names, preselected);
		return choice ? std::optional(clients[*choice]) : std::nullopt;
	}

	[[nodiscard]] std::vector<ClientVersion*> GetServerMapClients() {
		const ClientVersionList saved = ClientVersion::getAll();
		std::vector<ClientVersion*> clients;
		for (const size_t index : rme::app::client_config::ServerMapClients(ClientVersion::getCandidates())) {
			clients.push_back(saved[index]);
		}
		return clients;
	}

	[[nodiscard]] ClientVersion* MatchClientByNumbers(const MapVersion& ver) {
		ClientVersion* match = ClientVersion::getByItemsVersionOrCatalog(ver.items_major, ver.client);
		return match ? match : ClientVersion::getBestMatchOrCatalog(ver.client);
	}

	[[nodiscard]] bool IsLoadedStandardClientFor(const MapVersion& ver) {
		const ClientVersion* loaded = g_version.getLoadedVersion();
		return loaded && loaded->getItemDefinitionMode() != ItemDefinitionMode::DatRon
			&& IsClientCompatibleWithMap(
				   loaded->getProtocolID(),
				   static_cast<uint32_t>(loaded->getOTBVersion().format_version),
				   ver.client,
				   ver.items_major
			);
	}

	[[nodiscard]] std::string MapStem(const FileName& file) {
		return FileSystem::PathToUtf8(std::filesystem::path(file.GetFullName().ToStdWstring()).stem());
	}

	// Nothing when the user cancels.
	[[nodiscard]] std::optional<MapClient>
	FindServerMapClient(const FileName& file, const rme::tfs_rust::DataRoot& data, const std::string& chosen_id) {
		const auto by_name = rme::app::client_config::SelectServerMapProfileId(ClientVersion::getCandidates(), MapStem(file));
		ClientVersion* client = ClientVersion::get(!chosen_id.empty() ? chosen_id : by_name.value_or(""));
		if (!client && chosen_id.empty()) {
			const std::vector<ClientVersion*> clients = GetServerMapClients();
			if (clients.empty()) {
				throw std::runtime_error(
					"This map belongs to a TFS-RUST server. It needs a client that reads items.ron.\n\n"
					"Add one in Client Configuration, for example \"TFS-RUST 7.72\"."
				);
			}
			const auto answer = AskForClient(
				wxstr(
					std::format(
						"Which client does {} need?\nThe editor remembers your choice for this map.",
						file.GetFullName().utf8_string()
					)
				),
				clients
			);
			if (!answer) {
				return std::nullopt;
			}
			client = *answer;
		}
		if (client && client->getItemDefinitionMode() != ItemDefinitionMode::DatRon) {
			throw std::runtime_error(
				std::format(
					"This map belongs to a TFS-RUST server. Client {} does not read items.ron, so its items would be wrong.",
					client->getName()
				)
			);
		}
		return MapClient{
			.client = client,
			.item_catalog = client ? client->getItemCatalogSource(data) : ItemCatalogSource{},
			.certain = client != nullptr,
			.remember = !by_name,
		};
	}

	// Nothing when the user cancels.
	[[nodiscard]] std::optional<MapClient> FindMapClient(const FileName& file, const MapVersion& ver, const std::string& chosen_id) {
		if (const auto data = rme::tfs_rust::FindDataRoot(file.GetFullPath().ToStdWstring())) {
			return FindServerMapClient(file, *data, chosen_id);
		}

		ClientVersion* client = chosen_id.empty() ? MatchClientByNumbers(ver) : ClientVersion::get(chosen_id);
		bool certain = false;
		if (rme::app::client_config::MustAskForClient(
				false,
				!chosen_id.empty(),
				rme::app::client_config::HasConfiguredServerClient(ClientVersion::getCandidates()),
				static_cast<uint32_t>(ver.otbm),
				ver.items_major,
				static_cast<uint32_t>(ver.client)
			)) {
			std::vector<ClientVersion*> clients = GetServerMapClients();
			if (ClientVersion* standard = IsLoadedStandardClientFor(ver) ? g_version.getLoadedVersion() : client) {
				clients.push_back(standard);
			}
			const auto answer = AskForClient(
				wxstr(
					std::format(
						"Which client does {} need?\n\nThe file does not say it. For a copy of a TFS-RUST map choose a TFS-RUST client.\n"
						"With the wrong client its items are wrong.",
						file.GetFullName().utf8_string()
					)
				),
				clients
			);
			if (!answer) {
				return std::nullopt;
			}
			client = *answer;
			certain = true;
		}
		return MapClient{
			.client = client,
			.item_catalog = client ? client->getItemCatalogSource() : ItemCatalogSource{},
			.certain = certain,
		};
	}

	void RememberServerMap(const ClientVersion& client, const FileName& file) {
		auto candidates = ClientVersion::getCandidates();
		rme::app::client_config::AssignServerMap(candidates, client.getID(), MapStem(file));
		const ClientVersionList saved = ClientVersion::getAll();
		for (size_t i = 0; i < saved.size(); ++i) {
			saved[i]->setServerMaps(std::move(candidates[i].serverMaps));
		}
		if (!ClientVersion::saveVersions()) {
			DialogUtil::PopupDialog(
				g_gui.root,
				"Warning",
				wxstr(
					std::format(
						"The client for {} could not be saved in saved_clients.toml.\nThe editor may ask for it again after a restart.",
						file.GetFullName().utf8_string()
					)
				),
				wxOK
			);
		}
	}

} // namespace

EditorManager::EditorManager() {
}

EditorManager::~EditorManager() {
}

EditorTab* EditorManager::GetCurrentTab() {
	return g_gui.tabbook->GetCurrentTab();
}

EditorTab* EditorManager::GetTab(int idx) {
	return g_gui.tabbook->GetTab(idx);
}

int EditorManager::GetTabCount() const {
	return g_gui.tabbook->GetTabCount();
}

bool EditorManager::IsAnyEditorOpen() const {
	return g_gui.tabbook && g_gui.tabbook->GetTabCount() > 0;
}

bool EditorManager::IsEditorOpen() const {
	return g_gui.tabbook != nullptr && GetCurrentMapTab();
}

void EditorManager::CloseTab(int idx)
{
    if (!g_gui.tabbook || idx < 0 || idx >= g_gui.tabbook->GetTabCount()) {
        return;
    }

    spdlog::info("EditorManager::CloseTab - Closing tab {}", idx);
    if (idx == g_gui.tabbook->GetSelection()) {
        g_palettes.RefreshPalettes(nullptr, false);
    }

    {
		// Destroying the tab frees the whole map and its GL resources, which
		// can take a moment on large maps; tell the user what is happening.
		ScopedInfoBar closing("Closing map...");
        g_gui.tabbook->DeleteTab(idx);
    }

	// wxAuiNotebook does not emit PAGE_CLOSED when the close event was vetoed
	// and the page was deleted here, so report the result from this path too.
	g_status.SetStatusText("Map closed.");
    if (g_gui.root) {
        g_gui.root->UpdateMenubar();
    }
    spdlog::info("EditorManager::CloseTab - Closed tab {}", idx);
}

void EditorManager::CloseCurrentEditor()
{
    if (!g_gui.tabbook) {
        return;
    }
    CloseTab(g_gui.tabbook->GetSelection());
}

Editor* EditorManager::GetCurrentEditor() {
	MapTab* mapTab = GetCurrentMapTab();
	if (mapTab) {
		return mapTab->GetEditor();
	}
	return nullptr;
}

MapTab* EditorManager::GetCurrentMapTab() const {
	if (g_gui.tabbook && g_gui.tabbook->GetTabCount() > 0) {
		EditorTab* editorTab = g_gui.tabbook->GetCurrentTab();
		auto* mapTab = dynamic_cast<MapTab*>(editorTab);
		return mapTab;
	}
	return nullptr;
}

bool EditorManager::CloseLiveEditors(LiveSocket* sock) {
	for (int i = 0; i < g_gui.tabbook->GetTabCount(); ++i) {
		auto* mapTab = dynamic_cast<MapTab*>(g_gui.tabbook->GetTab(i));
		if (mapTab) {
			Editor* editor = mapTab->GetEditor();
			if (editor->live_manager.GetClient() == sock) {
				g_gui.tabbook->DeleteTab(i--);
			}
		}
		auto* liveLogTab = dynamic_cast<LiveLogTab*>(g_gui.tabbook->GetTab(i));
		if (liveLogTab) {
			if (liveLogTab->GetSocket() == sock) {
				liveLogTab->Disconnect();
				g_gui.tabbook->DeleteTab(i--);
			}
		}
	}
	g_gui.root->UpdateMenubar();
	return true;
}

bool EditorManager::CloseAllEditors() {
	spdlog::info("EditorManager::CloseAllEditors - Closing all tabs");
	if (!g_gui.tabbook) {
		return true;
	}
	if (g_gui.root && !g_gui.root->DoQuerySaveTileset()) {
		spdlog::info("EditorManager::CloseAllEditors - Cancelled by user");
		return false;
	}

	std::vector<wxWindow*> map_tab_windows;
	map_tab_windows.reserve(g_gui.tabbook->GetTabCount());
	for (int i = 0; i < g_gui.tabbook->GetTabCount(); ++i) {
		if (auto* mapTab = dynamic_cast<MapTab*>(g_gui.tabbook->GetTab(i))) {
			map_tab_windows.push_back(mapTab->GetWindow());
		}
	}

	// Pass 1: Prompt once per unique open editor before deleting any tab.
	std::set<Editor*> visited_editors;
	for (wxWindow* tab_window : map_tab_windows) {
		const int tab_idx = g_gui.tabbook->GetTabIndex(tab_window);
		if (tab_idx == wxNOT_FOUND) {
			continue;
		}
		auto* mapTab = dynamic_cast<MapTab*>(g_gui.tabbook->GetTab(tab_idx));
		if (!mapTab) {
			continue;
		}
		if (!mapTab->MayCloseQuestDialog()) {
			spdlog::info("EditorManager::CloseAllEditors - Cancelled by user");
			return false;
		}
		Editor* editor = mapTab->GetEditor();
		if (!editor || !visited_editors.insert(editor).second) {
			continue;
		}
		if (ShouldSave(*editor) || editor->live_manager.IsLive()) {
			g_gui.tabbook->SetFocusedTab(tab_idx);
			if (!g_gui.root || !g_gui.root->DoQuerySave(*editor, mapTab, false)) {
				spdlog::info("EditorManager::CloseAllEditors - Cancelled by user");
				return false;
			}
		}
	}

	// Pass 2: All prompts succeeded; remove every MapTab cleanly.
	for (int i = g_gui.tabbook->GetTabCount() - 1; i >= 0; --i) {
		if (dynamic_cast<MapTab*>(g_gui.tabbook->GetTab(i)) != nullptr) {
			g_gui.tabbook->DeleteTab(i);
		}
	}

	g_palettes.RefreshPalettes(nullptr, false);
	if (g_gui.root) {
		g_gui.root->UpdateMenubar();
	}
	spdlog::info("EditorManager::CloseAllEditors - All tabs closed");
	return true;
}

void EditorManager::NewMapView() {
	MapTab* mapTab = GetCurrentMapTab();
	if (mapTab) {
		auto* newMapTab = new MapTab(mapTab);
		newMapTab->OnSwitchEditorMode(mapTab->GetMode());

		g_status.SetStatusText("Created new view");
		g_status.UpdateTitle();
		g_palettes.RefreshPalettes();
		g_gui.root->UpdateMenubar();
		g_gui.root->Refresh();
	}
}

Map& EditorManager::GetCurrentMap() {
	Editor* editor = GetCurrentEditor();
	ASSERT(editor);
	return editor->map;
}

int EditorManager::GetOpenMapCount() {
	std::set<Map*> open_maps;

	for (int i = 0; i < g_gui.tabbook->GetTabCount(); ++i) {
		auto* tab = dynamic_cast<MapTab*>(g_gui.tabbook->GetTab(i));
		if (tab) {
			open_maps.insert(tab->GetMap());
		}
	}

	return static_cast<int>(open_maps.size());
}

int EditorManager::CountRealOpenMaps() const
{
    if (!g_gui.tabbook) {
        return 0;
    }
    std::set<const Map*> real_maps;
    for (int i = 0; i < g_gui.tabbook->GetTabCount(); ++i) {
        const auto* tab = dynamic_cast<MapTab*>(g_gui.tabbook->GetTab(i));
        if (tab && tab->GetMap()) {
            const Map* map = tab->GetMap();
            if (IsRealOpenMap(*map)) {
                real_maps.insert(map);
            }
        }
    }
    return static_cast<int>(real_maps.size());
}

std::optional<MapVersionID> EditorManager::ForceLoadReferenceOtbm() const
{
    if (!g_gui.tabbook) {
        return std::nullopt;
    }
    const EditorTab* current_tab = g_gui.tabbook->GetCurrentTab();
    std::vector<OpenMapCandidate> candidates;
    for (int i = 0; i < g_gui.tabbook->GetTabCount(); ++i) {
        const auto* tab = dynamic_cast<MapTab*>(g_gui.tabbook->GetTab(i));
        if (!tab || !tab->GetMap()) {
            continue;
        }
        const Map* map = tab->GetMap();
        candidates.push_back(OpenMapCandidate {
            .is_current = tab == current_tab,
            .is_real = IsRealOpenMap(*map),
            .otbm = map->getVersion().otbm,
        });
    }
    return SelectForceLoadReferenceOtbm(candidates);
}

bool EditorManager::SwitchClientVersionForLoad(ClientVersion& target, const ItemCatalogSource& item_catalog) {
	wxString error;
	if (!g_version.CheckModularClientData(target, item_catalog, error)) {
		g_status.SetStatusText("Failed to switch client version.");
        DialogUtil::PopupDialog(g_gui.root, "Cannot Switch Client", error, wxOK | wxICON_WARNING);
        return false;
	}

	if (!target.hasConfiguredClientPath()) {
        g_status.SetStatusText("Target client is not configured.");
        DialogUtil::PopupDialog(
            g_gui.root, "Client Not Configured",
            wxstr(std::format(
                "Client {} folder is not configured.\n\nPlease configure it in Client Configuration and try again.", target.getName()
            )),
            wxOK | wxICON_WARNING
        );
        return false;
    }

    if (!target.hasValidPaths()) {
        g_status.SetStatusText("Target client files are invalid.");
		DialogUtil::PopupDialog(
			g_gui.root,
			"Invalid Client Files",
			wxstr(
				std::format(
					"The folder of client {} is missing or does not hold the right files:\n{}\n\nPlease check it in Client Configuration "
					"and try again.",
					target.getName(),
					target.getClientPath().GetFullPath().utf8_string()
				)
			),
			wxOK | wxICON_WARNING
		);
		return false;
    }

    std::vector<std::string> warnings;
    PreparedVersionLoad prepared;
	if (!g_version.PrepareVersionLoad(target.getID(), item_catalog, prepared, error, warnings)) {
		g_status.SetStatusText("Failed to switch client version.");
        DialogUtil::PopupDialog(g_gui.root, "Error", error, wxOK | wxICON_ERROR);
        return false;
	}

	if (!CloseAllEditors()) {
        g_status.SetStatusText("Map load cancelled.");
        return false;
    }

    if (!g_version.CommitPreparedVersion(prepared, error, warnings)) {
        g_status.SetStatusText("Failed to load map.");
        DialogUtil::PopupDialog(g_gui.root, "Error", error, wxOK | wxICON_ERROR);
        return false;
    }
    DialogUtil::LoadWarningsDialog(g_gui.root, "Warnings", warnings);
    return true;
}

bool EditorManager::ShouldSave(const Editor& editor) const
{
	return editor.map.hasChanged();
}

bool EditorManager::ShouldSave()
{
    Editor* editor = GetCurrentEditor();
    return editor ? ShouldSave(*editor) : false;
}

bool EditorManager::SaveMap(Editor& editor, MapTab* mapTab, FileName fileName, bool showdialog)
{
    g_status.SetStatusText("Saving map...");
    if (g_gui.root) {
        g_gui.root->Update();
    }

    const auto save_started = std::chrono::steady_clock::now();
    const bool success = EditorPersistence::saveMap(editor, fileName, showdialog);
    const double save_seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - save_started).count();

    if (success && !editor.map.hasChanged()) {
        // Report what actually landed on disk, not just that it worked.
        std::error_code size_ec;
        const auto file_size = std::filesystem::file_size(std::filesystem::path(editor.map.getFilename()), size_ec);
        if (size_ec) {
            g_status.SetStatusText("Map saved successfully.");
            spdlog::info("Map saved: {} in {:.1f} s", editor.map.getName(), save_seconds);
        } else {
            const double megabytes = static_cast<double>(file_size) / (1024.0 * 1024.0);
            g_status.SetStatusText(std::format("Map saved: {} ({:.1f} MB) in {:.1f} s.", editor.map.getName(), megabytes, save_seconds));
            spdlog::info("Map saved: {} ({:.1f} MB) in {:.1f} s", editor.map.getName(), megabytes, save_seconds);
        }
	} else if (!success) {
		g_status.SetStatusText("Map not saved.");
	}

	if (success && mapTab) {
		const std::string& path = editor.map.getFilename();
		const Position& position = mapTab->GetScreenCenterPosition();
		std::ostringstream stream;
		stream << position;
		g_settings.setString(Config::RECENT_EDITED_MAP_PATH, path);
		g_settings.setString(Config::RECENT_EDITED_MAP_POSITION, stream.str());
	}

	g_status.UpdateTitle();
	if (success && g_gui.root) {
		// A cancelled or failed save left the document untouched; skip
		// the full frame/canvas repaint and the menubar refresh.
		g_gui.root->UpdateMenubar();
		g_gui.root->Refresh();
	}
	return success;
}

bool EditorManager::SaveCurrentMap(FileName fileName, bool showdialog) {
	MapTab* mapTab = GetCurrentMapTab();
	if (mapTab) {
		Editor* editor = mapTab->GetEditor();
		if (editor) {
            return SaveMap(*editor, mapTab, fileName, showdialog);
        }
	}

	return false;
}

bool EditorManager::NewMap(std::string_view selectedClientId) {
	spdlog::info("EditorManager::NewMap - Creating new map");
	g_gui.FinishWelcomeDialog();

	std::unique_ptr<Editor> editor;
	try {
		editor = EditorFactory::CreateEmpty(g_gui.copybuffer, selectedClientId);
	} catch (std::runtime_error& e) {
		DialogUtil::PopupDialog(g_gui.root, "Error!", wxString(e.what(), wxConvUTF8), wxOK);
		return false;
	}

	auto* mapTab = new MapTab(g_gui.tabbook, editor.release());
	mapTab->OnSwitchEditorMode(SELECTION_MODE);
	mapTab->GetMap()->clearChanges();
	mapTab->GetView()->ResetMinimapViewportToCurrentView();
	g_minimap.InvalidateAll(*mapTab->GetMap());

	g_status.SetStatusText("Created new map");
	g_status.UpdateTitle();
	g_palettes.RefreshPalettes();
	g_gui.root->UpdateMenubar();
	g_gui.root->Refresh();
	g_gui.UpdateMinimap(true);

	return true;
}

void EditorManager::OpenMap() {
	wxString wildcard = MAP_LOAD_FILE_WILDCARD;
	wxFileDialog dialog(g_gui.root, "Open map file", wxEmptyString, wxEmptyString, wildcard, wxFD_OPEN | wxFD_FILE_MUST_EXIST);

	if (dialog.ShowModal() == wxID_OK) {
		LoadMap(dialog.GetPath());
	}
}

void EditorManager::SaveMap() {
	if (!IsEditorOpen()) {
		return;
	}

	if (GetCurrentMap().hasFile()) {
		SaveCurrentMap(FileName(""), true);
	} else {
		wxString wildcard = MAP_SAVE_FILE_WILDCARD;
		wxFileDialog dialog(g_gui.root, "Save...", wxEmptyString, wxEmptyString, wildcard, wxFD_SAVE | wxFD_OVERWRITE_PROMPT);

		if (dialog.ShowModal() == wxID_OK) {
			SaveCurrentMap(dialog.GetPath(), true);
		}
	}
}

void EditorManager::SaveMapAs() {
	if (!IsEditorOpen()) {
		return;
	}

	wxString wildcard = MAP_SAVE_FILE_WILDCARD;
	if (!GetCurrentMap().isTfsRust()) {
		wildcard += "|GZIP Compressed Map (*.otbm)|*.otbm";
	}
	wxFileDialog dialog(g_gui.root, "Save As...", "", "", wildcard, wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
	dialog.SetFilterIndex(!GetCurrentMap().isTfsRust() && GetCurrentMap().getCompression() == OtbmCompression::Gzip ? 1 : 0);

	if (dialog.ShowModal() == wxID_OK) {
		const OtbmCompression prev_compression = GetCurrentMap().getCompression();
		if (dialog.GetFilterIndex() == 1) {
			GetCurrentMap().setCompression(OtbmCompression::Gzip);
		} else if (dialog.GetFilterIndex() == 0) {
			GetCurrentMap().setCompression(OtbmCompression::None);
		}

		if (!SaveCurrentMap(dialog.GetPath(), true)) {
			GetCurrentMap().setCompression(prev_compression);
			return;
		}

		g_status.UpdateTitle();
		g_gui.root->AddRecentFile(dialog.GetPath());
		g_gui.root->UpdateMenubar();
	}
}

void EditorManager::SaveMapAsGzip() {
	if (!IsEditorOpen() || GetCurrentMap().isTfsRust()) {
		return;
	}

	wxString wildcard = "GZIP Compressed Map (*.otbm)|*.otbm";
	wxFileDialog dialog(g_gui.root, "Save as GZIP...", "", "", wildcard, wxFD_SAVE | wxFD_OVERWRITE_PROMPT);

	if (dialog.ShowModal() == wxID_OK) {
		const OtbmCompression prev_compression = GetCurrentMap().getCompression();
		GetCurrentMap().setCompression(OtbmCompression::Gzip);

		if (!SaveCurrentMap(dialog.GetPath(), true)) {
			GetCurrentMap().setCompression(prev_compression);
			return;
		}

		g_status.UpdateTitle();
		g_gui.root->AddRecentFile(dialog.GetPath());
		g_gui.root->UpdateMenubar();
	}
}

bool EditorManager::LoadMap(const FileName& fileName, const MapLoadOptions& initial_load_options)
{
	spdlog::info("EditorManager::LoadMap - Loading map: {}", fileName.GetFullPath().utf8_string());
	const auto load_started = std::chrono::steady_clock::now();
	g_status.SetStatusText("Loading map...");
	if (g_gui.root) {
		g_gui.root->Update();
	}
	g_gui.FinishWelcomeDialog();

    MapLoadOptions load_options = initial_load_options;
    MapTab* placeholder_tab = nullptr;
    std::unique_ptr<Editor> editor;
    try {
        MapVersion ver;
		if (!IOMapOTBM::getVersionInfo(fileName, ver)) {
			throw std::runtime_error(
				std::format(
					"Could not open file \"{}\".\nThis is not a valid OTBM file or it does not exist.",
					fileName.GetFullPath().utf8_string()
				)
			);
		}

		const auto map_client = FindMapClient(fileName, ver, load_options.selected_client_id);
		if (!map_client) {
			g_status.SetStatusText("Map load cancelled.");
			return false;
		}
		ClientVersion* target = map_client->client;
		const ItemCatalogSource& item_catalog = map_client->item_catalog;
		if (map_client->certain) {
			load_options.selected_client_id = target->getID();
		}

		ClientVersion* current = g_version.getLoadedVersion();
		const MapLoadDecisionInput decision_input{
			.loaded_client_id = current ? current->getID() : "",
			.resolved_target_id = target ? target->getID() : "",
			.loaded_protocol = current ? current->getProtocolID() : 0,
			.loaded_items_major = current ? static_cast<uint32_t>(current->getOTBVersion().format_version) : 0,
			.map_protocol = ver.client,
			.map_items_major = ver.items_major,
			.options = load_options,
			.map_catalog = item_catalog,
			.loaded_catalog = g_version.getLoadedItemCatalog(),
		};

		const auto decision = DecideMapLoadAction(decision_input);
        if (decision.resolution == MapLoadResolution::UnsupportedVersion) {
            if (load_options.hasSelectedClient()) {
                throw std::runtime_error(std::format("Unsupported client selection: {}", load_options.selected_client_id));
            }
            throw std::runtime_error(std::format("Unsupported client version (OtbId: {})", static_cast<int>(ver.client)));
        }

        if (decision.resolution == MapLoadResolution::PromptMismatch) {
            wxString modular_error;
			const bool has_modular_data = g_version.CheckModularClientData(*target, item_catalog, modular_error);
			const bool has_configured_paths = target->hasConfiguredClientPath() && target->getClientPath().DirExists();
            const SwitchPreconditionStatus switch_status = EvaluateSwitchPrecondition(SwitchPreconditionInput {
                .is_same_client = current->getID() == target->getID(),
                .has_modular_data = has_modular_data,
                .has_configured_client_paths = has_configured_paths,
            });
            ClientMismatchDialog dlg(
                g_gui.root, *current, *target, ver, fileName.GetFullName().utf8_string(), CountRealOpenMaps(), switch_status
            );
            dlg.ShowModal();

            const ClientMismatchChoice choice = dlg.GetChoice();
            if (choice == ClientMismatchChoice::ForceLoadActive) {
                // Re-read loaded version in case another load ran while the modal dialog was open.
                ClientVersion* active_current = g_version.getLoadedVersion();
                if (!active_current) {
					if (!SwitchClientVersionForLoad(*target, item_catalog)) {
						return false;
					}
				} else {
                    load_options.selected_client_id = active_current->getID();
                    load_options.force_client_mismatch = true;
                    load_options.reference_otbm = ForceLoadReferenceOtbm();
                }
            } else if (choice == ClientMismatchChoice::SwitchVersion) {
				if (!SwitchClientVersionForLoad(*target, item_catalog)) {
					return false;
				}
			} else {
                g_status.SetStatusText("Map load cancelled.");
                return false;
            }
        } else if (decision.requires_switch) {
			if (!SwitchClientVersionForLoad(*target, item_catalog)) {
				return false;
			}
		}

        if (MapTab* active_tab = GetCurrentMapTab();
            active_tab && active_tab->IsUniqueReference() && active_tab->GetMap() && !IsRealOpenMap(*active_tab->GetMap())) {
            placeholder_tab = active_tab;
        }

        editor = EditorFactory::LoadFromFile(g_gui.copybuffer, fileName, load_options);
		if (map_client->remember) {
			RememberServerMap(*target, fileName);
		}
	} catch (const MapLoadCancelled&) {
		g_status.SetStatusText("Map load cancelled.");
		return false;
	} catch (std::runtime_error& e) {
		g_status.SetStatusText("Failed to load map.");
		DialogUtil::PopupDialog(g_gui.root, "Error!", wxString(e.what(), wxConvUTF8), wxOK);
		return false;
	}

	auto* mapTab = new MapTab(g_gui.tabbook, editor.release());
	mapTab->OnSwitchEditorMode(SELECTION_MODE);

    if (placeholder_tab && g_gui.tabbook) {
        for (int i = 0; i < g_gui.tabbook->GetTabCount(); ++i) {
            if (g_gui.tabbook->GetTab(i) == placeholder_tab && placeholder_tab->GetMap() && !IsRealOpenMap(*placeholder_tab->GetMap())) {
                g_gui.tabbook->DeleteTab(i);
                break;
            }
        }
    }

    g_gui.root->AddRecentFile(fileName);

    mapTab->GetView()->FitToMap();
	g_status.UpdateTitle();
	DialogUtil::LoadWarningsDialog(g_gui.root, "Map loader errors", mapTab->GetMap()->getWarnings());
	g_gui.root->DoQueryImportCreatures(mapTab->GetMap()->getVersion().dialect);

	g_gui.FitViewToMap(mapTab);
	g_gui.root->UpdateMenubar();

	const Position initial_pos = MapInitialPositionResolver::Resolve(*mapTab->GetMap(), fileName.GetFullPath().utf8_string());
	mapTab->SetScreenCenterPosition(initial_pos);

	mapTab->GetView()->ResetMinimapViewportToCurrentView();
	g_minimap.InvalidateAll(*mapTab->GetMap());
	g_gui.UpdateMinimap(true);

	const uint64_t loaded_tiles = mapTab->GetMap()->getTileCount();
	const double load_seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - load_started).count();
	if (loaded_tiles > 0) {
		g_status.SetStatusText(
			std::format("Map loaded: {} ({} tiles) in {:.1f} s.", fileName.GetFullName().utf8_string(), loaded_tiles, load_seconds)
		);
		spdlog::info("Map loaded: {} ({} tiles) in {:.1f} s", fileName.GetFullName().utf8_string(), loaded_tiles, load_seconds);
	} else {
		std::error_code size_ec;
		const auto bytes = std::filesystem::file_size(std::filesystem::path(fileName.GetFullPath().utf8_string()), size_ec);
		if (size_ec) {
			g_status.SetStatusText("Map loaded successfully.");
		} else {
			const double megabytes = static_cast<double>(bytes) / (1024.0 * 1024.0);
			g_status.SetStatusText(
				std::format("Map loaded: {} ({:.1f} MB) in {:.1f} s.", fileName.GetFullName().utf8_string(), megabytes, load_seconds)
			);
			spdlog::info("Map loaded: {} ({:.1f} MB) in {:.1f} s", fileName.GetFullName().utf8_string(), megabytes, load_seconds);
		}
	}
	return true;
}

void EditorManager::DoCut() {
	if (!g_gui.IsSelectionMode()) {
		return;
	}

	Editor* editor = GetCurrentEditor();
	if (!editor) {
		return;
	}

	editor->copybuffer.cut(*editor, g_gui.GetCurrentFloor());
	g_gui.RefreshView();
	g_gui.root->UpdateMenubar();
}

void EditorManager::DoCopy() {
	if (!g_gui.IsSelectionMode()) {
		return;
	}

	Editor* editor = GetCurrentEditor();
	if (!editor) {
		return;
	}

	editor->copybuffer.copy(*editor, g_gui.GetCurrentFloor());
	g_gui.RefreshView();
	g_gui.root->UpdateMenubar();
}

void EditorManager::DoPaste() {
	MapTab* mapTab = GetCurrentMapTab();
	if (mapTab) {
		g_gui.copybuffer.paste(*mapTab->GetEditor(), mapTab->GetCanvas()->GetCursorPosition());
	}
}

void EditorManager::PreparePaste() {
	Editor* editor = GetCurrentEditor();
	if (editor && editor->copybuffer.confirmSameItems()) {
		g_gui.SetSelectionMode();
		editor->selection.start();
		editor->selection.clear();
		editor->selection.finish();
		StartPasting();
		g_gui.RefreshView();
	}
}

void EditorManager::StartPasting() {
	MapTab* mapTab = g_gui.GetCurrentMapTab();
	if (mapTab) {
		g_gui.pasting = true;
		g_gui.SetCurrentMapSecondaryMap(&g_gui.copybuffer.getBufferMap());
	}
}

void EditorManager::EndPasting() {
	if (g_gui.pasting) {
		g_gui.pasting = false;
		g_gui.SetCurrentMapSecondaryMap(nullptr);
	}
}

bool EditorManager::CanUndo() {
	Editor* editor = GetCurrentEditor();
	return (editor && editor->actionQueue->canUndo());
}

bool EditorManager::CanRedo() {
	Editor* editor = GetCurrentEditor();
	return (editor && editor->actionQueue->canRedo());
}

bool EditorManager::DoUndo() {
	Editor* editor = GetCurrentEditor();
	if (editor && editor->actionQueue->canUndo()) {
		editor->actionQueue->undo();
		if (!editor->selection.empty()) {
			g_gui.SetSelectionMode();
		}
		g_status.SetStatusText("Undo action");
		g_gui.UpdateMinimap();
		g_gui.UpdateZonePalette(0);
		g_gui.UpdateHousePalette(0);
		g_gui.root->UpdateMenubar();
		g_gui.root->Refresh();
		return true;
	}
	return false;
}

bool EditorManager::DoRedo() {
	Editor* editor = GetCurrentEditor();
	if (editor && editor->actionQueue->canRedo()) {
		editor->actionQueue->redo();
		if (!editor->selection.empty()) {
			g_gui.SetSelectionMode();
		}
		g_status.SetStatusText("Redo action");
		g_gui.UpdateMinimap();
		g_gui.UpdateZonePalette(0);
		g_gui.UpdateHousePalette(0);
		g_gui.root->UpdateMenubar();
		g_gui.root->Refresh();
		return true;
	}
	return false;
}
