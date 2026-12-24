//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_NPC_DIALOGUE_H_
#define RME_QUEST_NPC_DIALOGUE_H_

#include "quest/compare.h"
#include "quest/server_files.h"

#include <cstdint>
#include <stop_token>
#include <string>
#include <vector>

// What the NPCs of a TFS-RUST server say, as the rules in their files. The names are those of its npc_dialogue.rs.
namespace rme::quest {

	enum class Operator : uint8_t { Plus, Minus, Times, Compare };
	enum class SessionVar : uint8_t { Topic, Price, Amount, Type, Data };

	struct Expr {
		enum class Kind : uint8_t {
			Literal,
			Session,
			SessionText,
			Capture,
			QuestValue,
			Count,
			CountMoney,
			Level,
			MagicLevel,
			Hp,
			Burning,
			Poison,
			Random,
			SpellKnown,
			SpellLevel,
			Discounted,
			Binary,
			Unknown,
		};
		Kind kind = Kind::Unknown;
		/// The number, slot, quest number or price; the lowest result of Random.
		int64_t first = 0;
		/// The highest result of Random.
		int64_t second = 0;
		SessionVar var = SessionVar::Topic;
		/// Of Binary. A comparison gives 1 or 0.
		Operator op = Operator::Plus;
		Compare compare = Compare::Equal;
		/// Count: the item. Binary: both sides.
		std::vector<Expr> parts;
		/// What Unknown looks like in the file.
		std::string source;
		bool operator==(const Expr&) const = default;
	};

	/// Calls `visit` for an expression and all its parts.
	void VisitExpr(const Expr& expr, const auto& visit) {
		visit(expr);
		for (const Expr& part : expr.parts) {
			VisitExpr(part, visit);
		}
	}

	struct Condition {
		enum class Kind : uint8_t { Situation, Words, Select, Capture, Property, Test, Custom, Unknown };
		Kind kind = Kind::Unknown;
		/// The words; or the one name of a situation, property or custom condition in lower case; or what Unknown looks like.
		std::vector<std::string> texts;
		uint8_t slot = 0;
		Expr left;
		Compare compare = Compare::Equal;
		Expr right;
		bool operator==(const Condition&) const = default;
	};

	struct NpcAction {
		enum class Kind : uint8_t {
			Say,
			Set,
			Idle,
			RepeatPrevious,
			Create,
			Delete,
			CreateMoney,
			DeleteMoney,
			SetQuestValue,
			Teleport,
			/// Nothing a quest depends on, such as an effect.
			Other,
			Unknown,
		};
		Kind kind = Kind::Unknown;
		/// The key in the file, such as "effectMe".
		std::string name;
		/// What is said, or what Unknown looks like.
		std::string text;
		SessionVar var = SessionVar::Topic;
		/// The item or the quest number.
		Expr target;
		/// The count, price or new value.
		Expr value;
	};

	/// False when it, or a part of it, cannot be read or runs code.
	[[nodiscard]] bool IsReadable(const Condition& condition);
	[[nodiscard]] bool IsReadable(const NpcAction& action);

	struct NpcRule {
		SourceRef where;
		/// The shared answers it comes from, or empty.
		std::string catalog;
		std::vector<Condition> when;
		std::vector<NpcAction> actions;
	};

	struct NpcScript {
		std::string name;
		uint32_t file = 0;
		/// In the order in which the server puts them together.
		std::vector<NpcRule> rules;
		std::vector<std::string> catalogs;
		/// Everything that could not be read, inside a rule or around them.
		std::vector<Unread> unreadable;
	};

	struct NpcSet {
		std::vector<ServerFile> files;
		std::vector<NpcScript> npcs;
		std::vector<FileProblem> problems;
		/// By code around the answers, or by answers that cannot be read.
		std::vector<UnreadSet> unread_sets;
	};

	[[nodiscard]] NpcSet ReadNpcs(const ServerFiles& files, const ReadFile& read, std::stop_token stop);

} // namespace rme::quest

#endif // RME_QUEST_NPC_DIALOGUE_H_
