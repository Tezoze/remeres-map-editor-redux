#ifndef RME_TESTS_QUEST_SAMPLES_H_
#define RME_TESTS_QUEST_SAMPLES_H_

#include "quest/npc_dialogue.h"
#include "quest/quest_scripts.h"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <format>
#include <map>
#include <optional>
#include <string>
#include <utility>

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

	/// One entry of a list of rules.
	inline std::string rule(const std::string& when, const std::string& actions) {
		return std::format("{{ when = {{ {} }}, actions = {{ {} }} }},\n", when, actions);
	}

} // namespace rme::quest::samples

#endif // RME_TESTS_QUEST_SAMPLES_H_
