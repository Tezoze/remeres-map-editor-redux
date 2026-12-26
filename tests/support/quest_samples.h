#ifndef RME_TESTS_QUEST_SAMPLES_H_
#define RME_TESTS_QUEST_SAMPLES_H_

#include "quest/npc_dialogue.h"
#include "quest/quest_file_set.h"
#include "quest/quest_graph.h"
#include "quest/quest_talk.h"
#include "quest/script_logs.h"
#include "quest/server_lists.h"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <format>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

// A small server folder that exists only in memory.
namespace rme::quest::samples {

	class Server {
	public:
		/// `rules` are the entries of the list, such as "{ when = {}, actions = {} },".
		Server& npc(const std::string& name, const std::string& rules) {
			return npcFile(
				name + ".lua",
				std::format("local npc = NpcType(\"{}\")\nnpc:dialogue(NpcDialogue({{ rules = {{\n{}\n}} }}))\n", name, rules)
			);
		}
		Server& npcFile(const std::string& name, std::string text) {
			files_.npcs.push_back({.path = name, .relative = "npc/scripts/" + name, .layer = 0});
			files_.lua_files.insert("npc/scripts/" + name);
			texts_[name] = std::move(text);
			return *this;
		}
		Server& catalogFile(const std::string& key, std::string text) {
			files_.catalogs[key] = {.path = key, .relative = "npc/catalogs/" + key + ".lua", .layer = 0};
			files_.lua_files.insert(files_.catalogs[key].relative);
			texts_[key] = std::move(text);
			return *this;
		}

		Server& script(const std::string& name, std::string text) {
			files_.scripts.push_back({.path = name, .relative = "scripts/" + name, .layer = 0});
			files_.lua_files.insert("scripts/" + name);
			texts_[name] = std::move(text);
			return *this;
		}

		/// `name` is below "scripts/quests/".
		Server& scriptLog(const std::string& name, std::string text) {
			const std::string relative = "scripts/quests/" + name;
			files_.script_logs.push_back({.path = relative, .relative = relative, .layer = 0});
			files_.lua_files.insert(relative);
			texts_[relative] = std::move(text);
			return *this;
		}

		/// `name` is below "quests/". Add them sorted, as the server reads them.
		Server& quest(const std::string& name, std::string text) {
			files_.quests.push_back({.path = "quests/" + name, .relative = "quests/" + name, .layer = 0});
			texts_["quests/" + name] = std::move(text);
			return *this;
		}

		/// The text of an items.ron. Without it nothing is known about items.
		Server& items(std::string text) {
			texts_["items.ron"] = std::move(text);
			lists_.items = ReadItemList(std::vector<std::filesystem::path>{"items.ron"}, reader());
			INFO(lists_.items.error);
			REQUIRE(lists_.items.isKnown());
			return *this;
		}

		/// The text of an outfits.xml. Without it nothing is known about outfits.
		Server& outfits(const std::string& text) {
			lists_.outfits = ReadOutfitList(text);
			INFO(lists_.outfits.error);
			REQUIRE(lists_.outfits.isKnown());
			return *this;
		}

		[[nodiscard]] const ServerLists& lists() const {
			return lists_;
		}
		[[nodiscard]] const ServerFiles& files() const {
			return files_;
		}
		[[nodiscard]] ReadFile reader() const {
			return [this](const std::filesystem::path& path) {
				const auto found = texts_.find(path.string());
				return found == texts_.end() ? std::nullopt : std::optional(found->second);
			};
		}
		[[nodiscard]] NpcSet npcs() const {
			NpcSet set = ReadNpcs(files_, reader(), {});
			for (const FileProblem& problem : set.problems) {
				FAIL(std::format("{}:{}: {}", set.files[problem.file].relative, problem.error.line, problem.error.message));
			}
			return set;
		}
		[[nodiscard]] ScriptSet scripts() const {
			ScriptSet set = ReadScripts(files_, reader(), {});
			for (const FileProblem& problem : set.problems) {
				FAIL(std::format("{}:{}: {}", set.files[problem.file].relative, problem.error.line, problem.error.message));
			}
			return set;
		}
		/// Their mistakes are part of the set.
		[[nodiscard]] QuestFileSet questFiles() const {
			return ReadQuestFiles(files_, reader(), ReadNpcs(files_, reader(), {}), lists_, {});
		}
		[[nodiscard]] std::string cut(const ServerFile& file, const SourcePlace& place) const {
			return texts_.at(file.path.string()).substr(place.begin, place.end - place.begin);
		}

	private:
		ServerLists lists_;
		ServerFiles files_;
		std::map<std::string, std::string> texts_;
	};

	/// A script that runs `body` when the item is used.
	inline std::string onUse(const std::string& trigger, const std::string& body) {
		return std::format(
			"local action = Action()\nfunction action.onUse(player, item, fromPosition, target, "
			"toPosition)\n{}\nend\naction:{}\naction:register()\n",
			body,
			trigger
		);
	}

	/// A script that runs `body` when someone steps on the tile.
	inline std::string onStepIn(const std::string& trigger, const std::string& body) {
		return std::format(
			"local moveevent = MoveEvent()\nfunction moveevent.onStepIn(creature, item, position, "
			"fromPosition)\n{}\nend\nmoveevent:{}\nmoveevent:register()\n",
			body,
			trigger
		);
	}

	/// Conditions and actions of a rule.
	inline std::string words(const std::string& word) {
		return std::format("{{ words = {{ \"{}\" }} }},", word);
	}
	/// Holds for the first words a player says to an NPC.
	inline const std::string GREETING = "{ situation = \"address\" },";
	inline std::string topic(int number) {
		return std::format("{{ expr = {{ session = \"topic\" }}, op = \"=\", rhs = {} }},", number);
	}
	inline std::string asks(int number, const std::string& op, int value) {
		return std::format("{{ expr = {{ questValue = {} }}, op = \"{}\", rhs = {} }},", number, op, value);
	}
	inline std::string has(int item) {
		return std::format("{{ expr = {{ count = {} }}, op = \">=\", rhs = 1 }},", item);
	}
	inline std::string sets(int number, int value) {
		return std::format("{{ setQuestValue = {{ id = {}, value = {} }} }},", number, value);
	}
	inline std::string setsTopic(int number) {
		return std::format("{{ set = {{ var = \"topic\", value = {} }} }},", number);
	}
	inline std::string setsType(int item) {
		return std::format("{{ set = {{ var = \"type\", value = {} }} }},", item);
	}
	inline std::string gives(const std::string& item) {
		return std::format("{{ create = {{ item = {}, count = 1 }} }},", item);
	}
	inline std::string takes(const std::string& item) {
		return std::format("{{ delete = {{ item = {}, count = 1 }} }},", item);
	}
	inline const std::string OF_TYPE = "{ session = \"type\" }";

	/// One entry of a chest table, inside "local chests = { … }".
	inline std::string chest(int action_id, int number, int item) {
		return std::format("[{}] = {{ storageValue = {}, item = {{ id = {}, count = 1 }} }},\n", action_id, number, item);
	}
	inline std::string chestTable(const std::string& chests) {
		return "local chests = {\n" + chests + "}\n";
	}

	/// One entry of a list of rules.
	inline std::string rule(const std::string& when, const std::string& actions) {
		return std::format("{{ when = {{ {} }}, actions = {{ {} }} }},\n", when, actions);
	}

	/// A quest file "Q" with the numbers a = 40, b = 41 and c = 42, which looks at x = 60 and y = 61.
	inline std::string questFile(const std::string& steps, const std::string& log = "") {
		return "return { name = \"Q\", numbers = { a = 40, b = 41, c = 42 }, uses = { x = 60, y = 61 }, steps = {\n" + steps + "}, " + log
			+ " }";
	}
	/// Steps of a quest file. The answers have braces of their own, `fields` have not.
	inline std::string talkStep(const std::string& name, const std::string& answers) {
		return std::format("{{ name = \"{}\", npc = \"Kevin\", answers = {{ {} }} }},\n", name, answers);
	}
	inline std::string useStep(const std::string& name, const std::string& fields, const std::string& tool = "") {
		return std::format("{{ name = \"{}\", use = {{ on = 9, at = {{ 1, 1, 7 }}{} }}, {} }},\n", name, tool, fields);
	}
	inline std::string walkStep(const std::string& name, int x, const std::string& fields) {
		return std::format("{{ name = \"{}\", walk = {{ at = {{ {}, 5, 7 }} }}, {} }},\n", name, x, fields);
	}

	/// The step of a rule of an NPC, or nothing when it is none.
	inline std::optional<uint32_t> stepOf(const QuestBook& book, const std::string& npc, uint32_t rule) {
		for (uint32_t i = 0; i < book.steps.size(); ++i) {
			const auto* answer = std::get_if<AnswerRef>(&book.steps[i].from);
			for (const auto& [index, at] : answer ? answer->at : std::vector<std::pair<uint32_t, uint32_t>>()) {
				if (book.npcs.npcs[index].name == npc && at == rule) {
					return i;
				}
			}
		}
		return std::nullopt;
	}

	inline std::string whenNumber(int number, int value, const std::string& body) {
		return std::format("if player:getStorageValue({}) == {} then\n {}\nend", number, value, body);
	}

	/// Files, a map and corrections that make a book.
	struct Sample {
		Server server;
		QuestPlaces places;
		Corrections corrections;

		[[nodiscard]] QuestBook book() const {
			QuestFileSet quest_files = server.questFiles();
			for (const FileProblem& problem : quest_files.problems) {
				FAIL(std::format("{}:{}: {}", quest_files.files[problem.file].relative, problem.error.line, problem.error.message));
			}
			NpcSet npcs = server.npcs();
			JoinTalks(npcs, quest_files);
			QuestBook made = BuildQuestBook(std::move(npcs), server.scripts(), std::move(quest_files), places, corrections);
			made.script_logs = ReadScriptLogs(server.files(), server.reader(), {});
			made.lists = server.lists();
			return made;
		}
	};

} // namespace rme::quest::samples

#endif // RME_TESTS_QUEST_SAMPLES_H_
