//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_NPC_DIALOGUE_H_
#define RME_QUEST_NPC_DIALOGUE_H_

#include "quest/compare.h"
#include "quest/server_files.h"

#include <compare>
#include <cstdint>
#include <optional>
#include <stop_token>
#include <string>
#include <string_view>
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

	/// A step of a quest file, by its index in QuestFileSet::quests and QuestFile::steps.
	struct QuestStepRef {
		uint32_t quest = 0;
		uint32_t step = 0;
		auto operator<=>(const QuestStepRef&) const = default;
	};

	/// One answer of such a step, by its index in QuestTalk::answers.
	struct QuestAnswerRef {
		QuestStepRef at;
		uint32_t answer = 0;
	};

	struct NpcRule {
		SourceRef where;
		/// The shared answers it comes from, or empty.
		std::string catalog;
		std::vector<Condition> when;
		std::vector<NpcAction> actions;
		/// Set for an answer that a quest file put there.
		std::optional<QuestAnswerRef> of_file;
	};

	struct NpcScript {
		std::string name;
		uint32_t file = 0;
		/// Its file gives it a talk, even one without rules.
		bool has_dialogue = false;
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

	/// Whether two names of NPCs are the same for the server.
	[[nodiscard]] bool SameName(std::string_view a, std::string_view b);
	/// Index into NpcSet::npcs. Of two with the same name the server knows the last.
	[[nodiscard]] std::optional<uint32_t> FindNpc(const NpcSet& set, std::string_view name);

	[[nodiscard]] NpcSet ReadNpcs(const ServerFiles& files, const ReadFile& read, std::stop_token stop);

} // namespace rme::quest

#endif // RME_QUEST_NPC_DIALOGUE_H_
