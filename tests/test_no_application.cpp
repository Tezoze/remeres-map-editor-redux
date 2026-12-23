#include "app/application.h"
#include "app/client_version.h"
#include "app/managers/version_manager.h"
#include "app/settings.h"
#include "editor/persistence/crash_marker.h"
#include "ui/dialog_util.h"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <format>
#include <memory>
#include <string>
#include <vector>

Application& wxGetApp() {
	static Application* application = nullptr;
	return *application;
}

void Application::Unload() {}

namespace fs = std::filesystem;

// Nothing here may create an application: a dialog has nobody to ask then.

TEST_CASE("without_an_application_a_dialog_is_cancelled") {
	REQUIRE(wxTheApp == nullptr);
	g_settings.setDefaults();

	CHECK(DialogUtil::PopupDialog("Title", "Text", wxOK) == wxID_CANCEL);
	CHECK(DialogUtil::PopupDialog(nullptr, "Title", "Text", wxYES_NO) == wxID_CANCEL);
	CHECK_FALSE(DialogUtil::ConfirmDialog("Title", "Text", "Do it"));
	CHECK_FALSE(DialogUtil::ChoiceDialog(nullptr, "Title", "Text", {"one", "two"}, 0));
	CHECK_FALSE(DialogUtil::FolderDialog("Title"));
	DialogUtil::ListDialog("Title", {"one", "two"});
	DialogUtil::LoadWarningsDialog("Title", {"one", "two"});
	DialogUtil::ShowTextBox("Title", "Text");
}

TEST_CASE("without_an_application_a_missing_client_folder_is_an_error") {
	REQUIRE(wxTheApp == nullptr);
	g_settings.setDefaults();
	const std::string name = "moved client";
	const fs::path folder = fs::temp_directory_path() / std::format("rme-no-such-client-{}", CrashMarker::CurrentProcessId());
	REQUIRE_FALSE(fs::exists(folder));
	auto version = std::make_unique<ClientVersion>(OtbVersion{name, OTB_VERSION_1, 772}, name, "772");
	version->setClientPath(FileName::DirName(wxString(folder.wstring())));
	ClientVersion::addVersion(std::move(version));

	wxString error;
	std::vector<std::string> warnings;
	const bool loaded = g_version.LoadVersion(name, error, warnings);
	const std::string kept = ClientVersion::get(name)->getClientPath().GetFullPath().utf8_string();
	ClientVersion::removeVersion(name);

	CHECK_FALSE(loaded);
	CHECK(error.utf8_string().contains(name));
	CHECK(kept.contains(folder.filename().string()));
}
