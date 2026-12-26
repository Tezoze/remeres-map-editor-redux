//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_UI_QUESTS_QUEST_FIELD_EDITORS_H_
#define RME_UI_QUESTS_QUEST_FIELD_EDITORS_H_

#include "quest/quest_form.h"

#include <wx/wx.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace rme::quest {
	struct ServerOutfits;
}

enum class FieldChange : uint8_t {
	Typing,
	Done,
	/// The field must be made again to show it.
	Redraw,
	/// So too, and the user goes on in the last row.
	Added,
};

/// What the fields offer to choose from. A function may be missing.
struct FieldContext {
	std::vector<rme::quest::QuestNumber> numbers;
	std::vector<std::string> npcs;
	std::vector<std::string> questions;
	/// The middle of the map view.
	std::function<std::optional<Position>()> ask_place;
	/// The items at the place of the step.
	std::function<std::vector<uint32_t>()> look;
	std::function<void(const Position&)> jump;
	/// Whether a player can wear an item. Not there: nobody knows.
	std::function<bool(uint32_t)> can_wear;
	/// See NumbersTaken.
	std::function<std::vector<uint32_t>(rme::quest::FieldId)> taken_numbers;
	/// Lives as long as the editors. Not there: nobody knows.
	const rme::quest::ServerOutfits* outfits = nullptr;
};

/// The controls for one field of a quest, whatever its type is.
class QuestFieldEditor : public wxPanel {
public:
	using OnChange = std::function<void(const rme::quest::FieldValue& value, FieldChange change)>;

	QuestFieldEditor(wxWindow* parent, const rme::quest::FormField& field, const FieldContext& context, OnChange on_change);

	/// Takes over what was typed and is not finished. This also happens when a control loses the focus.
	void Commit();
	/// Draws a red frame around the field, or none.
	void SetWrong(bool wrong);

private:
	rme::quest::FieldId id_;
	rme::quest::FieldValue value_;
	FieldContext context_;
	OnChange on_change_;
	std::vector<std::function<void()>> commits_;
	/// Holds the rows, inside the frame.
	wxBoxSizer* rows_ = nullptr;
	bool wrong_ = false;
	/// The rows no longer fit the value, until the field is made again.
	bool outdated_ = false;

	void onPaint(wxPaintEvent& event);
	void tell(FieldChange change);
	void addCommit(wxWindow* control, std::function<void()> commit);

	// Each fills its part of the panel.
	void build(const std::string& text, const rme::quest::FormField& field);
	void build(const std::vector<std::string>& texts, const rme::quest::FormField& field);
	void build(const std::optional<int64_t>& number, const rme::quest::FormField& field);
	void build(const bool& is_on, const rme::quest::FormField& field);
	void build(const std::optional<Position>& at, const rme::quest::FormField& field);
	void build(const rme::quest::NumberName& number, const rme::quest::FormField& field);
	void build(const rme::quest::ItemId& item, const rme::quest::FormField& field);
	void build(const rme::quest::Question& question, const rme::quest::FormField& field);
	void build(const std::vector<rme::quest::QuestNeed>& needs, const rme::quest::FormField& field);
	void build(const std::vector<rme::quest::QuestNumberValue>& values, const rme::quest::FormField& field);
	void build(const std::vector<rme::quest::QuestItem>& items, const rme::quest::FormField& field);
	void build(const std::vector<rme::quest::ItemId>& items, const rme::quest::FormField& field);
	void build(const std::optional<rme::quest::QuestOutfit>& outfit, const rme::quest::FormField& field);
	void build(const std::vector<rme::quest::QuestDrop>& drops, const rme::quest::FormField& field);
	void build(const std::map<int64_t, std::string>& texts, const rme::quest::FormField& field);

	/// 0 for what is no UTF-8.
	[[nodiscard]] static size_t charactersOf(const std::string& text);

	wxBoxSizer* addRow();
	void addLabel(wxSizer* row, const wxString& label);
	/// `when_finished`: not while the user types. Only for a field that is one text.
	/// `characters` counts what "Characters left" goes down by.
	void addText(
		wxSizer* row,
		const std::string& text,
		size_t longest,
		bool when_finished,
		std::function<void(std::string)> set,
		const std::function<size_t(const std::string&)>& characters = charactersOf
	);
	/// An empty text is no number. `when_finished`: not while the user types, and the field is shown again.
	void addNumber(
		wxSizer* row,
		std::optional<int64_t> number,
		const wxString& hint,
		int64_t largest,
		bool when_finished,
		std::function<void(std::optional<int64_t>)> set
	);
	/// Whether the log begins with a mission, or from a value of a number on.
	void addStartChoice(bool has_value);
	void addNumberName(wxSizer* row, std::optional<uint32_t> number, std::function<void(uint32_t)> set);
	/// The first or the second outfit. Without a list of outfits it is a number.
	void addLook(wxSizer* row, const rme::quest::QuestOutfit& outfit, size_t at);
	void addAddon(wxSizer* row, std::optional<int64_t> addon);
	/// Nothing for "Cancel", and when this editor is gone: then its members must not be touched.
	[[nodiscard]] std::optional<uint32_t> chooseItem();
	void addItem(wxSizer* row, uint32_t item, std::function<void(uint32_t)> set);
	/// `item` finds the item in the value.
	void addItemWithCount(wxSizer* row, const std::function<rme::quest::QuestItem&()>& item);
	void addPlace(wxSizer* row, const Position& at, std::function<void(const Position&)> set);
	void addButton(wxSizer* row, const wxString& label, const wxString& tooltip, std::function<void()> action);
	void addRemover(wxSizer* row, std::function<void()> remove);
	/// The button under the rows.
	void addAdder(const wxString& label, bool enabled, std::function<void()> add);
	/// So too, for a row that begins with choosing an item.
	void addItemAdder(std::function<void(uint32_t)> add);
	void addUnderRows(const wxString& label, bool enabled, std::function<void()> action);

	[[nodiscard]] Position newPlace() const;
	void chooseFromTile(const std::function<void(uint32_t)>& set);
};

#endif // RME_UI_QUESTS_QUEST_FIELD_EDITORS_H_
