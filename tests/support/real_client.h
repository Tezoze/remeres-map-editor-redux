#ifndef RME_TESTS_SUPPORT_REAL_CLIENT_H_
#define RME_TESTS_SUPPORT_REAL_CLIENT_H_

#include "app/client_config/saved_clients_store.h"
#include "app/client_version.h"
#include "app/managers/version_manager.h"
#include "app/settings.h"
#include "item_definitions/core/item_definition_store.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace rme::test {

	/// A client of data/clients.toml with the files of the user, as the client window sets it up.
	struct RealClient {
		std::string name;

		RealClient(std::string client, const std::filesystem::path& folder, const std::filesystem::path& data) : name(std::move(client)) {
			g_settings.setDefaults();
			const std::filesystem::path shipped = std::filesystem::path(RME_SOURCE_DIR) / "data";
			const auto records = rme::app::client_config::LoadCatalogFromFile(shipped / "clients.toml");
			const auto record = std::ranges::find(records, name, &rme::app::client_config::ClientProfileRecord::name);
			REQUIRE(record != records.end());
			const OtbVersion otb{name, static_cast<OtbFormatVersion>(record->otbMajor), static_cast<OtbVersionID>(record->otbId)};
			auto version = std::make_unique<ClientVersion>(otb, name, wxString((shipped / record->dataDirectory).wstring()));
			version->setVersion(record->version);
			version->setConfigType("dat_ron");
			version->setClientData(
				record->datSignature,
				record->sprSignature,
				ClientVersion::getDatFormatForVersion(static_cast<int>(record->version))
			);
			version->setMetadataFile(record->metadataFile);
			version->setSpritesFile(record->spritesFile);
			version->setItemsDbFile((data / "items" / "items.ron").string());
			version->setRulesVersion(record->rulesVersion);
			version->setClientPath(FileName::DirName(wxString(folder.wstring())));
			ClientVersion::addVersion(std::move(version));

			wxString error;
			std::vector<std::string> warnings;
			const bool loaded = g_version.LoadVersion(name, error, warnings, true);
			INFO(error.utf8_string());
			REQUIRE(loaded);
		}
		~RealClient() {
			g_version.UnloadVersion();
			ClientVersion::removeVersion(name);
			g_item_definitions.clear();
		}
		RealClient(const RealClient&) = delete;
		RealClient& operator=(const RealClient&) = delete;
	};

} // namespace rme::test

#endif // RME_TESTS_SUPPORT_REAL_CLIENT_H_
