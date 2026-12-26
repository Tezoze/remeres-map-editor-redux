#include "quest/server_lists.h"
#include "quest/server_outfits.h"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

using namespace rme::quest;
namespace fs = std::filesystem;

namespace {

	using Texts = std::vector<std::string>;

	const std::string LIST = R"(<?xml version="1.0"?>
<outfits>
	<!-- a comment -->
	<outfit type="0" looktype="136" name="Citizen" premium="no" unlocked="yes" enabled="yes" />
	<outfit type="1" looktype="128" name="Citizen" premium="no" unlocked="yes" />
	<outfit type="1" looktype="251" name="Norseman" premium="yes" unlocked="no" enabled="yes" />
	<outfit type="0" looktype="252" name="Norsewoman" premium="yes" unlocked="no" enabled="yes" />
	<outfit type="1" looktype="268" name="Nightmare" enabled="yes" />
	<outfit type="0" looktype="288" name="Demon Hunter" enabled="yes" />
	<outfit type="1" looktype="289" name="Demon Hunter" enabled="yes" />
	<outfit type="1" looktype="300" name="Old" enabled="yes" />
	<outfit type="0" looktype="301" name="Old" enabled="no" />
</outfits>)";

	ServerOutfits list(bool has_addons = true) {
		ServerOutfits outfits = ReadOutfitList(LIST);
		outfits.has_addons = has_addons;
		return outfits;
	}

	QuestOutfit outfit(std::vector<uint32_t> looks, std::optional<int64_t> addon = {}) {
		return {.line = 0, .looks = std::move(looks), .addon = addon};
	}

	ReadFile files(std::map<std::string, std::string> texts) {
		return [texts = std::move(texts)](const fs::path& path) {
			const auto found = texts.find(path.generic_string());
			return found == texts.end() ? std::nullopt : std::optional(found->second);
		};
	}

	std::string one(const std::string& name) {
		return "<outfits><outfit type=\"1\" looktype=\"5\" name=\"" + name + "\" /></outfits>";
	}

} // namespace

TEST_CASE("reads_the_outfits", "[outfits]") {
	const ServerOutfits read = list();
	CHECK(read.error.empty());
	REQUIRE(read.outfits.size() == 9);
	CHECK(read.outfits.at(251) == OutfitKind{.name = "Norseman", .male = true, .enabled = true});
	CHECK(read.outfits.at(252) == OutfitKind{.name = "Norsewoman", .male = false, .enabled = true});
	CHECK(read.outfits.at(128).enabled);
	CHECK_FALSE(read.outfits.at(301).enabled);
}

TEST_CASE("unreadable_outfits_say_why", "[outfits]") {
	const auto error_of = [](const std::string& xml) {
		const ServerOutfits read = ReadOutfitList(xml);
		CHECK_FALSE(read.isKnown());
		return read.error;
	};
	CHECK(error_of("<outfits><outfit ").starts_with("outfits.xml: "));
	CHECK(error_of("<outfits></outfits>") == "outfits.xml: there is no outfit in it");
	CHECK(error_of("<outfits><outfit looktype=\"x\" name=\"A\" /></outfits>") == "outfits.xml: \"x\" is no number of an outfit");
	CHECK(error_of("<outfits><outfit looktype=\"70000\" name=\"A\" /></outfits>") == "outfits.xml: \"70000\" is no number of an outfit");
	CHECK(error_of("<outfits><outfit name=\"A\" /></outfits>") == "outfits.xml: \"\" is no number of an outfit");
	CHECK(error_of("<outfits><outfit looktype=\"5\" /></outfits>") == "outfits.xml: the outfit 5 has no name");
}

TEST_CASE("newest_folder_has_the_outfits", "[outfits]") {
	const auto name_in = [](uint32_t version, std::map<std::string, std::string> texts) {
		const ServerOutfits read = ReadOutfitsOf("d", version, files(std::move(texts)));
		return read.isKnown() ? read.outfits.at(5).name : read.error;
	};
	const std::string base = "d/XML/outfits.xml";
	const std::string of_800 = "d/versions/800/XML/outfits.xml";
	const std::string of_860 = "d/versions/860/XML/outfits.xml";
	CHECK(name_in(860, {{base, one("base")}, {of_800, one("800")}, {of_860, one("860")}}) == "860");
	CHECK(name_in(860, {{base, one("base")}, {of_800, one("800")}}) == "800");
	CHECK(name_in(800, {{base, one("base")}, {of_860, one("860")}}) == "base");
	CHECK(name_in(772, {{base, one("base")}, {of_860, one("860")}}) == "base");
	CHECK(name_in(772, {}) == "outfits.xml: the file cannot be read");
	// It does not go on with an older one.
	CHECK(name_in(860, {{base, one("base")}, {of_860, "<"}}).starts_with("outfits.xml: "));
	CHECK(ReadListsOf("d", 772, files({{base, one("base")}})).outfits.isKnown());
}

TEST_CASE("addons_come_with_7_80", "[outfits]") {
	const auto has_addons = [](uint32_t version) { return ReadOutfitsOf("d", version, files({})).has_addons; };
	CHECK_FALSE(has_addons(740));
	CHECK_FALSE(has_addons(772));
	CHECK(has_addons(780));
	CHECK(has_addons(860));
	CHECK(has_addons(0));
}

TEST_CASE("outfit_mistakes", "[outfits]") {
	CHECK(OutfitMistakes(outfit({251, 252}, 1), list()).empty());
	CHECK(OutfitMistakes(outfit({252, 268}), list()).empty());
	CHECK(OutfitMistakes(outfit({999}), list()) == Texts{"there is no outfit 999"});
	CHECK(OutfitMistakes(outfit({999, 998}), list()) == Texts{"there is no outfit 999", "there is no outfit 998"});
	CHECK(OutfitMistakes(outfit({301}), list()) == Texts{"the outfit 301 (Old) is switched off"});
	CHECK(OutfitMistakes(outfit({251, 251}), list()) == Texts{"the outfit 251 is given twice"});
	CHECK(OutfitMistakes(outfit({251, 268}), list()) == Texts{"the outfits 251 (Norseman) and 268 (Nightmare) are for the same sex"});
	CHECK(OutfitMistakes(outfit({251}, 1), list(false)) == Texts{"this version has no addons"});
	CHECK(OutfitMistakes(outfit({251}), list(false)).empty());
}

TEST_CASE("unknown_outfits_claim_nothing", "[outfits]") {
	const ServerOutfits unknown{.outfits = {}, .error = "x", .has_addons = false};
	CHECK(OutfitMistakes(outfit({999, 268}), unknown).empty());
	CHECK(OutfitMistakes(outfit({999, 999}, 2), unknown) == Texts{"this version has no addons", "the outfit 999 is given twice"});
	CHECK_FALSE(OutfitWarning(outfit({289}), unknown));
	CHECK(OutfitText(outfit({251, 252}), unknown) == "gives the outfit 251 / 252");
}

TEST_CASE("outfit_for_one_sex", "[outfits]") {
	CHECK(OutfitWarning(outfit({289}), list()) == "only one sex gets the outfit 289 (Demon Hunter), the other one is 288");
	CHECK(OutfitWarning(outfit({288}, 1), list()) == "only one sex gets the outfit 288 (Demon Hunter), the other one is 289");
	CHECK_FALSE(OutfitWarning(outfit({289, 288}), list()));
	// No name is the same.
	CHECK_FALSE(OutfitWarning(outfit({251}), list()));
	// Its partner is switched off.
	CHECK_FALSE(OutfitWarning(outfit({300}), list()));
	CHECK_FALSE(OutfitWarning(outfit({999}), list()));
	CHECK(PartnerOf(128, list()) == 136);
	CHECK_FALSE(PartnerOf(251, list()));
}

TEST_CASE("outfit_in_words", "[outfits]") {
	CHECK(OutfitText(outfit({251, 252}), list()) == "gives the outfit Norseman / Norsewoman");
	CHECK(OutfitText(outfit({128, 136}), list()) == "gives the outfit Citizen");
	CHECK(OutfitText(outfit({251, 252}, 1), list()) == "gives the first addon of Norseman / Norsewoman");
	CHECK(OutfitText(outfit({289}, 2), list()) == "gives the second addon of Demon Hunter");
	CHECK(OutfitText(outfit({999}), list()) == "gives the outfit 999");
	CHECK(OutfitText(outfit({999}, 1), list()) == "gives the first addon of 999");
}

TEST_CASE("outfits_to_choose_from", "[outfits]") {
	using Looks = std::vector<uint32_t>;
	CHECK(OutfitChoices(list(), {}) == Looks{128, 136, 289, 288, 268, 251, 252, 300});
	CHECK(OutfitChoices(list(), Looks{301, 999, 128}) == Looks{128, 136, 289, 288, 268, 251, 252, 300, 301, 999});
	CHECK(OutfitChoices({}, Looks{5}) == Looks{5});
	CHECK(OutfitLabel(251, list()) == "Norseman, male (251)");
	CHECK(OutfitLabel(252, list()) == "Norsewoman, female (252)");
	CHECK(OutfitLabel(301, list()) == "Old, female (301), switched off");
	CHECK(OutfitLabel(999, list()) == "999, not in the list");
}

TEST_CASE("first_outfit_brings_its_partner", "[outfits]") {
	const auto with
		= [](QuestOutfit before, size_t at, std::optional<uint32_t> look) { return WithLook(std::move(before), at, look, list()); };
	CHECK(with(outfit({}, 1), 0, 289) == outfit({289, 288}, 1));
	CHECK(with(outfit({}), 0, 251) == outfit({251}));
	CHECK(with(outfit({251}), 1, 252) == outfit({251, 252}));
	// The second one was only the partner.
	CHECK(with(outfit({289, 288}), 0, 136) == outfit({136, 128}));
	CHECK(with(outfit({289, 288}), 0, 251) == outfit({251}));
	// The second one was chosen.
	CHECK(with(outfit({251, 252}), 0, 268) == outfit({268, 252}));
	CHECK(with(outfit({289, 288}), 1, std::nullopt) == outfit({289}));
	CHECK(with(outfit({289, 288}), 0, std::nullopt) == outfit({288}));
	CHECK(with(outfit({289}), 1, std::nullopt) == outfit({289}));
	CHECK(with(outfit({}), 1, 252) == outfit({252}));
}
