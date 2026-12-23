#include "io/spawn_home_xml.h"
#include "support/spawn_sample.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <sstream>
#include <string>
#include <string_view>

namespace {

	std::expected<SpawnFile, std::string> read(std::string_view text) {
		pugi::xml_document doc;
		REQUIRE(doc.load_buffer(text.data(), text.size(), kSpawnParseFlags));
		return ReadSpawnFile(doc);
	}

	std::string write(const SpawnFile& file) {
		pugi::xml_document doc;
		CHECK(WriteSpawnFile(file, doc) > 0);
		std::ostringstream text;
		doc.save(text, "\t", pugi::format_default, pugi::encoding_utf8);
		return text.str();
	}

	std::string inFile(std::string_view block) {
		return std::string("<?xml version=\"1.0\"?>\n<spawns>\n") + std::string(block) + "</spawns>\n";
	}

} // namespace

TEST_CASE("round_trip_is_byte_identical", "[spawn_home_xml]") {
	const std::string text = rme::test::SpawnSample();
	const auto file = read(text);
	REQUIRE(file);
	CHECK(write(*file) == text);
	// The five ordinary blocks; the two with an amount are text.
	CHECK(file->homes.size() == 5);
}

TEST_CASE("values_are_read", "[spawn_home_xml]") {
	const auto file = read(rme::test::SpawnSample());
	REQUIRE(file);
	const SpawnHome& orcs = file->homes.at(0);
	CHECK(orcs.centre == Position(300, 300, 7));
	CHECK(orcs.radius == 0);
	REQUIRE(orcs.entries.size() == 18);
	CHECK(std::ranges::count(orcs.entries, orcs.entries.front()) == 18);
	CHECK(orcs.entries.front() == SpawnEntry{.name = "Orc", .dz = 0, .spawntime = 600});

	const SpawnHome& shop = file->homes.at(1);
	REQUIRE(shop.entries.size() == 4);
	CHECK(
		shop.entries[0]
		== SpawnEntry{
			.kind = SpawnEntry::Kind::Npc,
			.name = "Mr. \"Sam\" & Son",
			.dx = -1,
			.dy = 2,
			.dz = 0,
			.spawntime = 60,
			.direction = 2,
		}
	);
	CHECK(shop.entries[1].kind == SpawnEntry::Kind::Raw);
	CHECK(shop.entries[2] == SpawnEntry{.name = "Dog", .dz = 1});
	CHECK_FALSE(shop.entries[3].direction);

	const SpawnHome& cave = file->homes.at(2);
	REQUIRE(cave.entries.size() == 2);
	CHECK(cave.entries[0].kind == SpawnEntry::Kind::Raw);
	CHECK(cave.entries[0].raw_xml.starts_with("<monsters"));
	CHECK(cave.entries[1].extra == SpawnAttributes{{"note", "keep"}});

	CHECK(file->homes.at(3).radius == 5000);
	CHECK(file->homes.at(3).extra == SpawnAttributes{{"area", "north"}});
	CHECK_FALSE(file->homes.at(4).radius);
}

TEST_CASE("what_the_editor_cannot_hold_stays_text", "[spawn_home_xml]") {
	SECTION("as an entry") {
		const std::string entry = GENERATE(
			R"(<monster x="0" y="0" />)",
			R"(<monster name="Rat" y="0" />)",
			R"(<monster name="Rat" x="0" />)",
			R"(<monster name="Rat" x="+1" y="0" />)",
			R"(<monster name="Rat" x="0" y="0" spawntime="60s" />)",
			R"(<monster name="Rat" x="0" y="0" spawntime="99999999999" />)",
			R"(<monster name="Rat" x="0" y="0" z="" />)",
			R"(<monster name="Rat" x="0" y="0" z="-2147483648" />)",
			R"(<npc name="Sam" x="0" y="0" direction="south" />)",
			R"(<gate name="Rat" x="0" y="0" />)"
		);
		INFO(entry);
		const std::string text
			= inFile("\t<spawn centerx=\"1\" centery=\"2\" centerz=\"3\" radius=\"4\">\n\t\t" + entry + "\n\t</spawn>\n");
		const auto file = read(text);
		REQUIRE(file);
		REQUIRE(file->homes.size() == 1);
		REQUIRE(file->homes[0].entries.size() == 1);
		CHECK(file->homes[0].entries[0].kind == SpawnEntry::Kind::Raw);
		CHECK(write(*file) == text);
	}
	SECTION("as a block") {
		const std::string block = GENERATE(
			R"(<spawn centery="2" centerz="3" radius="4" />)",
			R"(<spawn centerx="1" centery="2" centerz="16" radius="4" />)",
			R"(<spawn centerx="70000" centery="2" centerz="3" radius="4" />)",
			R"(<spawn centerx="1" centery="2" centerz="3" radius="-1" />)",
			R"(<spawn centerx="1" centery="2" centerz="3" radius="big" />)",
			R"(<spawn centerx="1" centery="2" centerz="3" radius="2147483647" />)",
			R"(<area name="old" />)"
		);
		INFO(block);
		const std::string text = inFile("\t" + block + "\n");
		const auto file = read(text);
		REQUIRE(file);
		CHECK(file->homes.empty());
		CHECK(file->raw.size() == 1);
		CHECK(write(*file) == text);
	}
	SECTION("words between the tags do not grow") {
		const std::string text = inFile("\n loose words \n\t<spawn centerx=\"1\" centery=\"2\" centerz=\"3\">more<monster /></spawn>\n");
		const auto once = read(text);
		REQUIRE(once);
		const std::string written = write(*once);
		CHECK(written.contains("loose words"));
		CHECK(written.contains("more"));
		const auto twice = read(written);
		REQUIRE(twice);
		CHECK(write(*twice) == written);
	}
}

TEST_CASE("escaped_blanks_are_not_kept", "[spawn_home_xml]") {
	const auto file = read(inFile("&#32;<spawn centerx=\"1\" centery=\"2\" centerz=\"3\">&#32;<monster /></spawn>\n"));
	REQUIRE(file);
	CHECK(file->raw.empty());
	REQUIRE(file->homes.size() == 1);
	CHECK(file->homes[0].entries.size() == 1);
	// The spawn and its monster.
	pugi::xml_document doc;
	CHECK(WriteSpawnFile(*file, doc) == 2);
}

TEST_CASE("tag_names_ignore_case_and_attributes_get_one_order", "[spawn_home_xml]") {
	const auto file = read(
		R"(<spawns><Spawn radius="3" centerz="7" centery="20" centerx="10">
			<MONSTER spawntime="30" y="1" z="7" x="2" name="Rat"/><Npc direction="1" x="0" y="0" name="Sam"/></Spawn></spawns>)"
	);
	REQUIRE(file);
	CHECK(write(*file) == inFile(R"(	<spawn centerx="10" centery="20" centerz="7" radius="3">
		<monster name="Rat" x="2" y="1" z="7" spawntime="30" />
		<npc name="Sam" x="0" y="0" direction="1" />
	</spawn>
)"));
}

TEST_CASE("blocks_are_written_in_the_order_of_the_file_then_by_position", "[spawn_home_xml]") {
	SpawnFile file;
	file.homes = {
		{.file_order = UINT32_MAX, .centre = Position(9, 1, 1)},
		{.file_order = UINT32_MAX, .centre = Position(2, 1, 1)},
		{.file_order = 5, .centre = Position(8, 8, 8)},
		{.file_order = 2, .centre = Position(9, 9, 9)},
	};
	file.raw = {{.file_order = 3, .xml = "<!--here-->"}};
	CHECK(write(file) == inFile(R"(	<spawn centerx="9" centery="9" centerz="9" />
	<!--here-->
	<spawn centerx="8" centery="8" centerz="8" />
	<spawn centerx="2" centery="1" centerz="1" />
	<spawn centerx="9" centery="1" centerz="1" />
)"));
}

TEST_CASE("written_parts_are_counted", "[spawn_home_xml]") {
	SpawnFile file;
	pugi::xml_document empty;
	CHECK(WriteSpawnFile(file, empty) == 0);

	file.raw = {{.xml = "<!--a-->"}, {.xml = "not < xml"}};
	file.homes = {{.centre = Position(1, 1, 1), .entries = {{.name = "Rat"}, {.kind = SpawnEntry::Kind::Raw, .raw_xml = "<broken"}}}};
	pugi::xml_document doc;
	// The raw text that is no XML is missing in the count.
	CHECK(WriteSpawnFile(file, doc) == 3);
}

TEST_CASE("file_that_cannot_be_written_back_is_an_error", "[spawn_home_xml]") {
	CHECK_FALSE(read("<monsters><monster /></monsters>"));
	CHECK_FALSE(read("<spawns version=\"2\"></spawns>"));
}

TEST_CASE("elements_are_told_from_comments", "[spawn_home_xml]") {
	CHECK(IsXmlElement("<monsters />"));
	CHECK_FALSE(IsXmlElement("<!-- a -->"));
	CHECK_FALSE(IsXmlElement("<?note a?>"));
	CHECK_FALSE(IsXmlElement("words"));
}
