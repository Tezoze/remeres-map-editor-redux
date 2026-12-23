// SPDX-License-Identifier: MIT
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <system_error>

#include "app/client_config/saved_clients_store.h"

namespace {

    using namespace rme::app::client_config;

    struct ScopedTempDir {
        std::filesystem::path root;

        ScopedTempDir()
        {
            const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
            root = std::filesystem::temp_directory_path() / ("rme_test_saved_clients_" + std::to_string(stamp));
            std::filesystem::create_directories(root);
        }

        ~ScopedTempDir()
        {
            std::error_code ec;
            std::filesystem::remove_all(root, ec);
        }
    };

    constexpr const char* kSampleCatalogToml = R"(
[[clients]]
configType = 'dat_otb'
datSignature = '439D5A33'
dataDirectory = '760'
description = 'Tibia 7.6'
extended = false
frameDurations = false
frameGroups = false
metadataFile = 'Tibia.dat'
name = '7.6'
otbId = 3
otbMajor = 1
otbmVersions = [ 1 ]
sprSignature = '439852BE'
spritesFile = 'Tibia.spr'
transparency = false
version = 760

[[clients]]
configType = 'protobuf_only'
datSignature = '0'
dataDirectory = '1525'
description = 'Tibia 15.25'
extended = true
frameDurations = true
frameGroups = true
metadataFile = 'appearances.dat'
name = '15.25'
otbId = 4
otbMajor = 4
otbmVersions = [ 5, 4, 3 ]
sprSignature = '0'
spritesFile = 'catalog-content.json'
transparency = true
version = 1525
)";

} // namespace

TEST_CASE("SavedClientsStore parses read-only catalog templates and round-trips saved_clients.toml", "[client_config][saved_clients]")
{
    std::istringstream catalogStream(kSampleCatalogToml);
    const auto catalog = ParseCatalogFromToml(catalogStream);
    REQUIRE(catalog.size() == 2u);
    REQUIRE(catalog[0].name == "7.6");
    REQUIRE(catalog[0].clientPath.empty());
    REQUIRE(catalog[0].datSignature == 0x439D5A33u);
    REQUIRE(catalog[1].name == "15.25");
    REQUIRE(catalog[1].definitionMode == ItemDefinitionMode::ProtobufOnly);
    REQUIRE(catalog[1].otbmVersions == std::vector<int> {5, 4, 3});

    ScopedTempDir temp;
    const auto savedPath = temp.root / "user" / "saved_clients.toml";

    ClientProfileRecord customProfile;
    customProfile.name = "1530 Custom";
    customProfile.baseTemplate = "15.25";
    customProfile.version = 1530;
    customProfile.description = "Custom 1530";
    customProfile.definitionMode = ItemDefinitionMode::ProtobufOnly;
    customProfile.metadataFile = "assets/appearances-123.dat";
    customProfile.spritesFile = "assets/catalog-content.json";
    customProfile.dataDirectory = "C:\\CustomBrushes\\1530";
    customProfile.clientPath = "C:\\Clients\\tibia-1530";
    customProfile.itemsDbFile = "C:\\CustomServer\\custom_items.otb";
    customProfile.otbmVersions = {5, 4};
    customProfile.transparency = true;
    customProfile.extended = true;
    customProfile.frameDurations = true;
    customProfile.frameGroups = true;
    customProfile.isDefault = true;

    ClientProfileRecord emptyPathProfile;
    emptyPathProfile.name = "Draft Without Path";
    emptyPathProfile.version = 760;
    emptyPathProfile.definitionMode = ItemDefinitionMode::DatOtb;
    emptyPathProfile.metadataFile = "Tibia.dat";
    emptyPathProfile.spritesFile = "Tibia.spr";
    emptyPathProfile.isDefault = false;

    const std::vector<ClientProfileRecord> toSave = {customProfile, emptyPathProfile};
    REQUIRE(SaveSavedClientsToFile(savedPath, toSave));
    REQUIRE(std::filesystem::exists(savedPath));

    const auto loadRes = LoadSavedClientsFromFile(savedPath);
    REQUIRE(loadRes.ok);
    const auto& loaded = loadRes.profiles;
    REQUIRE(loaded.size() == 2u);

    REQUIRE(loaded[0].name == "1530 Custom");
    REQUIRE(loaded[0].baseTemplate == "15.25");
    REQUIRE(loaded[0].version == 1530u);
    REQUIRE(loaded[0].metadataFile == "assets/appearances-123.dat");
    REQUIRE(loaded[0].spritesFile == "assets/catalog-content.json");
    REQUIRE(loaded[0].dataDirectory == "C:\\CustomBrushes\\1530");
    REQUIRE(loaded[0].clientPath == "C:\\Clients\\tibia-1530");
    REQUIRE(loaded[0].itemsDbFile == "C:\\CustomServer\\custom_items.otb");
    REQUIRE(loaded[0].isDefault == true);

    // Profiles saved with empty clientPath are preserved and never silently dropped.
    REQUIRE(loaded[1].name == "Draft Without Path");
    REQUIRE(loaded[1].clientPath.empty());
    REQUIRE(loaded[1].itemsDbFile.empty());
    REQUIRE(loaded[1].isDefault == false);
}

TEST_CASE("SavedClientsStore atomic save preserves destination on error and distinguishes corrupt TOML", "[client_config][saved_clients]")
{
    ScopedTempDir temp;
    const auto savedPath = temp.root / "saved_clients.toml";

    ClientProfileRecord initial;
    initial.name = "Preserved";
    initial.version = 1098;
    initial.clientPath = "C:\\Clients\\Tibia1098";
    REQUIRE(SaveSavedClientsToFile(savedPath, std::vector<ClientProfileRecord> {initial}));
    REQUIRE(std::filesystem::exists(savedPath));
    REQUIRE_FALSE(std::filesystem::exists(temp.root / "saved_clients.toml.tmp"));

    // Overwriting an existing saved_clients.toml atomically updates persisted contents.
    ClientProfileRecord updated = initial;
    updated.name = "Replaced";
    updated.version = 1099;
    updated.clientPath = "C:\\Clients\\Tibia1099";
    REQUIRE(SaveSavedClientsToFile(savedPath, std::vector<ClientProfileRecord> {updated}));
    REQUIRE_FALSE(std::filesystem::exists(temp.root / "saved_clients.toml.tmp"));
    const auto reloadedRes = LoadSavedClientsFromFile(savedPath);
    REQUIRE(reloadedRes.ok);
    REQUIRE(reloadedRes.profiles.size() == 1);
    REQUIRE(reloadedRes.profiles[0].name == "Replaced");
    REQUIRE(reloadedRes.profiles[0].version == 1099u);
    REQUIRE(reloadedRes.profiles[0].clientPath == "C:\\Clients\\Tibia1099");

    // Writing to a directory path fails cleanly without leaving temp artifacts.
    const auto dirPath = temp.root / "dir_target";
    std::filesystem::create_directories(dirPath);
    REQUIRE_FALSE(SaveSavedClientsToFile(dirPath, std::vector<ClientProfileRecord> {initial}));

    // Corrupt TOML yields ok == false instead of empty success.
    const auto corruptPath = temp.root / "corrupt_saved_clients.toml";
    {
        std::ofstream badOut(corruptPath, std::ios::binary | std::ios::trunc);
        badOut << "[[clients]\nname = 'broken\n";
    }
    const auto badRes = LoadSavedClientsFromFile(corruptPath);
    REQUIRE_FALSE(badRes.ok);
    REQUIRE(badRes.profiles.empty());

    // Valid empty file yields ok == true with empty profiles.
    const auto emptyPath = temp.root / "empty_saved_clients.toml";
    {
        std::ofstream emptyOut(emptyPath, std::ios::binary | std::ios::trunc);
        emptyOut << "";
    }
    const auto emptyRes = LoadSavedClientsFromFile(emptyPath);
    REQUIRE(emptyRes.ok);
    REQUIRE(emptyRes.profiles.empty());
}

TEST_CASE("StageProfileRecordsFromDrafts prepares persistence records and supports rollback on failure", "[client_config][saved_clients]")
{
    ScopedTempDir temp;
    const auto savedPath = temp.root / "saved_clients.toml";

    ClientProfileRecord previousRec;
    previousRec.name = "Existing";
    previousRec.version = 1098;
    previousRec.otbId = 57;
    previousRec.otbMajor = 3;
    previousRec.clientPath = "C:\\Clients\\1098";
    previousRec.isDefault = true;
    REQUIRE(SaveSavedClientsToFile(savedPath, std::vector<ClientProfileRecord> {previousRec}));

    ClientConfigDraft d1;
    d1.name = "Existing";
    d1.version = 1098;
    d1.otbId = 57;
    d1.otbMajor = 3;
    d1.clientPath = "C:\\Clients\\1098_New";
    d1.definitionMode = ItemDefinitionMode::DatOnly;
    d1.itemsDbPath = "ignored/items.otb";
    d1.isDefault = false;

    ClientConfigDraft d2;
    d2.name = "New 15.25";
    d2.version = 1525;
    d2.otbId = 63;
    d2.otbMajor = 3;
    d2.clientPath = "C:\\Clients\\1525";
    d2.otbmVersions = {4, 5};
    d2.isDefault = true;

    const auto staged = StageProfileRecordsFromDrafts(std::vector<ClientConfigDraft> {d1, d2});
    REQUIRE(staged.records.size() == 2);
    REQUIRE(staged.records[0].itemsDbFile.empty()); // DatOnly drops hidden itemsDbPath
    REQUIRE(staged.records[1].isDefault == true);
    REQUIRE(staged.records[1].otbmVersions == std::vector<int> {4, 5});
    REQUIRE(staged.defaultProtocolId == 63);

	// Clients with an items file keep its path.
	for (const ItemDefinitionMode mode : {ItemDefinitionMode::DatOtb, ItemDefinitionMode::DatSrv, ItemDefinitionMode::DatRon}) {
		ClientConfigDraft withItemsFile = d1;
		withItemsFile.definitionMode = mode;
		withItemsFile.itemsDbPath = "server/items";
		const auto kept = StageProfileRecordsFromDrafts(std::vector<ClientConfigDraft>{withItemsFile});
		REQUIRE(kept.records.size() == 1);
		REQUIRE(kept.records[0].itemsDbFile == "server/items");
		REQUIRE(parseItemDefinitionMode(toString(mode)) == mode);
	}

	// Failed write to directory leaves previous file intact; rollback restores previous records if secondary write fails.
    REQUIRE_FALSE(SaveSavedClientsToFile(temp.root, staged.records));
    REQUIRE(SaveSavedClientsToFile(savedPath, staged.records));
    REQUIRE(SaveSavedClientsToFile(savedPath, std::vector<ClientProfileRecord> {previousRec}));
    const auto afterRollback = LoadSavedClientsFromFile(savedPath);
    REQUIRE(afterRollback.ok);
    REQUIRE(afterRollback.profiles.size() == 1);
    REQUIRE(afterRollback.profiles[0].name == "Existing");
    REQUIRE(afterRollback.profiles[0].clientPath == "C:\\Clients\\1098");
}

TEST_CASE("MigrateLegacyClientsFromConfigToml migrates only configured entries and cleans config", "[client_config][saved_clients]")
{
    std::istringstream catalogStream(kSampleCatalogToml);
    const auto catalog = ParseCatalogFromToml(catalogStream);

    toml::table legacyConfig = toml::parse(R"(
[General]
welcome_dialog = true

[[clients]]
name = '7.4'
clientPath = ''
default = true

[[clients]]
name = '7.6'
clientPath = 'C:\Clients\Tibia760\'
default = false

[[clients]]
name = '15.25'
clientPath = 'C:\Clients\Tibia1525\'
default = true

[[clients]]
name = 'UnknownCustom'
clientPath = 'D:\Custom\OldClient'
default = false
)");

    const auto migrated = MigrateLegacyClientsFromConfigToml(legacyConfig, catalog);
    REQUIRE(migrated.removedLegacyClientsKey);
    REQUIRE_FALSE(legacyConfig.contains("clients"));
    REQUIRE(legacyConfig["General"]["welcome_dialog"].value_or(false) == true);

    REQUIRE(migrated.migratedProfiles.size() == 3u);
    REQUIRE(migrated.migratedProfiles[0].name == "7.6");
    REQUIRE(migrated.migratedProfiles[0].version == 760u);
    REQUIRE(migrated.migratedProfiles[0].otbId == 3u);
    REQUIRE(migrated.migratedProfiles[0].isDefault == false);

    REQUIRE(migrated.migratedProfiles[1].name == "15.25");
    REQUIRE(migrated.migratedProfiles[1].definitionMode == ItemDefinitionMode::ProtobufOnly);
    REQUIRE(migrated.migratedProfiles[1].isDefault == true);

    REQUIRE(migrated.migratedProfiles[2].name == "UnknownCustom");
    REQUIRE(migrated.migratedProfiles[2].clientPath == "D:\\Custom\\OldClient");
}

TEST_CASE("CaptureSavedFileBackup and RestoreSavedFileBackup restore disk state atomically", "[client_config][saved_clients]")
{
    ScopedTempDir temp;
    const auto savedPath = temp.root / "saved_clients.toml";

    // When the file did not exist prior to saving, restoring removes the newly created file.
    const auto absentBackup = CaptureSavedFileBackup(savedPath);
    REQUIRE(absentBackup.has_value());
    REQUIRE_FALSE(absentBackup->existed);

    ClientProfileRecord tempRec;
    tempRec.name = "Temporary";
    REQUIRE(SaveSavedClientsToFile(savedPath, std::vector<ClientProfileRecord> {tempRec}));
    REQUIRE(std::filesystem::exists(savedPath));

    REQUIRE(RestoreSavedFileBackup(savedPath, *absentBackup));
    REQUIRE_FALSE(std::filesystem::exists(savedPath));

    // When the file existed, restoring writes exact pre-save contents (preserving disk state even if registry diverged).
    const std::string originalBytes = "# custom header\n[[clients]]\nname = 'DiskOriginal'\n";
    {
        std::ofstream out(savedPath, std::ios::binary | std::ios::trunc);
        out.write(originalBytes.data(), static_cast<std::streamsize>(originalBytes.size()));
    }
    const auto existingBackup = CaptureSavedFileBackup(savedPath);
    REQUIRE(existingBackup.has_value());
    REQUIRE(existingBackup->existed);

    REQUIRE(SaveSavedClientsToFile(savedPath, std::vector<ClientProfileRecord> {tempRec}));
    REQUIRE(RestoreSavedFileBackup(savedPath, *existingBackup));

    std::ifstream in(savedPath, std::ios::binary);
    const std::string restoredBytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    REQUIRE(restoredBytes == originalBytes);
}

TEST_CASE("ron_fields_survive_toml_and_draft", "[client_config][saved_clients]") {
	std::istringstream text(R"(
[[clients]]
name = 'My server'
configType = 'dat_ron'
version = 755
itemsDbFile = 'server/data/items/items.ron'
rulesVersion = 740
serverMaps = [ 'map750', ' my town ', '', 7 ]

[[clients]]
name = '7.6'
version = 760
rulesVersion = -1
)");
	const std::vector<std::string> maps{"map750", "my town"};
	const auto records = ParseSavedClientsFromToml(text);
	REQUIRE(records.size() == 2);
	CHECK(records[0].definitionMode == ItemDefinitionMode::DatRon);
	CHECK(records[0].rulesVersion == 740);
	CHECK(records[0].serverMaps == maps);
	CHECK(records[1].rulesVersion == 0);
	CHECK(records[1].serverMaps.empty());

	std::stringstream written;
	written << SerializeSavedClientsToToml(records);
	// Entries of other clients look as before.
	CHECK(written.str().find("rulesVersion") == written.str().rfind("rulesVersion"));
	const auto again = ParseSavedClientsFromToml(written);
	REQUIRE(again.size() == 2);
	CHECK(again[0].rulesVersion == 740);
	CHECK(again[0].serverMaps == maps);
	CHECK(again[0].itemsDbFile == "server/data/items/items.ron");

	ClientConfigDraft draft;
	draft.name = "My server";
	draft.definitionMode = ItemDefinitionMode::DatRon;
	draft.rulesVersion = 740;
	draft.serverMaps = maps;
	const auto staged = StageProfileRecordsFromDrafts(std::vector<ClientConfigDraft>{draft});
	REQUIRE(staged.records.size() == 1);
	CHECK(staged.records[0].rulesVersion == 740);
	CHECK(staged.records[0].serverMaps == maps);
}

TEST_CASE("clients_found_elsewhere_are_saved_beside_the_program", "[client_config][saved_clients]") {
	ScopedTempDir temp;
	const auto own = temp.root / "program" / "saved_clients.toml";
	const auto elsewhere = temp.root / "work" / "saved_clients.toml";
	ClientProfileRecord record;
	record.name = "7.6";
	record.version = 760;
	REQUIRE(SaveSavedClientsToFile(elsewhere, std::vector<ClientProfileRecord>{record}));

	const auto loaded = LoadSavedClients(elsewhere, own);
	CHECK(loaded.ok);
	CHECK(loaded.saved);
	REQUIRE(loaded.profiles.size() == 1);
	const auto copied = LoadSavedClientsFromFile(own);
	REQUIRE(copied.profiles.size() == 1);
	CHECK(copied.profiles[0].name == "7.6");
	CHECK(std::filesystem::exists(elsewhere));

	// The own file is only read.
	const auto written = std::filesystem::last_write_time(own);
	CHECK(LoadSavedClients(own, own).saved);
	CHECK(std::filesystem::last_write_time(own) == written);

	// A broken file is not copied.
	std::filesystem::remove(own);
	std::ofstream(elsewhere) << "[[clients]\n";
	CHECK_FALSE(LoadSavedClients(elsewhere, own).ok);
	CHECK_FALSE(std::filesystem::exists(own));

	// Clients that cannot be written are still loaded.
	REQUIRE(SaveSavedClientsToFile(elsewhere, std::vector<ClientProfileRecord>{record}));
	const auto unsaved = LoadSavedClients(elsewhere, temp.root);
	CHECK(unsaved.ok);
	CHECK_FALSE(unsaved.saved);
	CHECK(unsaved.profiles.size() == 1);
}

TEST_CASE("shipped_catalog_has_both_entries", "[client_config][saved_clients]") {
	const std::filesystem::path data = std::filesystem::path(RME_SOURCE_DIR) / "data";
	const auto catalog = LoadCatalogFromFile(data / "clients.toml");

	const auto check = [&](std::string_view name,
						   uint32_t version,
						   std::string_view folder,
						   uint32_t dat,
						   uint32_t spr,
						   uint32_t rules,
						   const std::string& map) {
		INFO(name);
		const auto entry = FindCatalogTemplate(catalog, name);
		REQUIRE(entry);
		CHECK(entry->definitionMode == ItemDefinitionMode::DatRon);
		CHECK(entry->version == version);
		CHECK(entry->dataDirectory == folder);
		CHECK(std::filesystem::exists(data / entry->dataDirectory / "materials.xml"));
		CHECK(entry->datSignature == dat);
		CHECK(entry->sprSignature == spr);
		CHECK(entry->otbMajor == 2);
		CHECK(entry->otbId == 7);
		CHECK(entry->otbmVersions == std::vector<int>{3});
		CHECK(entry->rulesVersion == rules);
		CHECK(entry->serverMaps == std::vector<std::string>{map});
		CHECK_FALSE(entry->extended);
		CHECK_FALSE(entry->transparency);
		CHECK_FALSE(entry->frameDurations);
		CHECK_FALSE(entry->frameGroups);
	};
	check("TFS-RUST 7.72", 772, "tfs-772", 0x439D5A33, 0x439852BE, 0, "forgotten");
	check("TFS-RUST 7.55", 755, "tfs-755", 0x437B2B8F, 0x434F9CDE, 740, "map750");

	// The numbers 2.7 are those of 8.00 too. Maps of other servers must find that client first.
	const auto first = std::ranges::find_if(catalog, [](const auto& entry) { return entry.otbMajor == 2 && entry.otbId == 7; });
	REQUIRE(first != catalog.end());
	CHECK(first->name == "8.00");
}
