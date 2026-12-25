//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_UI_QUESTS_QUEST_FLOW_CANVAS_H_
#define RME_UI_QUESTS_QUEST_FLOW_CANVAS_H_

#include "util/nanovg_canvas.h"
#include "quest/quest_flow.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>

/// Draws the boxes of one quest and lets the user pick one.
class QuestFlowCanvas : public NanoVGCanvas {
public:
	explicit QuestFlowCanvas(wxWindow* parent);

	/// Nothing is selected afterwards.
	void ShowFlow(std::vector<rme::quest::FlowRow> rows);
	/// The same boxes with other marks. What is selected stays so, and nothing moves.
	void UpdateFlow(std::vector<rme::quest::FlowRow> rows);
	/// One sentence instead of boxes.
	void ShowMessage(std::string message);
	/// Selects the first box of the step and scrolls to it. Opens the group it is in. Calls nothing.
	void SelectStep(std::optional<uint32_t> step);

	/// Without a step after a click beside the boxes.
	std::function<void(std::optional<uint32_t> step)> on_select;
	/// Enter or a double click.
	std::function<void(uint32_t step)> on_jump;
	/// The index into Quest::rows, and a point in this window. Not for a mission or a group of loose steps.
	std::function<void(uint32_t row, wxPoint at)> on_row_menu;

protected:
	void OnNanoVGPaint(NVGcontext* vg, int width, int height) override;
	wxSize DoGetBestClientSize() const override;

private:
	/// What fits into a box, so that it is not measured again for every frame.
	struct BoxText {
		std::string title;
		std::vector<std::string> lines;
		/// How many of the lines are what to say.
		size_t said = 0;
	};

	std::vector<rme::quest::FlowRow> rows_;
	/// One per row, see TitleOf.
	std::vector<std::string> titles_;
	/// The names of the groups that are not folded.
	std::set<std::string> open_;
	std::string message_;
	rme::quest::FlowPicture picture_;
	/// One per box; empty until the box is drawn.
	std::vector<std::optional<BoxText>> texts_;
	/// Indexes into FlowPicture::boxes.
	std::optional<size_t> selected_;
	std::optional<size_t> hovered_;
	/// The last press folded a title. What is under the pointer now was not meant by a double click.
	bool toggled_ = false;

	void setRows(std::vector<rme::quest::FlowRow> rows);
	void layOut();
	/// Folds or opens a group. The selected box stays selected when it can still be seen.
	void toggle(size_t row);
	[[nodiscard]] const rme::quest::FlowBox& boxAt(size_t index) const;
	[[nodiscard]] std::optional<size_t> indexAt(const wxPoint& point) const;
	void select(size_t index);
	void scrollTo(size_t index);

	[[nodiscard]] BoxText fitText(NVGcontext* vg, const rme::quest::FlowBox& box, float width) const;
	void drawBox(NVGcontext* vg, size_t index);
	void drawMark(NVGcontext* vg, const rme::quest::FlowBox& box, float x, float y) const;
	void drawPicture(NVGcontext* vg, const rme::quest::QuestPicture& picture, float x, float y);
	void drawLink(NVGcontext* vg, const rme::quest::FlowArea& area, bool beside) const;
	void drawTitle(NVGcontext* vg, size_t row) const;
	void drawLabel(NVGcontext* vg, const rme::quest::FlowArea& area) const;
	[[nodiscard]] float titleWidth() const;

	void onSize(wxSizeEvent& event);
	void onLeftDown(wxMouseEvent& event);
	void onDoubleClick(wxMouseEvent& event);
	void onRightDown(wxMouseEvent& event);
	void onMotion(wxMouseEvent& event);
	void onLeave(wxMouseEvent& event);
	void onKeyDown(wxKeyEvent& event);
};

#endif // RME_UI_QUESTS_QUEST_FLOW_CANVAS_H_
