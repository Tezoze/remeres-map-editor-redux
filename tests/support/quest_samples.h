#ifndef RME_TESTS_QUEST_SAMPLES_H_
#define RME_TESTS_QUEST_SAMPLES_H_

#include "quest/npc_dialogue.h"
#include "quest/quest_graph.h"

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
			texts_[name] = std::move(text);
			return *this;
		}
		Server& catalogFile(const std::string& key, std::string text) {
			files_.catalogs[key] = {.path = key, .relative = "npc/catalogs/" + key + ".lua", .layer = 0};
			texts_[key] = std::move(text);
			return *this;
		}

		Server& script(const std::string& name, std::string text) {
			files_.scripts.push_back({.path = name, .relative = "scripts/" + name, .layer = 0});
			texts_[name] = std::move(text);
			return *this;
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
		[[nodiscard]] std::string cut(const ServerFile& file, const SourcePlace& place) const {
			return texts_.at(file.path.string()).substr(place.begin, place.end - place.begin);
		}

	private:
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
			return BuildQuestBook(server.npcs(), server.scripts(), places, corrections);
		}
	};

} // namespace rme::quest::samples

#endif // RME_TESTS_QUEST_SAMPLES_H_
