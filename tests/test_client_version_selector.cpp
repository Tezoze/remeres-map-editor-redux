// SPDX-License-Identifier: MIT
#include <catch2/catch_test_macros.hpp>

#include "app/client_config/client_version_selector.h"

using namespace rme::app::client_config;

TEST_CASE("SelectMatchingItemsVersionOrCatalog and SelectBestMatchOrCatalog prefer saved then catalog", "[client_config][selector]")
{
    const std::vector<ClientVersionCandidate> saved = {
        {"Unconfigured 10.98", 3, 57, true, false},
        {"Configured 10.98", 3, 57, true, true},
    };
    const std::vector<ClientVersionCandidate> catalog = {
        {"Catalog 10.98", 3, 57, true, false},
        {"Catalog 13.20", 3, 64, true, false},
    };

    const auto itemsHit = SelectMatchingItemsVersionOrCatalog(saved, catalog, 3, 57);
    REQUIRE(itemsHit.has_value());
    REQUIRE_FALSE(itemsHit->fromCatalog);
    REQUIRE(itemsHit->index == 1u); // Prefers configured profile in saved list

    const auto catalogItemsHit = SelectMatchingItemsVersionOrCatalog(saved, catalog, 3, 64);
    REQUIRE(catalogItemsHit.has_value());
    REQUIRE(catalogItemsHit->fromCatalog);
    REQUIRE(catalogItemsHit->index == 1u);

    const auto bestHit = SelectBestMatchOrCatalog(saved, catalog, 57, "Configured 10.98");
    REQUIRE(bestHit.has_value());
    REQUIRE_FALSE(bestHit->fromCatalog);
    REQUIRE(bestHit->index == 1u);

    const auto catalogBestHit = SelectBestMatchOrCatalog(saved, catalog, 64);
    REQUIRE(catalogBestHit.has_value());
    REQUIRE(catalogBestHit->fromCatalog);
    REQUIRE(catalogBestHit->index == 1u);

    REQUIRE_FALSE(SelectMatchingItemsVersionOrCatalog(saved, catalog, 9, 999).has_value());
    REQUIRE_FALSE(SelectBestMatchOrCatalog(saved, catalog, 999).has_value());
}

TEST_CASE("SelectMapConversionTargetId follows preferred -> exact items -> best match order", "[client_config][selector]")
{
    const std::vector<ClientVersionCandidate> saved = {
        {"10.98 Standard", 3, 57, true, true},
        {"10.98 Custom", 3, 57, true, true},
        {"10.98 Legacy Items", 2, 57, true, false},
    };

    // 1. Explicit preferred profile wins over first list order match.
    REQUIRE(SelectMapConversionTargetId(saved, "10.98 Custom", 3, 57) == "10.98 Custom");

    // 2. Unknown preferred falls back to exact items major + client ID.
    REQUIRE(SelectMapConversionTargetId(saved, "Missing", 2, 57) == "10.98 Legacy Items");

    // 3. Mismatched major falls back to best match for client ID.
    REQUIRE(SelectMapConversionTargetId(saved, "", 9, 57, "10.98 Custom") == "10.98 Custom");

    // 4. Unknown client ID yields nullopt.
    REQUIRE_FALSE(SelectMapConversionTargetId(saved, "", 3, 999).has_value());
}

TEST_CASE("SelectInitialMapPropertyVersionId preserves compatible loaded profile", "[client_config][selector]")
{
    const std::vector<ClientVersionCandidate> saved = {
        {"10.98 Standard (OTBM3)", 3, 57, true, true},
        {"10.98 Canary (OTBM4 only)", 3, 57, true, true},
    };
    const ClientVersionCandidate loaded {"10.98 Canary (OTBM4 only)", 3, 57, true, true};

    // Even when another compatible profile appears earlier or OTBM filtering would hide loaded, loaded wins.
    const auto selected = SelectInitialMapPropertyVersionId(saved, loaded, 3, 57);
    REQUIRE(selected == "10.98 Canary (OTBM4 only)");

    // When loaded has different items/client version, map's items/client chooses matching profile.
    REQUIRE(SelectInitialMapPropertyVersionId(saved, loaded, 3, 57) == "10.98 Canary (OTBM4 only)");
    const ClientVersionCandidate loadedOther {"7.6", 1, 3, true, true};
    REQUIRE(SelectInitialMapPropertyVersionId(saved, loadedOther, 3, 57) == "10.98 Standard (OTBM3)");
}

TEST_CASE("SelectNewMapClientId prefers the Welcome Screen selection over the default profile", "[client_config][selector]") {
	const std::vector<ClientVersionCandidate> saved = {
		{"8.60", 1, 20, true, true},
		{"10.98", 3, 57, true, true},
	};

	// Selected saved profile wins over the default one.
	REQUIRE(SelectNewMapClientId(saved, "8.60", "10.98") == "8.60");

	// No selection (File > New, toolbar, startup) keeps the default profile.
	REQUIRE(SelectNewMapClientId(saved, "", "10.98") == "10.98");

	// A selection that is no longer saved falls back to the default profile.
	REQUIRE(SelectNewMapClientId(saved, "Removed", "10.98") == "10.98");

	// Neither names a saved profile: the caller falls back to the protocol setting.
	REQUIRE_FALSE(SelectNewMapClientId(saved, "Removed", "").has_value());
	REQUIRE_FALSE(SelectNewMapClientId({}, "8.60", "10.98").has_value());
}

TEST_CASE("SelectNewestMapVersion picks the highest supported OTBM version", "[client_config][selector]") {
	enum class TestMapVersion { Otbm1 = 0, Otbm2 = 1, Otbm3 = 2, Otbm4 = 3 };

	const std::vector<TestMapVersion> unordered = {TestMapVersion::Otbm2, TestMapVersion::Otbm4, TestMapVersion::Otbm3};
	REQUIRE(SelectNewestMapVersion<TestMapVersion>(unordered) == TestMapVersion::Otbm4);

	const std::vector<TestMapVersion> single = {TestMapVersion::Otbm1};
	REQUIRE(SelectNewestMapVersion<TestMapVersion>(single) == TestMapVersion::Otbm1);

	// A profile without listed OTBM versions yields nothing; the caller picks its fallback.
	REQUIRE_FALSE(SelectNewestMapVersion<TestMapVersion>({}).has_value());

	static_assert(!SelectNewestMapVersion<int>(std::span<const int>{}).has_value());
	static_assert(SelectNewestMapVersion<int>(std::span<const int>{}).value_or(-1) == -1);
}

namespace {

	const ClientVersionCandidate kStandard800{.id = "8.00", .otbMajor = 2, .otbId = 7, .hasConfiguredPath = true};
	const ClientVersionCandidate kServer772{
		.id = "TFS-RUST 7.72",
		.otbMajor = 2,
		.otbId = 7,
		.hasConfiguredPath = true,
		.usesItemsRon = true,
		.serverMaps = {"forgotten"},
	};
	const ClientVersionCandidate kServer755{
		.id = "TFS-RUST 7.55",
		.otbMajor = 2,
		.otbId = 7,
		.hasConfiguredPath = true,
		.usesItemsRon = true,
		.serverMaps = {"map750", "old town"},
	};

} // namespace

TEST_CASE("picks_client_by_map_name", "[client_config][selector]") {
	const std::vector<ClientVersionCandidate> saved = {kStandard800, kServer772, kServer755};
	CHECK(SelectServerMapProfileId(saved, "forgotten") == "TFS-RUST 7.72");
	CHECK(SelectServerMapProfileId(saved, "map750") == "TFS-RUST 7.55");
	CHECK(SelectServerMapProfileId(saved, "old town") == "TFS-RUST 7.55");

	// The only client that can read it takes a map with any name.
	const std::vector<ClientVersionCandidate> one = {kStandard800, kServer772};
	CHECK(SelectServerMapProfileId(one, "my town") == "TFS-RUST 7.72");

	// The name still decides when that client has no folder yet: the user is told to set it up.
	auto no_folder = kServer755;
	no_folder.hasConfiguredPath = false;
	const std::vector<ClientVersionCandidate> half = {kServer772, no_folder};
	CHECK(SelectServerMapProfileId(half, "map750") == "TFS-RUST 7.55");
	CHECK(SelectServerMapProfileId(half, "my town") == "TFS-RUST 7.72");
	CHECK(ServerMapClients(half) == std::vector<size_t>{0});

	// A list of maps means nothing for another kind of client.
	auto listed = kStandard800;
	listed.serverMaps = {"forgotten"};
	CHECK_FALSE(SelectServerMapProfileId(std::vector{listed}, "forgotten"));
	CHECK_FALSE(SelectServerMapProfileId({}, "forgotten"));
}

TEST_CASE("never_matches_ron_client_by_numbers", "[client_config][selector]") {
	const std::vector<ClientVersionCandidate> saved = {kServer772, kStandard800};
	CHECK(FindMatchingItemsVersionIndex(saved, 2, 7) == 1);
	CHECK(FindBestMatchVersionIndex(saved, 7, "TFS-RUST 7.72") == 1);

	const std::vector<ClientVersionCandidate> only_ron = {kServer772, kServer755};
	CHECK_FALSE(FindMatchingItemsVersionIndex(only_ron, 2, 7));
	CHECK_FALSE(FindBestMatchVersionIndex(only_ron, 7, "TFS-RUST 7.72"));
	const auto from_catalog = SelectMatchingItemsVersionOrCatalog(only_ron, saved, 2, 7);
	REQUIRE(from_catalog);
	CHECK(from_catalog->fromCatalog);
	CHECK(from_catalog->index == 1);
	CHECK_FALSE(SelectBestMatchOrCatalog(only_ron, only_ron, 7));

	// Chosen by name it is used, and Map Properties shows the client that is loaded.
	CHECK(SelectMapConversionTargetId(saved, "TFS-RUST 7.72", 2, 7) == "TFS-RUST 7.72");
	CHECK(SelectMapConversionTargetId(saved, "", 2, 7) == "8.00");
	CHECK(SelectInitialMapPropertyVersionId(saved, kServer772, 2, 7) == "TFS-RUST 7.72");
}

TEST_CASE("asks_when_two_ron_clients_fit", "[client_config][selector]") {
	const std::vector<ClientVersionCandidate> saved = {kStandard800, kServer772, kServer755};
	CHECK_FALSE(SelectServerMapProfileId(saved, "my town"));
	CHECK(ServerMapClients(saved) == std::vector<size_t>{1, 2});

	auto view860 = kServer772;
	view860.id = "TFS-RUST 8.60";
	CHECK_FALSE(SelectServerMapProfileId(std::vector{kServer772, view860}, "forgotten"));
}

TEST_CASE("remembers_one_client_for_a_server_map", "[client_config][selector]") {
	auto copy = kServer772;
	copy.id = "TFS-RUST 7.72 (copy)";
	copy.serverMaps = {"old town", "forgotten", "forgotten"};
	auto standard = kStandard800;
	standard.serverMaps = {"forgotten"};
	const std::vector<ClientVersionCandidate> before = {standard, kServer772, copy};
	REQUIRE_FALSE(SelectServerMapProfileId(before, "forgotten"));

	for (const std::string& chosen : {kServer772.id, copy.id}) {
		auto saved = before;
		AssignServerMap(saved, chosen, "forgotten");
		CHECK(SelectServerMapProfileId(saved, "forgotten") == chosen);
		CHECK(saved[0].serverMaps == standard.serverMaps);

		const auto once = saved;
		AssignServerMap(saved, chosen, "forgotten");
		for (size_t i = 0; i < saved.size(); ++i) {
			CHECK(saved[i].serverMaps == once[i].serverMaps);
		}
	}

	auto saved = before;
	AssignServerMap(saved, kServer772.id, "forgotten");
	CHECK(saved[1].serverMaps == std::vector<std::string>{"forgotten"});
	CHECK(saved[2].serverMaps == std::vector<std::string>{"old town"});

	AssignServerMap(saved, copy.id, "forgotten");
	CHECK(saved[1].serverMaps.empty());
	CHECK(saved[2].serverMaps == std::vector<std::string>{"old town", "forgotten"});

	AssignServerMap(saved, copy.id, "my town");
	CHECK(SelectServerMapProfileId(saved, "my town") == copy.id);
}

TEST_CASE("asks_for_map_outside_server_folder", "[client_config][selector]") {
	CHECK(MustAskForClient(false, false, true, 2, 2, 7));

	CHECK_FALSE(MustAskForClient(true, false, true, 2, 2, 7));
	CHECK_FALSE(MustAskForClient(false, true, true, 2, 2, 7));
	CHECK_FALSE(MustAskForClient(false, false, false, 2, 2, 7));
	CHECK_FALSE(MustAskForClient(false, false, true, 1, 2, 7));
	CHECK_FALSE(MustAskForClient(false, false, true, 2, 3, 7));
	CHECK_FALSE(MustAskForClient(false, false, true, 2, 2, 8));

	auto no_folder = kServer772;
	no_folder.hasConfiguredPath = false;
	CHECK(HasConfiguredServerClient(std::vector{kStandard800, kServer772}));
	CHECK_FALSE(HasConfiguredServerClient(std::vector{kStandard800, no_folder}));
}
