//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_QUEST_QUEST_FLOW_H_
#define RME_QUEST_QUEST_FLOW_H_

#include "quest/quest_words.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

// The boxes that show a quest, and where they stand in a window.
namespace rme::quest {

	/// What to show in a box: an NPC, an item or, when both are empty, nothing.
	struct QuestPicture {
		std::string npc;
		uint32_t item = 0;
		bool operator==(const QuestPicture&) const = default;
	};

	/// What a box says while the quest is played.
	enum class PlayMark : uint8_t { None, Possible, Done, Waiting };

	struct FlowBox {
		uint32_t step = 0;
		QuestPicture picture;
		/// How often a player does it before the next box of the row.
		uint32_t times = 1;
		std::string title;
		/// What to say.
		std::string line;
		std::string effect;
		/// It was already possible before the box to its left.
		bool beside = false;
		/// False: no walk reaches it, or the search stopped before.
		bool reached = true;
		/// False: a part of it can only be seen in the script.
		bool certain = true;
		PlayMark mark = PlayMark::None;
		/// How often the player did it in this game.
		uint32_t done = 0;
	};

	struct FlowLane {
		/// Empty, "or", "needs first: ...", "also possible", "not reached", "search stopped", "see script" or "done by a script".
		std::string label;
		std::vector<FlowBox> boxes;
		/// False: nobody knows in which order its steps come.
		bool ordered = true;
	};

	struct FlowRow {
		/// Index into Quest::rows. Nothing for a mission and for a group of loose steps.
		std::optional<uint32_t> row;
		std::string name;
		std::vector<FlowLane> lanes;
		/// A group of loose steps, which the user can fold.
		bool folds = false;
		/// Only its title is shown.
		bool folded = false;
	};

	/// Rows in the order in which a player gets to them. A walk gets a lane only for what the walks before it did not show.
	/// A quest with a quest log has a row for each mission instead, and then its loose steps in groups that fold.
	[[nodiscard]] std::vector<FlowRow>
	BuildFlow(const QuestBook& book, const Quest& quest, const QuestWalks& walks, const ItemName& item_name);

	/// A step that is possible again says so, even when it was done before.
	void MarkFlow(std::span<FlowRow> rows, const QuestPlay& play);

	/// The name. A group also says how many steps it has, and how many of them need a look.
	[[nodiscard]] std::string TitleOf(const FlowRow& row);

	/// The chests that belong to no quest, in one row without an order. Empty when there are none.
	[[nodiscard]] std::vector<FlowRow> SingleChests(const QuestBook& book, const ItemName& item_name);

	struct FlowSizes {
		float box_width = 0;
		float box_height = 0;
		float gap = 0;
		float row_gap = 0;
		float title_height = 0;
		float label_height = 0;
		float margin = 0;
	};

	struct FlowArea {
		size_t row = 0;
		size_t lane = 0;
		size_t box = 0;
		float x = 0;
		float y = 0;
		float width = 0;
		float height = 0;
	};

	struct FlowPicture {
		/// In the order of rows, lanes and boxes.
		std::vector<FlowArea> boxes;
		/// Where the title of each row begins. The label of a lane stands right above its first box.
		std::vector<float> row_tops;
		float height = 0;
	};

	/// Lanes that are too long for the width go on in the next line. A folded row has a title and no boxes.
	[[nodiscard]] FlowPicture LayOutFlow(std::span<const FlowRow> rows, float width, const FlowSizes& sizes);
	/// The box at this point, or nullptr.
	[[nodiscard]] const FlowArea* BoxAt(const FlowPicture& picture, float x, float y);
	/// The index of the row at this height, title included.
	[[nodiscard]] std::optional<size_t> RowAt(const FlowPicture& picture, float y);

	/// The index of the row whose title is at this height.
	[[nodiscard]] std::optional<size_t> TitleAt(const FlowPicture& picture, float y, const FlowSizes& sizes);

	enum class Direction : uint8_t { Left, Right, Up, Down };
	/// The box to go to from FlowPicture::boxes[from], or the same one at the edge.
	[[nodiscard]] size_t NextBox(const FlowPicture& picture, size_t from, Direction direction);

} // namespace rme::quest

#endif // RME_QUEST_QUEST_FLOW_H_
