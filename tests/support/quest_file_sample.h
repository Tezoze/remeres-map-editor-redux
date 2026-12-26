#ifndef RME_TESTS_QUEST_FILE_SAMPLE_H_
#define RME_TESTS_QUEST_FILE_SAMPLE_H_

#include <string>

namespace rme::quest::samples {

	/// A quest file with every field there is.
	inline const std::string EVERYTHING = R"(-- a comment
return {
	name = "The lost key",
	numbers = { key = 50001, chest = 50002, count = 50003 },
	uses = { other = 7 },
	steps = {
		{
			name = "Talk",
			npc = "Eleonore",
			answers = {
				{
					words = { "parrot$", "chest$" },
					after = "before",
					needs = { key = { max = 1 }, chest = 2, other = { min = 3 } },
					level = 8,
					premium = true,
					has = { { id = 100 } },
					wears = { { id = 101 }, { id = 102 } },
					takes = { { id = 2970, key = 4711 } },
					takes_money = 20,
					gives = {
						{ id = 2853, inside = { { id = 3031, count = 50 }, { id = 2874, fluid = "Wine" } } },
						{ id = 3200, charges = 5, text = "read me" },
					},
					gives_money = 30,
					gives_experience = 40,
					gives_outfit = { looks = { 251, 252 }, addon = 1 },
					says = { "One.", "Two." },
					effect = 15,
					sets = { key = 1, chest = 0 },
					adds = { count = 1 },
					asks = "key found",
				},
				{ words = "yes$", says = "Bye.", ends = true, teleport = { 10, 20, 7 } },
			},
		},
		{
			name = "Tree",
			use = { on = 6094, at = { 101, 100, 7 }, tool = 3452 },
			needs = { key = 0 },
			wears = { { id = 103 } },
			gives_experience = 60,
			gives_outfit = { looks = { 128 } },
			drops = { { id = 3004, at = { 102, 100, 7 } } },
			says = "Something falls.",
			otherwise = "Nothing.",
			adds = { count = 2 },
		},
		{ name = "Chest", chest = { item = 2472, at = { 100, 101, 7 } }, once = "chest", gives_money = 50, gives_outfit = { looks = { 289 } }, adds = { count = 3 } },
		{ name = "Door", door = { item = 1642, at = { 99, 100, 7 } }, gives_outfit = { looks = { 288 }, addon = 2 }, adds = { count = 4 } },
		{
			name = "Barrier",
			walk = { at = { 98, 100, 0 } },
			teleport = { 110, 100, 7 },
			gives_outfit = { looks = { 130 } },
			adds = { count = 5 },
			otherwise = { says = "No.", teleport = { 99, 101, 7 } },
		},
		{ name = "Script", script = "scripts/rake.lua", needs = { other = 1 }, sets = { key = 2 } },
	},
	log = {
		starts = { key = 1 },
		one_completes = true,
		missions = { { name = "The key", number = "key", texts = { [1] = "Find it, {key} of 3.", [3] = "Done." } } },
	},
};
)";

} // namespace rme::quest::samples

#endif // RME_TESTS_QUEST_FILE_SAMPLE_H_
