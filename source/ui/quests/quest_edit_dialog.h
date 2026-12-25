//////////////////////////////////////////////////////////////////////
// This file is part of Remere's Map Editor
//////////////////////////////////////////////////////////////////////

#ifndef RME_UI_QUESTS_QUEST_EDIT_DIALOG_H_
#define RME_UI_QUESTS_QUEST_EDIT_DIALOG_H_

#include "quest/quest_draft.h"
#include "quest/quest_draft_checks.h"
#include "quest/quest_edits.h"
#include "quest/quest_file_store.h"
#include "quest/quest_form.h"

#include <wx/timer.h>
#include <wx/treectrl.h>
#include <wx/wx.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

class QuestFieldEditor;
class QuestNumbersPanel;
enum class FieldChange : uint8_t;
struct FieldContext;

/// A quest file that is opened, and all that is needed to edit it.
struct QuestEditTask {
	rme::quest::QuestFileStore store;
	rme::quest::QuestDraft draft;
	rme::quest::ServerFile file;
	rme::quest::DraftSource source;
	/// Saving changes how the file looks, even without a change.
	bool changes_layout = false;
};

/// Edits one quest file of the server. It has its own undo, and needs neither the map nor the book of the quest window.
class QuestEditDialog : public wxDialog {
public:
	QuestEditDialog(wxWindow* parent, QuestEditTask task);

	[[nodiscard]] const std::filesystem::path& File() const {
		return task_.file.path;
	}
	/// Shows the name of the quest, with the cursor in it.
	void EditName();
	/// Asks when there are unsaved changes: "Save", "Discard" or "Cancel". False for Cancel, and when saving did not work.
	/// It changes nothing but the file, so the draft is still there when the map stays open after all.
	[[nodiscard]] bool MayClose();

	/// With a number of the quest, or 0.
	std::function<void(uint32_t number)> on_saved;
	/// The middle of the map view.
	std::function<std::optional<Position>()> on_ask_place;
	/// The items on a tile.
	std::function<std::vector<uint32_t>(const Position&)> on_look;
	std::function<void(const Position&)> on_jump;

private:
	/// Where the user types.
	struct Cursor {
		/// None on the page of the numbers.
		std::optional<rme::quest::FieldId> field;
		/// Which of the texts in the field, or of the controls on the page.
		size_t index;
	};

	QuestEditTask task_;
	/// The part that the form shows.
	rme::quest::QuestNode node_;
	std::vector<rme::quest::DraftMessage> messages_;
	/// Beside "Save" after saving, until something is changed.
	std::string saved_note_;

	/// Owned by this window.
	wxTreeCtrl* tree_ = nullptr;
	wxScrolledWindow* form_ = nullptr;
	wxListBox* message_list_ = nullptr;
	wxStaticText* status_ = nullptr;
	wxButton* up_ = nullptr;
	wxButton* down_ = nullptr;
	wxButton* remove_ = nullptr;
	wxButton* undo_ = nullptr;
	wxButton* redo_ = nullptr;
	wxButton* save_ = nullptr;
	std::map<rme::quest::QuestNode, wxTreeItemId> items_;
	/// Those of the form. Only one of the two is there.
	std::vector<std::pair<rme::quest::FieldId, QuestFieldEditor*>> editors_;
	QuestNumbersPanel* numbers_ = nullptr;
	/// The tree or the form is being made: what their controls report is no input.
	bool filling_ = false;
	/// The form is made again as soon as the event that asked for it is over.
	bool redraw_waits_ = false;
	/// What a key asked for is being done, perhaps with a question open.
	bool key_runs_ = false;
	wxTimer check_timer_;

	[[nodiscard]] wxSizer* makeTree();
	[[nodiscard]] wxSizer* makeButtons();
	/// For which versions the file counts too, and what only the server checks.
	[[nodiscard]] std::string notes() const;

	void fillTree();
	void showTitles();
	/// With the cursor in the same field as before, or in the last row of `added`.
	void showForm(std::optional<rme::quest::FieldId> added = std::nullopt);
	void showNumbers();
	/// With the reason why the quest cannot be saved.
	void showButtons();
	/// Shows the form again, later.
	void redrawForm(std::optional<rme::quest::FieldId> added = std::nullopt);
	[[nodiscard]] std::optional<Cursor> cursor() const;
	void setCursor(const std::optional<Cursor>& cursor);
	[[nodiscard]] FieldContext context();
	void selectNode(const rme::quest::QuestNode& node);
	void onNodeSelected(wxTreeEvent& event);
	void onFieldChanged(rme::quest::FieldId id, const rme::quest::FieldValue& value, FieldChange change);
	[[nodiscard]] std::optional<std::string> onNumbersEdited(const std::function<rme::quest::Edited(rme::quest::QuestFile)>& edit);

	/// Takes over what was typed and is not finished. False when that cannot be done.
	[[nodiscard]] bool commit();
	/// Another number of parts, or another order: everything is shown again.
	void changeParts(rme::quest::QuestFile quest, const rme::quest::QuestNode& node);
	void showAddMenu(wxWindow* where);
	void showTreeMenu(wxTreeEvent& event);
	void fillAddMenu(wxMenu& menu);
	void addPart(const std::function<std::pair<rme::quest::QuestFile, rme::quest::QuestNode>()>& make);
	void removePart();
	void movePart(int by);
	void undo();
	void redo();
	void showAll();

	void check();
	void showMessages();
	/// Red frames around the fields of the form that have a mistake.
	void markFields();
	/// Shows the part, and then the field with the cursor in it.
	void goTo(const rme::quest::DraftMessage& message);
	void showField(rme::quest::FieldId field, bool at_empty_text);
	bool save();
	void onCharHook(wxKeyEvent& event);
	/// Does it when the event of the key is over. Left out while another one is being done.
	void runAfterKey(std::function<void()> action);
	void onClose(wxCloseEvent& event);
};

#endif // RME_UI_QUESTS_QUEST_EDIT_DIALOG_H_
