//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#include "app/main.h"

#include "ui/quests/quest_flow_canvas.h"

#include "game/creatures.h"
#include "rendering/core/graphics.h"
#include "ui/gui.h"
#include "ui/theme.h"
#include "util/grid_cell_renderer.h"

#include <nanovg.h>

#include <algorithm>
#include <array>
#include <format>
#include <string_view>
#include <utility>

using namespace rme::quest;
using rme::ui::grid::NvgColor;

namespace {

	// All sizes are for 100 % scaling.
	constexpr int BOX_WIDTH = 230;
	constexpr int BOX_HEIGHT = 78;
	/// Room for an arrow, also before the first box of a line.
	constexpr int GAP = 26;
	constexpr int ROW_GAP = 30;
	constexpr int TITLE_HEIGHT = 26;
	constexpr int LABEL_HEIGHT = 20;
	constexpr int PADDING = 8;
	constexpr int PICTURE = 40;
	constexpr int LINE_HEIGHT = 15;
	constexpr size_t MAX_LINES = 3;

	constexpr int TITLE_FONT = 13;
	constexpr int TEXT_FONT = 11;
	constexpr int ROW_FONT = 15;
	constexpr int MARK_FONT = 10;
	constexpr int MARK_HEIGHT = 11;

	constexpr const char* NORMAL = "sans";
	constexpr const char* BOLD = "sans-bold";
	constexpr std::string_view DOTS = "\xE2\x80\xA6";
	constexpr std::string_view TIMES = "\xC3\x97";

	/// FromDIP for sizes that are drawn.
	float dip(int size) {
		return static_cast<float>(wxWindow::FromDIP(size, nullptr));
	}

	FlowSizes flowSizes() {
		return {
			.box_width = dip(BOX_WIDTH),
			.box_height = dip(BOX_HEIGHT),
			.gap = dip(GAP),
			.row_gap = dip(ROW_GAP),
			.title_height = dip(TITLE_HEIGHT),
			.label_height = dip(LABEL_HEIGHT),
			.margin = dip(GAP),
		};
	}

	void setFont(NVGcontext* vg, const char* face, int size) {
		nvgFontFace(vg, face);
		nvgFontSize(vg, dip(size));
		nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);
	}

	float widthOf(NVGcontext* vg, std::string_view text) {
		return nvgTextBounds(vg, 0, 0, text.data(), text.data() + text.size(), nullptr);
	}

	void drawText(NVGcontext* vg, float x, float y, std::string_view text) {
		nvgText(vg, x, y, text.data(), text.data() + text.size());
	}

	/// The text with dots at its end, as much of it as fits.
	std::string withDots(NVGcontext* vg, std::string_view text, float width) {
		std::string shorter = std::format("{}{}", text, DOTS);
		while (!text.empty() && widthOf(vg, shorter) > width) {
			// A letter can have several bytes.
			do {
				text.remove_suffix(1);
			} while (!text.empty() && (static_cast<unsigned char>(text.back()) & 0x80) != 0);
			shorter = std::format("{}{}", text, DOTS);
		}
		return shorter;
	}

	std::string fitLine(NVGcontext* vg, std::string_view text, float width) {
		return widthOf(vg, text) <= width ? std::string(text) : withDots(vg, text, width);
	}

	void addLines(NVGcontext* vg, std::string_view text, float width, size_t most, std::vector<std::string>& lines) {
		std::array<NVGtextRow, MAX_LINES> rows;
		const char* const end = text.data() + text.size();
		const int count = nvgTextBreakLines(vg, text.data(), end, width, rows.data(), static_cast<int>(std::min(most, rows.size())));
		for (int i = 0; i < count; ++i) {
			const std::string_view line(rows[i].start, rows[i].end);
			lines.push_back(i + 1 == count && rows[i].next < end ? withDots(vg, line, width) : std::string(line));
		}
	}

} // namespace

QuestFlowCanvas::QuestFlowCanvas(wxWindow* parent) : NanoVGCanvas(parent) {
	Bind(wxEVT_SIZE, &QuestFlowCanvas::onSize, this);
	Bind(wxEVT_LEFT_DOWN, &QuestFlowCanvas::onLeftDown, this);
	Bind(wxEVT_LEFT_DCLICK, &QuestFlowCanvas::onDoubleClick, this);
	Bind(wxEVT_RIGHT_DOWN, &QuestFlowCanvas::onRightDown, this);
	Bind(wxEVT_MOTION, &QuestFlowCanvas::onMotion, this);
	Bind(wxEVT_LEAVE_WINDOW, &QuestFlowCanvas::onLeave, this);
	Bind(wxEVT_KEY_DOWN, &QuestFlowCanvas::onKeyDown, this);
}

wxSize QuestFlowCanvas::DoGetBestClientSize() const {
	return FromDIP(wxSize(2 * BOX_WIDTH + 3 * GAP, 3 * BOX_HEIGHT));
}

void QuestFlowCanvas::setRows(std::vector<FlowRow> rows) {
	rows_ = std::move(rows);
	titles_.clear();
	for (FlowRow& row : rows_) {
		row.folded = row.folds && !open_.contains(row.name);
		titles_.push_back(TitleOf(row));
	}
}

void QuestFlowCanvas::ShowFlow(std::vector<FlowRow> rows) {
	setRows(std::move(rows));
	message_.clear();
	selected_.reset();
	layOut();
	SetScrollPosition(0);
}

void QuestFlowCanvas::UpdateFlow(std::vector<FlowRow> rows) {
	setRows(std::move(rows));
	Refresh();
}

void QuestFlowCanvas::ShowMessage(std::string message) {
	ShowFlow({});
	message_ = std::move(message);
}

void QuestFlowCanvas::SelectStep(std::optional<uint32_t> step) {
	selected_.reset();
	const auto shows_step = [&](const FlowRow& row) {
		return std::ranges::any_of(row.lanes, [&](const FlowLane& lane) {
			return std::ranges::contains(lane.boxes, *step, &FlowBox::step);
		});
	};
	if (step) {
		if (const auto row = std::ranges::find_if(rows_, shows_step); row != rows_.end() && row->folded) {
			toggle(static_cast<size_t>(row - rows_.begin()));
		}
	}
	for (size_t i = 0; step && !selected_ && i < picture_.boxes.size(); ++i) {
		if (boxAt(i).step == *step) {
			selected_ = i;
			scrollTo(i);
		}
	}
	Refresh();
}

void QuestFlowCanvas::layOut() {
	picture_ = LayOutFlow(rows_, static_cast<float>(GetClientSize().x), flowSizes());
	texts_.assign(picture_.boxes.size(), std::nullopt);
	hovered_.reset();
	UpdateScrollbar(rows_.empty() ? 0 : static_cast<int>(picture_.height));
	Refresh();
}

void QuestFlowCanvas::toggle(size_t row) {
	const std::optional<FlowArea> selected = selected_ ? std::optional(picture_.boxes[*selected_]) : std::nullopt;
	rows_[row].folded = !rows_[row].folded;
	if (rows_[row].folded) {
		open_.erase(rows_[row].name);
	} else {
		open_.insert(rows_[row].name);
	}
	selected_.reset();
	layOut();
	if (!selected) {
		return;
	}
	const auto same = std::ranges::find_if(picture_.boxes, [&](const FlowArea& area) {
		return area.row == selected->row && area.lane == selected->lane && area.box == selected->box;
	});
	if (same != picture_.boxes.end()) {
		selected_ = static_cast<size_t>(same - picture_.boxes.begin());
	} else if (on_select) {
		on_select(std::nullopt);
	}
}

const FlowBox& QuestFlowCanvas::boxAt(size_t index) const {
	const FlowArea& area = picture_.boxes[index];
	return rows_[area.row].lanes[area.lane].boxes[area.box];
}

std::optional<size_t> QuestFlowCanvas::indexAt(const wxPoint& point) const {
	const FlowArea* area = BoxAt(picture_, static_cast<float>(point.x), static_cast<float>(point.y + GetScrollPosition()));
	return area ? std::optional(static_cast<size_t>(area - picture_.boxes.data())) : std::nullopt;
}

void QuestFlowCanvas::select(size_t index) {
	selected_ = index;
	scrollTo(index);
	Refresh();
	if (on_select) {
		on_select(boxAt(index).step);
	}
}

void QuestFlowCanvas::scrollTo(size_t index) {
	const FlowArea& area = picture_.boxes[index];
	// The heading above it should be seen as well.
	const int top = static_cast<int>(area.y - dip(TITLE_HEIGHT + LABEL_HEIGHT));
	const int bottom = static_cast<int>(area.y + area.height + dip(PADDING));
	const int height = GetClientSize().y;
	if (top < GetScrollPosition()) {
		SetScrollPosition(top);
	} else if (bottom > GetScrollPosition() + height) {
		SetScrollPosition(bottom - height);
	}
}

QuestFlowCanvas::BoxText QuestFlowCanvas::fitText(NVGcontext* vg, const FlowBox& box, float width) const {
	BoxText text;
	setFont(vg, BOLD, TITLE_FONT);
	const std::string times = box.times > 1 ? std::format(" {}{}", TIMES, box.times) : "";
	text.title = fitLine(vg, box.title, width - widthOf(vg, times)) + times;
	setFont(vg, NORMAL, TEXT_FONT);
	// The last line says "see script".
	const size_t most = box.certain ? MAX_LINES : MAX_LINES - 1;
	addLines(vg, box.line, width, box.effect.empty() ? most : most - 1, text.lines);
	text.said = text.lines.size();
	addLines(vg, box.effect, width, most - text.said, text.lines);
	return text;
}

void QuestFlowCanvas::OnNanoVGPaint(NVGcontext* vg, int width, int height) {
	const auto top = static_cast<float>(GetScrollPosition());
	if (rows_.empty()) {
		setFont(vg, NORMAL, TITLE_FONT);
		nvgFillColor(vg, NvgColor(Theme::Role::TextSubtle));
		nvgTextBox(
			vg,
			dip(GAP),
			top + dip(GAP),
			std::max(1.0f, static_cast<float>(width) - 2 * dip(GAP)),
			message_.data(),
			message_.data() + message_.size()
		);
		return;
	}
	const float bottom = top + static_cast<float>(height);
	for (size_t row = 0; row < rows_.size(); ++row) {
		if (picture_.row_tops[row] + dip(TITLE_HEIGHT) >= top && picture_.row_tops[row] <= bottom) {
			drawTitle(vg, row);
		}
	}
	const float above = dip(LABEL_HEIGHT);
	for (size_t i = 0; i < picture_.boxes.size(); ++i) {
		const FlowArea& area = picture_.boxes[i];
		if (area.y + area.height < top || area.y - above > bottom) {
			continue;
		}
		if (area.box == 0) {
			drawLabel(vg, area);
		} else if (rows_[area.row].lanes[area.lane].ordered) {
			drawLink(vg, area, boxAt(i).beside);
		}
		drawBox(vg, i);
	}
}

float QuestFlowCanvas::titleWidth() const {
	return std::max(1.0f, static_cast<float>(GetClientSize().x) - 2 * dip(GAP));
}

void QuestFlowCanvas::drawTitle(NVGcontext* vg, size_t row) const {
	const float x = dip(GAP);
	const float y = picture_.row_tops[row];
	setFont(vg, BOLD, ROW_FONT);
	nvgFillColor(vg, NvgColor(Theme::Role::Text));
	drawText(vg, x, y, fitLine(vg, titles_[row], titleWidth()));
	if (!rows_[row].folds) {
		return;
	}
	// To the right when folded, else down.
	const float arm = dip(4);
	const float centre_x = x - dip(GAP) / 2;
	const float centre_y = y + dip(ROW_FONT) / 2;
	nvgBeginPath(vg);
	if (rows_[row].folded) {
		nvgMoveTo(vg, centre_x - arm / 2, centre_y - arm);
		nvgLineTo(vg, centre_x + arm, centre_y);
		nvgLineTo(vg, centre_x - arm / 2, centre_y + arm);
	} else {
		nvgMoveTo(vg, centre_x - arm, centre_y - arm / 2);
		nvgLineTo(vg, centre_x + arm, centre_y - arm / 2);
		nvgLineTo(vg, centre_x, centre_y + arm);
	}
	nvgClosePath(vg);
	nvgFill(vg);
}

void QuestFlowCanvas::drawLabel(NVGcontext* vg, const FlowArea& area) const {
	if (const std::string& label = rows_[area.row].lanes[area.lane].label; !label.empty()) {
		setFont(vg, NORMAL, TEXT_FONT);
		nvgFillColor(vg, NvgColor(Theme::Role::TextSubtle));
		drawText(vg, area.x, area.y - dip(LABEL_HEIGHT), fitLine(vg, label, titleWidth()));
	}
}

void QuestFlowCanvas::drawLink(NVGcontext* vg, const FlowArea& area, bool beside) const {
	const float middle = area.y + area.height / 2;
	const float centre = area.x - dip(GAP) / 2;
	const float arm = dip(5);
	nvgBeginPath(vg);
	nvgMoveTo(vg, centre - arm, middle);
	nvgLineTo(vg, centre + arm, middle);
	if (beside) {
		nvgMoveTo(vg, centre, middle - arm);
		nvgLineTo(vg, centre, middle + arm);
	} else {
		nvgMoveTo(vg, centre + arm - dip(4), middle - dip(4));
		nvgLineTo(vg, centre + arm, middle);
		nvgLineTo(vg, centre + arm - dip(4), middle + dip(4));
	}
	nvgStrokeColor(vg, NvgColor(Theme::Role::TextSubtle));
	nvgStrokeWidth(vg, dip(2));
	nvgStroke(vg);
}

void QuestFlowCanvas::drawBox(NVGcontext* vg, size_t index) {
	const FlowArea& area = picture_.boxes[index];
	const FlowBox& box = boxAt(index);
	const bool hovered = hovered_ == index;
	const bool selected = selected_ == index;
	const float padding = dip(PADDING);
	const float text_x = area.x + padding + dip(PICTURE) + padding;
	std::optional<BoxText>& text = texts_[index];
	if (!text) {
		text = fitText(vg, box, area.x + area.width - padding - text_x);
	}

	const bool possible = box.mark == PlayMark::Possible;
	const bool waiting = box.mark == PlayMark::Waiting;
	// A possible step has the border of the selected one, so that one gets a thicker border.
	const float line = selected ? dip(possible ? 4 : 2) : possible || !box.certain ? dip(2) : dip(1);
	nvgSave(vg);
	if (waiting && !selected) {
		nvgGlobalAlpha(vg, 0.55f);
	}
	nvgBeginPath(vg);
	nvgRoundedRect(vg, area.x + line / 2, area.y + line / 2, area.width - line, area.height - line, dip(4));
	// A box no walk reaches has no filling.
	if (box.reached || hovered) {
		nvgFillColor(vg, NvgColor(hovered ? Theme::Role::CardBaseHover : Theme::Role::CardBase));
		nvgFill(vg);
	}
	nvgStrokeColor(
		vg,
		NvgColor(
			selected || possible ? Theme::Role::Accent
				: !box.certain   ? Theme::Role::Warning
								 : Theme::Role::CardBorder
		)
	);
	nvgStrokeWidth(vg, line);
	nvgStroke(vg);

	{
		const HoverAnimation animation(*this, hovered);
		drawPicture(vg, box.picture, area.x + padding, area.y + padding);
	}
	drawMark(vg, box, area.x + padding + dip(PICTURE) / 2, area.y + padding + dip(PICTURE + 2));

	float y = area.y + padding;
	setFont(vg, BOLD, TITLE_FONT);
	nvgFillColor(vg, NvgColor(box.reached ? Theme::Role::Text : Theme::Role::TextSubtle));
	drawText(vg, text_x, y, text->title);
	y += dip(LINE_HEIGHT + 2);
	setFont(vg, NORMAL, TEXT_FONT);
	for (size_t i = 0; i < text->lines.size(); ++i) {
		nvgFillColor(vg, NvgColor(i < text->said && box.reached ? Theme::Role::Text : Theme::Role::TextSubtle));
		drawText(vg, text_x, y, text->lines[i]);
		y += dip(LINE_HEIGHT);
	}
	if (!box.certain) {
		nvgFillColor(vg, NvgColor(Theme::Role::Warning));
		drawText(vg, text_x, y, "see script");
	}
	nvgRestore(vg);
}

void QuestFlowCanvas::drawMark(NVGcontext* vg, const FlowBox& box, float x, float y) const {
	setFont(vg, BOLD, MARK_FONT);
	nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_TOP);
	nvgFillColor(vg, NvgColor(Theme::Role::Text));
	if (box.mark == PlayMark::Possible) {
		drawText(vg, x, y, "possible");
		y += dip(MARK_HEIGHT);
	}
	if (box.done > 0) {
		drawText(vg, x, y, box.done == 1 ? std::string("done") : std::format("done {}{}", TIMES, box.done));
	}
}

void QuestFlowCanvas::drawPicture(NVGcontext* vg, const QuestPicture& picture, float x, float y) {
	int texture = 0;
	if (picture.item != 0) {
		texture = GetOrCreateItemImage(picture.item);
	} else if (!picture.npc.empty() && g_creatures.knows(picture.npc, true)) {
		const Outfit& look = g_creatures.lookOf(picture.npc, true);
		if (look.lookType == 0) {
			texture = look.lookItem != 0 ? GetOrCreateItemImage(static_cast<uint32_t>(look.lookItem)) : 0;
		} else if (GameSprite* sprite = g_gui.gfx.getCreatureSprite(look.lookType)) {
			texture = GetOrCreateOutfitTexture(*sprite, look);
		}
	}
	if (texture > 0) {
		rme::ui::grid::DrawSpriteFitted(vg, x, y, dip(PICTURE), dip(PICTURE), texture);
	}
}

void QuestFlowCanvas::onSize(wxSizeEvent& event) {
	layOut();
	event.Skip();
}

void QuestFlowCanvas::onLeftDown(wxMouseEvent& event) {
	SetFocus();
	toggled_ = false;
	const std::optional<size_t> title = TitleAt(picture_, static_cast<float>(event.GetY() + GetScrollPosition()), flowSizes());
	if (const std::optional<size_t> index = indexAt(event.GetPosition())) {
		select(*index);
	} else if (title && rows_[*title].folds) {
		toggled_ = true;
		toggle(*title);
	} else if (selected_) {
		selected_.reset();
		Refresh();
		if (on_select) {
			on_select(std::nullopt);
		}
	}
}

void QuestFlowCanvas::onDoubleClick(wxMouseEvent& event) {
	const std::optional<size_t> index = indexAt(event.GetPosition());
	if (index && on_jump && !toggled_) {
		on_jump(boxAt(*index).step);
	}
}

void QuestFlowCanvas::onRightDown(wxMouseEvent& event) {
	SetFocus();
	if (const std::optional<size_t> index = indexAt(event.GetPosition())) {
		select(*index);
	}
	const std::optional<size_t> row = RowAt(picture_, static_cast<float>(event.GetY() + GetScrollPosition()));
	if (row && rows_[*row].row && on_row_menu) {
		on_row_menu(*rows_[*row].row, event.GetPosition());
	}
}

void QuestFlowCanvas::onMotion(wxMouseEvent& event) {
	if (const std::optional<size_t> index = indexAt(event.GetPosition()); index != hovered_) {
		hovered_ = index;
		Refresh();
	}
	event.Skip();
}

void QuestFlowCanvas::onLeave(wxMouseEvent& event) {
	hovered_.reset();
	Refresh();
	event.Skip();
}

void QuestFlowCanvas::onKeyDown(wxKeyEvent& event) {
	std::optional<rme::quest::Direction> direction;
	switch (event.GetKeyCode()) {
		case WXK_LEFT:
			direction = rme::quest::Direction::Left;
			break;
		case WXK_RIGHT:
			direction = rme::quest::Direction::Right;
			break;
		case WXK_UP:
			direction = rme::quest::Direction::Up;
			break;
		case WXK_DOWN:
			direction = rme::quest::Direction::Down;
			break;
		case WXK_RETURN:
		case WXK_NUMPAD_ENTER:
			if (selected_ && on_jump) {
				on_jump(boxAt(*selected_).step);
			}
			return;
		default:
			event.Skip();
			return;
	}
	if (!picture_.boxes.empty()) {
		select(selected_ ? NextBox(picture_, *selected_, *direction) : 0);
	}
}
