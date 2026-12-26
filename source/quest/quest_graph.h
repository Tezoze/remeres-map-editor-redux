//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_QUEST_GRAPH_H_
#define RME_QUEST_QUEST_GRAPH_H_

#include "quest/npc_dialogue.h"
#include "quest/quest_file_set.h"
#include "quest/quest_places.h"
#include "quest/quest_scripts.h"
#include "quest/script_logs.h"
#include "quest/server_lists.h"

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <variant>
#include <vector>

// Joins what NPCs, chests and scripts do to steps, steps to quests, and the steps of a quest to rows.
namespace rme::quest {

	/// NPC and rule; several NPCs for a shared answer, and several rules for other words.
	struct AnswerRef {
		std::vector<std::pair<uint32_t, uint32_t>> at;
	};
	struct ChestRef {
		uint32_t chest = 0;
	};
	struct BranchRef {
		uint32_t branch = 0;
	};
	/// A place or a script of a quest file. Its talks are answers, as those of the NPC itself.
	struct FileRef {
		QuestStepRef at;
	};

	/// The door in front of a chest.
	struct StepDoor {
		/// All of them must hold before it opens.
		std::vector<NumberTest> needs;
		/// Index into QuestPlaces::doors, when the map says what it asks for.
		std::optional<uint32_t> on_map;
		/// It is a door of a quest file that asks for more than numbers, or in several ways. `needs` is empty then.
		bool asks_more = false;
	};

	struct Step {
		std::variant<AnswerRef, ChestRef, BranchRef, FileRef> from;
		/// Of a step in a quest file, else empty.
		std::string title;
		/// A player can do it whenever it fits, even when no number and no item of the quest changes.
		bool counts_always = false;
		/// NPC names, or empty.
		std::vector<std::string> who;
		std::vector<NumberTest> needs;
		/// Asked earlier in the conversation, whichever way it went.
		std::vector<NumberTest> needs_before;
		std::vector<ChestItem> needs_items;
		/// Items a player must have too few of, such as one that got lost.
		std::vector<uint32_t> lacks_items;
		std::vector<NumberAssignment> sets;
		/// How much a step of a quest file adds to a number. Each stands in `sets` too, without a value.
		std::vector<QuestNumberValue> adds;
		std::vector<ChestItem> gives;
		std::vector<ChestItem> takes;
		std::vector<Position> places;
		/// Must be open first.
		std::optional<StepDoor> door;
		/// Doors of this quest that stand at no chest.
		std::vector<uint32_t> maybe_doors;
		/// Its own part can be read in full.
		bool certain = true;

		/// The door in front of it can be judged, too.
		[[nodiscard]] bool isCertain() const {
			return certain && !(door && door->asks_more);
		}
	};

	struct QuestRow {
		std::vector<uint32_t> numbers;
		std::vector<uint32_t> steps;
		std::string name;
	};

	struct Quest {
		std::vector<uint32_t> numbers;
		std::vector<QuestRow> rows;
		std::vector<uint32_t> steps;
		/// Doors that ask for one of its numbers.
		std::vector<uint32_t> doors;
		/// Items one step gives and another takes, asks for or uses.
		std::set<uint32_t> items;
		std::string name;
		bool hidden = false;
		/// Index into QuestFileSet::quests. Nothing outside joins such a quest, and corrections can only hide it.
		std::optional<uint32_t> file;
	};

	/// What the user changed by hand.
	struct Corrections {
		/// For the quest that holds this number.
		struct QuestName {
			uint32_t number = 0;
			std::string name;
			bool hidden = false;
		};
		struct Row {
			std::vector<uint32_t> numbers;
			std::string name;
		};
		struct DoorLink {
			Position door;
			Position chest;
		};
		std::vector<QuestName> quests;
		std::vector<Row> rows;
		std::vector<std::vector<uint32_t>> together;
		/// Each list becomes a group of its own, before anything is put together.
		std::vector<std::vector<uint32_t>> apart;
		/// Of the open map.
		std::vector<DoorLink> doors;
	};

	struct QuestBook {
		NpcSet npcs;
		ScriptSet scripts;
		QuestFileSet quest_files;
		/// Only shown, no quest is made of them. BuildQuestBook leaves it empty.
		ScriptLogSet script_logs;
		/// What the quest files were compared with. BuildQuestBook leaves it empty.
		ServerLists lists;
		QuestPlaces places;
		std::vector<Step> steps;
		/// By their lowest number.
		std::vector<Quest> quests;
		/// Steps that belong to no quest, because nothing else has to do with the number of the chest.
		std::vector<uint32_t> single_chests;
		/// The NPCs that use a file of shared answers.
		std::map<std::string, std::vector<std::string>> catalog_users;
	};

	/// The talks of the quest files must be in `npcs` already, see JoinTalks.
	[[nodiscard]] QuestBook
	BuildQuestBook(NpcSet npcs, ScriptSet scripts, QuestFileSet quest_files, QuestPlaces places, const Corrections& corrections);
	/// The quest that holds the number, or nullptr.
	[[nodiscard]] const Quest* QuestOf(const QuestBook& book, uint32_t number);
	/// The steps of any quest that set the number to the value; when none does, those that may.
	[[nodiscard]] std::vector<uint32_t> StepsThatSet(const QuestBook& book, uint32_t number, int64_t value);

} // namespace rme::quest

#endif // RME_QUEST_QUEST_GRAPH_H_
