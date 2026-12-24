#include "quest/quest_scripts.h"
#include "support/quest_samples.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using namespace rme::quest;
using rme::quest::samples::onStepIn;
using rme::quest::samples::onUse;
using rme::quest::samples::Server;
using Kind = ScriptTrigger::Kind;

namespace rme::quest {
	bool operator==(const ChestItem& a, const ChestItem& b) {
		return a.item == b.item && a.count == b.count;
	}
} // namespace rme::quest

namespace {

	using Items = std::vector<ChestItem>;
	using Tests = std::vector<NumberTest>;
	using Sets = std::vector<NumberAssignment>;

	ScriptSet scriptsOf(const std::string& text) {
		return Server().script("one.lua", text).scripts();
	}

	/// The one branch of a script.
	ScriptBranch branchOf(const std::string& text) {
		const ScriptSet set = scriptsOf(text);
		REQUIRE(set.branches.size() == 1);
		return set.branches[0];
	}

	std::vector<uint32_t> lines(const std::vector<Unread>& unreadable) {
		std::vector<uint32_t> all;
		for (const Unread& unread : unreadable) {
			all.push_back(unread.where.place.line);
		}
		return all;
	}

	std::string readWhole(const fs::path& path) {
		std::ifstream in(path, std::ios::binary);
		return std::string(std::istreambuf_iterator<char>(in), {});
	}

} // namespace

TEST_CASE("reads_the_chest_table", "[script]") {
	const ScriptSet set = scriptsOf(
		"local chests = {\n"
		"	[1014] = { storageValue = 14, item = {id = 2970, keynumber = 3800} },\n"
		"	[1015] = {\n		storageValue = 15,\n		item = {id = 2853, count = 1},\n"
		"		content = { {id = 3598, count = 20}, {id = 2970, keynumber = 3801} },\n	},\n"
		"	[1016] = { storageValue = 16, item = {id = randomItem()} },\n"
		"	other = { storageValue = 5 },\n}\n"
	);
	REQUIRE(set.chests.size() == 3);
	CHECK(set.chests[0].action_id == 1014);
	CHECK(set.chests[0].number == 14);
	CHECK(set.chests[0].items == Items{{2970, 1}});
	CHECK(set.chests[0].certain);
	CHECK_FALSE(set.chests[0].at);
	CHECK(set.chests[1].items == Items{{2853, 1}, {3598, 20}, {2970, 1}});
	CHECK(set.chests[1].where.place.line == 3);
	CHECK(set.chests[2].number == 16);
	CHECK(set.chests[2].items.empty());
	CHECK_FALSE(set.chests[2].certain);
}

TEST_CASE("reads_a_chest_by_position", "[script]") {
	const ScriptSet set = scriptsOf(
		"local armor = { storageValue = 203, item = {id = 3388, count = 1} }\n"
		"local sword = { storageValue = 203, item = {id = 3288, count = 1} }\n"
		"local lost = { storageValue = 204, item = {id = 1, count = 1} }\n"
		"local action = Action()\nfunction action.onUse(player, item, fromPosition, target, toPosition)\n"
		"if item:getActionId() == 1203 then\n"
		"if fromPosition.x == 33227 and fromPosition.y == 31656 and fromPosition.z == 13 then\n return onUseQuest(player, item, armor)\n"
		"elseif fromPosition.x == 33229 and fromPosition.y == 31656 and fromPosition.z == 13 then\n return onUseQuest(player, item, "
		"sword)\nend\n"
		"return true\nend\nend\nfor i = 1000, 2000, 1 do\n action:aid(i)\nend\naction:register()\n"
	);
	CHECK(set.branches.empty());
	REQUIRE(set.chests.size() == 3);
	CHECK(set.chests[0].action_id == 1203);
	CHECK(set.chests[0].at == Position(33227, 31656, 13));
	CHECK(set.chests[0].certain);
	CHECK(set.chests[1].items == Items{{3288, 1}});
	CHECK(set.chests[1].at == Position(33229, 31656, 13));
	CHECK(set.chests[2].action_id == 0);
	CHECK_FALSE(set.chests[2].certain);
}

TEST_CASE("one_branch_per_arm", "[script]") {
	const ScriptSet set = scriptsOf(onUse(
		"id(3304)",
		"if target:getId() == 4848 and player:getStorageValue(297) == -1 then\n player:setStorageValue(297, 1)\n return true\n"
		"elseif target:getId() == 4848 and player:getStorageValue(297) == 1 then\n player:setStorageValue(297, 2)\n return true\n"
		"elseif target:getId() == 4848 and player:getStorageValue(297) == 2 then\n player:setStorageValue(297, 3)\n return true\n"
		"elseif target:getId() == 1628 and toPosition.x == 32680 and toPosition.y == 32083 and toPosition.z == 09 then\n return true\n"
		"elseif target:getId() == 3501 and toPosition.x == 32013 and toPosition.y == 31562 and toPosition.z == 04 and "
		"player:getStorageValue(228) == 1 then\n"
		" player:setStorageValue(228, 2)\n return true\nend\nreturn destroyItem(player, target, toPosition)"
	));
	REQUIRE(set.branches.size() == 4);
	CHECK(set.branches[0].needs == Tests{{297, Compare::Equal, -1}});
	CHECK(set.branches[0].sets == Sets{{297, 1}});
	CHECK(set.branches[1].needs == Tests{{297, Compare::Equal, 1}});
	CHECK(set.branches[2].sets == Sets{{297, 3}});
	CHECK(set.branches[2].targets == std::vector<uint32_t>{4848});
	CHECK_FALSE(set.branches[2].at);
	CHECK(set.branches[3].needs == Tests{{228, Compare::Equal, 1}});
	CHECK(set.branches[3].sets == Sets{{228, 2}});
	CHECK(set.branches[3].at == Position(32013, 31562, 4));
	for (const ScriptBranch& branch : set.branches) {
		CHECK(branch.certain);
		CHECK(branch.separable);
		REQUIRE(branch.triggers.size() == 1);
		CHECK(branch.triggers[0].kind == Kind::ItemId);
		CHECK(branch.triggers[0].id == 3304);
		CHECK_FALSE(branch.triggers[0].step_on);
	}
	CHECK(set.branches[1].where.place.line == 6);
}

TEST_CASE("used_item_is_taken", "[script]") {
	const ScriptBranch bag = branchOf(onUse(
		"id(3217)",
		"if not target:isItem() then\n return false\nend\n"
		"if target:getId() == 3221 and toPosition.x == 31948 and toPosition.y == 31711 and toPosition.z == 6 then\n"
		" item:transform(2859, 1)\n item:decay()\n player:setStorageValue(244, 2)\n return true\nend\nreturn false"
	));
	CHECK(bag.triggers[0].id == 3217);
	CHECK(bag.targets == std::vector<uint32_t>{3221});
	CHECK(bag.sets == Sets{{244, 2}});
	CHECK(bag.takes == Items{{3217, 1}});
	CHECK(bag.gives == Items{{2859, 1}});
	CHECK(bag.needs.empty());
	CHECK(bag.certain);
}

TEST_CASE("step_on_a_tile", "[script]") {
	const ScriptBranch tile = branchOf(onStepIn(
		"aid(3031)",
		"if creature:isPlayer() and creature:getPlayer():getStorageValue(220) < 1 then\n creature:getPlayer():setStorageValue(220,1)\nend"
	));
	CHECK(tile.needs == Tests{{220, Compare::Less, 1}});
	CHECK(tile.sets == Sets{{220, 1}});
	REQUIRE(tile.triggers.size() == 1);
	CHECK(tile.triggers[0].kind == Kind::ActionId);
	CHECK(tile.triggers[0].id == 3031);
	CHECK(tile.triggers[0].step_on);
	CHECK(tile.certain);
}

TEST_CASE("else_is_turned_round", "[script]") {
	const auto otherwise = [](const std::string& condition) {
		const ScriptSet set = scriptsOf(
			onUse("aid(2075)", "if " + condition + " then\n player:setStorageValue(259, 5)\nelse\n player:setStorageValue(259, 0)\nend")
		);
		REQUIRE(set.branches.size() == 2);
		return set.branches[1];
	};
	CHECK(otherwise("player:getStorageValue(259) == 4").needs == Tests{{259, Compare::NotEqual, 4}});
	CHECK(otherwise("player:getStorageValue(259) == 4").certain);
	CHECK(otherwise("player:getStorageValue(259) < 4").needs == Tests{{259, Compare::GreaterEqual, 4}});
	CHECK_FALSE(otherwise("player:getStorageValue(259) == 4 and player:getStorageValue(1) == 1").certain);
	CHECK_FALSE(otherwise("player:getStorageValue(259) == 4 and target:getId() == 7").certain);
	CHECK_FALSE(otherwise("lucky()").certain);

	const ScriptSet three = scriptsOf(onUse(
		"aid(1)",
		"if player:getStorageValue(5) == 1 then\n player:setStorageValue(5, 2)\nelseif player:getStorageValue(5) == 2 then\n"
		" player:setStorageValue(5, 3)\nelse\n player:setStorageValue(5, 0)\nend"
	));
	REQUIRE(three.branches.size() == 3);
	CHECK(three.branches[2].needs == Tests{{5, Compare::NotEqual, 1}, {5, Compare::NotEqual, 2}});
	CHECK(three.branches[2].certain);
}

TEST_CASE("gives_an_item", "[script]") {
	const ScriptBranch ice = branchOf(onUse(
		"id(4872)",
		"if not target:isItem() then\n return false\nend\n"
		"if target:getId() == 4994 and player:getStorageValue(306) == 1 and player:getStorageValue(307) == -1 then\n"
		" local parent = item:getParent()\n if parent:isContainer() or parent:isPlayer() then\n  parent:addItem(4837, 1)\n else\n"
		"  Game.createItem(4837, 1, item:getPosition())\n end\n player:setStorageValue(307, 1)\n return true\nend\nreturn false"
	));
	CHECK(ice.needs == Tests{{306, Compare::Equal, 1}, {307, Compare::Equal, -1}});
	CHECK(ice.gives == Items{{4837, 1}});
	CHECK(ice.sets == Sets{{307, 1}});
	CHECK(ice.certain);
	CHECK(ice.takes.empty());
}

TEST_CASE("needs_an_item", "[script]") {
	const ScriptBranch exit = branchOf(onStepIn(
		"aid(3072)",
		"if creature:isPlayer() and creature:getPlayer():getItemCount(3236) >= 1 and creature:getPlayer():getStorageValue(265) == -1 then\n"
		" creature:getPlayer():removeItem(3236, 1)\nend"
	));
	CHECK(exit.needs_items == Items{{3236, 1}});
	CHECK(exit.takes == Items{{3236, 1}});
	CHECK(exit.needs == Tests{{265, Compare::Equal, -1}});
	CHECK(exit.sets.empty());
	CHECK(exit.certain);
	CHECK(branchOf(onUse("id(1)", "if player:getItemCount(5) > 2 then player:setStorageValue(1, 1) end")).needs_items == Items{{5, 3}});
	CHECK_FALSE(branchOf(onUse("id(1)", "if player:getItemCount(5) < 2 then player:setStorageValue(1, 1) end")).certain);
}

TEST_CASE("turns_one_item_into_another", "[script]") {
	const ScriptBranch kit
		= branchOf(onUse("id(4863)", "if target:getId() == 4992 and player:getStorageValue(304) == 1 then\n item:transform(4865)\nend"));
	CHECK(kit.takes == Items{{4863, 1}});
	CHECK(kit.gives == Items{{4865, 1}});
	const ScriptBranch gone = branchOf(onUse("id(4863)", "if player:getStorageValue(304) == 1 then\n item:remove(1)\nend"));
	CHECK(gone.takes == Items{{4863, 1}});
	CHECK(gone.gives.empty());
}

TEST_CASE("arm_that_only_asks", "[script]") {
	const ScriptBranch lever = branchOf(onUse("aid(2000)", "if player:getStorageValue(5) == 1 then\n target:transform(2773)\nend"));
	CHECK(lever.needs == Tests{{5, Compare::Equal, 1}});
	CHECK(lever.sets.empty());
	CHECK(lever.gives.empty());
}

TEST_CASE("item_tests_narrow_the_triggers", "[script]") {
	const std::string body
		= "if item:getId() == 11 and player:getStorageValue(5) == 1 then\n item:remove(1)\n player:setStorageValue(5, 2)\nend";
	const ScriptBranch ids = branchOf(onUse("id(10, 11)", body));
	REQUIRE(ids.triggers.size() == 1);
	CHECK(ids.triggers[0].id == 11);
	CHECK(ids.takes == Items{{11, 1}});
	const ScriptBranch lever = branchOf(onUse("aid(2004)", body));
	REQUIRE(lever.triggers.size() == 1);
	CHECK(lever.triggers[0].kind == Kind::ActionId);
	CHECK(lever.takes == Items{{11, 1}});
	const ScriptBranch loop = branchOf(
		"local action = Action()\nfunction action.onUse(player, item)\nif item:getActionId() == 1203 then player:setStorageValue(5, 2) "
		"end\nend\n"
		"for i = 1, 9 do action:aid(i) end\naction:register()\n"
	);
	REQUIRE(loop.triggers.size() == 1);
	CHECK(loop.triggers[0].kind == Kind::ActionId);
	CHECK(loop.triggers[0].id == 1203);
}

TEST_CASE("second_handler_of_a_name", "[script]") {
	const ScriptSet set = scriptsOf(
		onStepIn("aid(3065)", "creature:getPlayer():setStorageValue(1, 1)") + "\n"
		+ onStepIn("aid(3066)", "creature:getPlayer():setStorageValue(2, 1)")
	);
	REQUIRE(set.branches.size() == 2);
	CHECK(set.branches[0].triggers[0].id == 3065);
	CHECK(set.branches[1].triggers[0].id == 3066);
	CHECK(set.branches[1].triggers.size() == 1);
}

TEST_CASE("trigger_from_a_loop", "[script]") {
	const ScriptBranch tune = branchOf(
		"local tune = Action()\nfunction tune.onUse(player, item)\n player:setStorageValue(259, 1)\nend\n"
		"for id in pairs(list) do\n tune:id(id)\nend\ntune:register()\n"
	);
	REQUIRE(tune.triggers.size() == 1);
	CHECK(tune.triggers[0].kind == Kind::Other);
	// A function nobody registers has no trigger either.
	CHECK(branchOf("local function open(player) player:setStorageValue(5, 1) end").triggers.empty());
}

TEST_CASE("unread_condition", "[script]") {
	const auto asks = [](const std::string& condition) {
		return branchOf(onUse("id(1)", "if " + condition + " then\n player:setStorageValue(5, 1)\nend"));
	};
	const ScriptBranch late = asks("player:getStorageValue(5) == -1 and os.time() > x and target:getId() == 7");
	CHECK_FALSE(late.certain);
	CHECK(late.separable);
	CHECK(late.needs == Tests{{5, Compare::Equal, -1}});
	CHECK(late.targets == std::vector<uint32_t>{7});

	CHECK(asks("player:isPremium() and not player:isCreature() and Game.isItemInPosition ({x = 1, y = 2, z = 3}, 1996)").certain);
	CHECK_FALSE(asks("Game.getStorageValue(5) == 1").certain);
	CHECK_FALSE(asks("player:getStorageValue(5) == limit").certain);
	CHECK_FALSE(asks("not (player:getStorageValue(5) == 1)").certain);

	const ScriptBranch either = asks("player:getStorageValue(5) == 1 or player:getStorageValue(6) == 1");
	CHECK_FALSE(either.certain);
	CHECK_FALSE(either.separable);
	CHECK(either.needs.empty());
	CHECK_FALSE(asks("player:isPlayer() and (player:getStorageValue(5) == 1 or player:getStorageValue(6) == 1)").separable);
}

TEST_CASE("value_that_counts_as_zero", "[script]") {
	const auto asks = [](const std::string& rest) {
		return branchOf(onUse("id(1)", "if math.max(player:getStorageValue(8), 0) " + rest + " then\n player:setStorageValue(5, 1)\nend"));
	};
	CHECK(asks("== 3").needs == Tests{{8, Compare::Equal, 3}});
	// Not set is -1 in a script, and must count as 0 here.
	CHECK(asks("~= 0").needs == Tests{{8, Compare::Greater, 0}});
	CHECK(asks("== 0").needs == Tests{{8, Compare::LessEqual, 0}});
	CHECK(asks("~= 0").certain);
}

TEST_CASE("early_return", "[script]") {
	const auto after = [](const std::string& condition) {
		return scriptsOf(onUse("id(1)", "if " + condition + " then\n return true\nend\nplayer:setStorageValue(5, 1)"));
	};
	const ScriptSet read = after("player:getStorageValue(5) ~= -1");
	REQUIRE(read.branches.size() == 2);
	const auto setter = std::ranges::find_if(read.branches, [](const ScriptBranch& branch) { return !branch.sets.empty(); });
	REQUIRE(setter != read.branches.end());
	CHECK(setter->needs == Tests{{5, Compare::Equal, -1}});
	CHECK(setter->certain);
	CHECK(read.unreadable.empty());

	const ScriptSet unread = after("os.time() > x");
	REQUIRE(unread.branches.size() == 1);
	CHECK_FALSE(unread.branches[0].certain);
	CHECK(unread.branches[0].sets == Sets{{5, 1}});
	CHECK(lines(unread.unreadable) == std::vector<uint32_t>{6});

	CHECK(after("not target:isItem()").branches.at(0).certain);
}

TEST_CASE("computed_number_is_listed", "[script]") {
	const ScriptSet set = scriptsOf(onUse(
		"id(1)",
		"player:setStorageValue(rule.quest[1], rule.quest[2])\nfor _, b in ipairs(list) do\n if player:getStorageValue(b.storage) ~= -1 "
		"then\n"
		"  x()\n end\nend"
	));
	CHECK(set.branches.empty());
	CHECK(lines(set.unreadable) == std::vector<uint32_t>{3, 5});
}

TEST_CASE("computed_value_is_kept", "[script]") {
	const ScriptBranch tune = branchOf(onUse("id(1)", "player:setStorageValue(259, x and 1 or 0)"));
	CHECK(tune.sets == Sets{{259, std::nullopt}});
	CHECK(tune.certain);
	CHECK(branchOf(onUse("id(1)", "player:setStorageValue(259, 1 + x)")).sets == Sets{{259, std::nullopt}});
	// A value that goes into a variable may decide anything.
	CHECK_FALSE(branchOf(onUse("id(1)", "local step = player:getStorageValue(259)\nplayer:setStorageValue(259, step)")).certain);
}

TEST_CASE("quest_values_inside_a_function_value_are_listed", "[script]") {
	const ScriptSet set = scriptsOf(onUse("id(1)", "addEvent(function()\n player:setStorageValue(5, 1)\nend, 1000)"));
	REQUIRE(set.branches.size() == 1);
	CHECK(set.branches[0].sets == Sets{{5, 1}});
	CHECK_FALSE(set.branches[0].certain);
}

TEST_CASE("world_value_is_skipped", "[script]") {
	const ScriptSet set = scriptsOf(onUse("id(1)", "Game.setStorageValue(GlobalStorageKeys.scroll, 1)"));
	CHECK(set.branches.empty());
	CHECK(set.unreadable.empty());
}

TEST_CASE("broken_script_is_named_and_others_stay", "[script]") {
	Server server;
	server.script("a.lua", onUse("id(1)", "player:setStorageValue(5, 1)"));
	server.script("b.lua", "function x()\n if y then\n");
	server.script("c.lua", onUse("id(2)", "player:setStorageValue(6, 1)"));
	const ScriptSet set = ReadScripts(server.files(), server.reader(), {});
	CHECK(set.branches.size() == 2);
	REQUIRE(set.problems.size() == 1);
	CHECK(set.files[set.problems[0].file].relative == "scripts/b.lua");
	CHECK(set.problems[0].error.line == 2);
	std::stop_source stop;
	stop.request_stop();
	CHECK(ReadScripts(server.files(), server.reader(), stop.get_token()).branches.empty());
}

TEST_CASE("scripts_are_accounted_for", "[.][real]") {
	const char* data = std::getenv("RME_TFS_DATA");
	if (!data) {
		SKIP("RME_TFS_DATA is not set");
	}
	for (const uint32_t version : {772U, 860U}) {
		const ScriptSet set
			= ReadScripts(ListServerFiles(data, version), [](const fs::path& path) { return std::optional(readWhole(path)); }, {});
		CHECK(set.problems.empty());
		size_t lines_checked = 0;
		for (uint32_t file = 0; file < set.files.size(); ++file) {
			const std::string text = readWhole(set.files[file].path);
			const auto tokens = ReadLuaTokens(text);
			REQUIRE(tokens);
			std::vector<SourcePlace> covered;
			size_t setters = 0;
			// What a statement with "[1]" and "[2]" sets stands in a table.
			bool from_table = false;
			for (const ScriptBranch& branch : set.branches) {
				if (branch.where.file == file) {
					covered.push_back(branch.where.place);
					const SourcePlace& place = branch.where.place;
					const bool entry = !branch.sets.empty() && text[place.begin] == '{'
						&& !std::string_view(text).substr(place.begin, place.end - place.begin).contains("setStorageValue");
					from_table |= entry;
					setters += entry ? 0 : branch.sets.size();
				}
			}
			for (const auto& [where, kind, hides_quest] : set.unreadable) {
				if (where.file == file) {
					covered.push_back(where.place);
				}
			}
			for (size_t i = 1; i + 2 < tokens->size(); ++i) {
				const LuaToken& token = (*tokens)[i];
				const bool sets = token.text == "setStorageValue";
				if ((*tokens)[i - 1].text != ":" || (!sets && token.text != "getStorageValue")) {
					continue;
				}
				++lines_checked;
				INFO(set.files[file].relative << ":" << token.place.line);
				const bool by_table = from_table && sets
					&& Follows(*tokens, i + 5, {"[", "1", "]", ",", (*tokens)[i + 2].text, ".", (*tokens)[i + 4].text, "[", "2", "]", ")"});
				CHECK((by_table || std::ranges::any_of(covered, [&](const SourcePlace& place) {
						   return place.begin <= token.place.begin && token.place.end <= place.end;
					   })));
				setters -= sets && (*tokens)[i + 2].kind == LuaToken::Kind::Number ? 1 : 0;
			}
			INFO(set.files[file].relative);
			CHECK(setters == 0);
		}
		const auto uncertain = std::ranges::count(set.branches, false, &ScriptBranch::certain);
		std::cout << std::format(
			"{}: {} scripts, {} calls, {} branches ({} uncertain), {} chests, {} unreadable\n",
			version,
			set.files.size(),
			lines_checked,
			set.branches.size(),
			uncertain,
			set.chests.size(),
			set.unreadable.size()
		);
		for (const ScriptBranch& branch : set.branches) {
			if (!branch.certain) {
				std::cout << std::format("  uncertain {}:{}\n", set.files[branch.where.file].relative, branch.where.place.line);
			}
		}
		for (const auto& [where, kind, hides_quest] : set.unreadable) {
			std::cout << std::format("  unreadable {}:{}\n", set.files[where.file].relative, where.place.line);
		}
	}
}

TEST_CASE("mistake_inside_a_chest_table_is_named", "[script]") {
	Server server;
	server.script("a.lua", samples::chestTable(samples::chest(1014, 14, 1)));
	server.script(
		"b.lua",
		"local fine = {\n" + samples::chest(1015, 15, 1) + "}\nlocal chests = {\n [1016] = { storageValue = 16 item = { id = 1 } },\n}\n"
	);
	server.script("c.lua", samples::chestTable(samples::chest(1017, 17, 1)));
	const ScriptSet set = ReadScripts(server.files(), server.reader(), {});
	REQUIRE(set.problems.size() == 1);
	CHECK(set.files[set.problems[0].file].relative == "scripts/b.lua");
	CHECK(set.problems[0].error.line == 5);
	REQUIRE(set.chests.size() == 2);
	CHECK(set.chests[0].number == 14);
	CHECK(set.chests[1].number == 17);
}

TEST_CASE("elseif_runs_when_the_arms_before_do_not", "[script]") {
	const auto second = [](const std::string& first_condition, const std::string& condition) {
		const ScriptSet set = scriptsOf(onUse(
			"id(9)",
			"if " + first_condition + " then\n player:setStorageValue(5, 1)\nelseif " + condition
				+ " then\n player:setStorageValue(5, 3)\nend"
		));
		REQUIRE(set.branches.size() == 2);
		return set.branches[1];
	};
	const std::string below_three = "player:getStorageValue(5) < 3";
	const ScriptBranch above = second("player:getStorageValue(5) < 1", below_three);
	CHECK(above.needs == Tests{{5, Compare::Less, 3}, {5, Compare::GreaterEqual, 1}});
	CHECK(above.certain);
	const ScriptBranch other_number = second("player:getStorageValue(6) == 1", below_three);
	CHECK(other_number.needs == Tests{{5, Compare::Less, 3}, {6, Compare::NotEqual, 1}});
	CHECK(other_number.certain);
	// Both can never be true, so the first arm says nothing about the second.
	const ScriptBranch apart = second("player:getStorageValue(5) >= 3", below_three);
	CHECK(apart.needs == Tests{{5, Compare::Less, 3}});
	CHECK(apart.certain);
	const ScriptBranch other_target
		= second("target:getId() == 7 and player:getStorageValue(6) == 1", "target:getId() == 8 and " + below_three);
	CHECK(other_target.needs == Tests{{5, Compare::Less, 3}});
	CHECK(other_target.certain);
	// The opposite of these is more than one test.
	CHECK_FALSE(second("player:getStorageValue(6) == 1 and player:getStorageValue(7) == 1", below_three).certain);
	CHECK_FALSE(second("lucky()", below_three).certain);
	CHECK_FALSE(second("target:getId() == 7", below_three).certain);
	// Two places and two players, so both can be true.
	CHECK_FALSE(second("toPosition.x == 5", "fromPosition.x == 6 and " + below_three).certain);
	CHECK_FALSE(second("target:getStorageValue(5) == 7", below_three).certain);
	CHECK(second("toPosition.x == 5", "toPosition.x == 6 and " + below_three).certain);
}

TEST_CASE("value_set_before_an_if_does_not_decide_it", "[script]") {
	const ScriptSet set = scriptsOf(onUse(
		"id(9)",
		"if player:getStorageValue(5) == 1 then\n player:setStorageValue(5, 2)\n if player:getStorageValue(5) == 2 then\n"
		"  player:setStorageValue(7, 1)\n elseif player:getStorageValue(6) == 1 then\n  player:setStorageValue(7, 2)\n end\nend"
	));
	const auto second = std::ranges::find(set.branches, Sets{{7, 2}}, &ScriptBranch::sets);
	REQUIRE(second != set.branches.end());
	CHECK(second->needs == Tests{{5, Compare::Equal, 1}, {6, Compare::Equal, 1}, {5, Compare::NotEqual, 2}});
	// The needs are those before the script runs, and it has changed 5 since.
	CHECK_FALSE(second->certain);

	const ScriptSet one_after_the_other = scriptsOf(onUse(
		"id(9)",
		"if player:getStorageValue(5) == 1 then\n player:setStorageValue(5, 2)\nend\n"
		"if player:getStorageValue(5) == 2 then\n player:setStorageValue(7, 1)\nend"
	));
	REQUIRE(one_after_the_other.branches.size() == 2);
	CHECK(one_after_the_other.branches[0].certain);
	CHECK_FALSE(one_after_the_other.branches[1].certain);
}

TEST_CASE("return_that_asks_a_number_set_before", "[script]") {
	const auto after = [](const std::string& body) {
		const ScriptSet set = scriptsOf(onUse("id(9)", body));
		const auto last = std::ranges::find_if(set.branches, [](const ScriptBranch& branch) {
			return std::ranges::contains(branch.sets, NumberAssignment(7, 1));
		});
		REQUIRE(last != set.branches.end());
		return *last;
	};
	const std::string get = "player:getStorageValue";
	const std::string set = "player:setStorageValue";
	const std::string stop = " then\n return true\nend\n";
	CHECK_FALSE(after("if " + get + "(1) == 1 then\n " + set + "(5, 2)\nend\nif " + get + "(5) == 2" + stop + set + "(7, 1)").certain);
	CHECK_FALSE(after("if " + get + "(5) == 1 then\n " + set + "(5, 2)\n if " + get + "(5) ~= 2" + stop + set + "(7, 1)\nend").certain);
	// What the arm itself sets comes after its condition.
	const std::string inside = " then\n if " + get + "(1) == 1 then\n  " + set + "(5, 2)\n end\n return true\nend\n";
	CHECK(after("if " + get + "(5) == 1" + inside + set + "(7, 1)").certain);
	CHECK(after("if " + get + "(1) == 1 then\n " + set + "(6, 2)\nend\nif " + get + "(5) == 2" + stop + set + "(7, 1)").certain);
}

TEST_CASE("elseif_without_a_number_of_its_own", "[script]") {
	const ScriptSet set = scriptsOf(onUse(
		"id(9)",
		"if player:getStorageValue(5) == 1 then\n player:say(\"hm\")\nelseif target:getId() == 7 then\n player:addItem(100, 1)\nend\n"
		"player:setStorageValue(8, 1)"
	));
	const auto reward = std::ranges::find(set.branches, Items{{100, 1}}, &ScriptBranch::gives);
	REQUIRE(reward != set.branches.end());
	CHECK(reward->needs == Tests{{5, Compare::NotEqual, 1}});
	CHECK(reward->targets == std::vector<uint32_t>{7});
	const auto last = std::ranges::find(set.branches, Sets{{8, 1}}, &ScriptBranch::sets);
	REQUIRE(last != set.branches.end());
	CHECK(last->gives.empty());
}

TEST_CASE("return_in_a_later_arm_leaves_the_first_arm_open", "[script]") {
	const auto after = [](const std::string& first_body) {
		const ScriptSet set = scriptsOf(onUse(
			"id(9)",
			"if player:getStorageValue(5) < 1 then\n" + first_body
				+ "\nelseif player:getStorageValue(6) == 1 then\n return true\nend\nplayer:setStorageValue(5, 9)"
		));
		REQUIRE(set.branches.size() == 3);
		const auto last = std::ranges::find(set.branches, Sets{{5, 9}}, &ScriptBranch::sets);
		REQUIRE(last != set.branches.end());
		return *last;
	};
	CHECK(after("return true").certain);
	CHECK_FALSE(after("player:say(\"hm\")").certain);
}

namespace {

	/// A script for teleporters whose rules stand in tables by their place.
	std::string teleporters(const std::string& tables) {
		return "local function key(x, y, z)\n return x * 0x100000 + y * 0x10 + z\nend\n" + tables
			+ "local function teleport(position, player)\n local rule = teleporters[key(position.x, position.y, position.z)]\n"
			  " if rule.quest and player then\n  player:setStorageValue(rule.quest[1], rule.quest[2])\n end\nend\n"
			+ onStepIn("aid(3200)", "teleport(item:getPosition(), creature:getPlayer())");
	}

	const std::string TWO_TELEPORTERS = "local teleporters = {\n [key(32082, 32171, 9)] = {dest = {x = 1, y = 2, z = 9}},\n"
										" [key(33178, 32664, 15)] = {dest = {x = 1, y = 2, z = 9}, quest = {259, 0}},\n}\n";

} // namespace

TEST_CASE("teleporter_sets_a_number", "[script]") {
	const ScriptBranch branch = branchOf(teleporters(TWO_TELEPORTERS));
	CHECK(branch.at == Position(33178, 32664, 15));
	CHECK(branch.sets == Sets{{259, 0}});
	CHECK(branch.where.place.line == 6);
	REQUIRE(branch.triggers.size() == 1);
	CHECK(branch.triggers[0].kind == Kind::ActionId);
	CHECK(branch.triggers[0].id == 3200);
	CHECK(branch.triggers[0].step_on);
	CHECK(scriptsOf(teleporters(TWO_TELEPORTERS)).unreadable.empty());
}

TEST_CASE("teleporter_without_a_number", "[script]") {
	const ScriptSet none = scriptsOf(teleporters("local teleporters = {\n [key(1, 2, 3)] = {dest = 5},\n}\n"));
	CHECK(none.branches.empty());
	CHECK(none.unreadable.size() == 1);
	// An entry nobody can read is not lost.
	const ScriptSet computed = scriptsOf(
		teleporters("local teleporters = {\n [key(1, 2, 3)] = {quest = {259, x}},\n [key(4, 5, 6)] = {quest = {259, 1}},\n}\n")
	);
	CHECK(computed.branches.size() == 1);
	CHECK(lines(computed.unreadable) == std::vector<uint32_t>{5});
}

TEST_CASE("field_in_two_tables_is_unreadable", "[script]") {
	const ScriptSet set = scriptsOf(teleporters(TWO_TELEPORTERS + "local others = {\n [key(1, 2, 3)] = {quest = {260, 1}},\n}\n"));
	CHECK(set.branches.empty());
	CHECK(set.unreadable.size() == 1);
}

TEST_CASE("number_is_calculated", "[script]") {
	const auto unread = [](const std::string& body) {
		const ScriptSet set = scriptsOf("local ids = { 7, 8 }\n" + onUse("id(1)", body));
		REQUIRE(set.unreadable.size() == 1);
		return set.unreadable[0];
	};
	const Unread sets = unread("player:setStorageValue(ids[1], 1)");
	CHECK(sets.kind == Unread::Kind::Number);
	CHECK(sets.hides_quest);
	for (const std::string ask : {"local a = player:getStorageValue(ids[1])", "if player:getStorageValue(ids[1]) == 1 then x() end"}) {
		CHECK(unread(ask).kind == Unread::Kind::Number);
		CHECK_FALSE(unread(ask).hides_quest);
	}
	const Unread after = unread("if os.time() > x then\n return true\nend\nplayer:setStorageValue(5, 1)");
	CHECK(after.kind == Unread::Kind::AfterCondition);
	CHECK(after.hides_quest);

	// Any number of the file may be the one.
	const ScriptSet set = scriptsOf("local ids = { 7, 8, 8, 0 }\n" + onUse("id(1)", "player:setStorageValue(ids[1], 1)"));
	std::set<uint32_t> numbers;
	for (const UnreadSet& one : set.unread_sets) {
		CHECK_FALSE(one.value);
		CHECK(numbers.insert(one.number).second);
	}
	CHECK(numbers == std::set<uint32_t>{1, 7, 8});
	CHECK(scriptsOf(onUse("id(1)", "local a = player:getStorageValue(ids[1])")).unread_sets.empty());
}

TEST_CASE("number_that_is_added_to_is_computed", "[script]") {
	Server server;
	server.script("levers.lua", onUse("id(9)", "for i = 1, 5 do player:setStorageValue(100 + i, 1) end"));
	const ScriptSet set = ReadScripts(server.files(), server.reader(), {});
	CHECK(set.branches.empty());
	REQUIRE(set.unreadable.size() == 1);
	CHECK(set.unreadable[0].kind == Unread::Kind::Number);
	CHECK(set.unreadable[0].hides_quest);
	CHECK(std::ranges::contains(set.unread_sets, 100U, &UnreadSet::number));
}
